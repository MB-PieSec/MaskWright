/* resolv.conf takeover, against files in a temporary directory: no root and
 * no system file is touched. Every case works on its own path. */

#define _DEFAULT_SOURCE

#include "mw_test.h"
#include <mw/branding.h>
#include <mw/resolvconf.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static char dir[256];

static void path_of(char *out, size_t cap, const char *name)
{
    (void)snprintf(out, cap, "%s/%s", dir, name);
}

static mw_err write_text(const char *path, const char *text, unsigned mode)
{
    size_t len = strlen(text);
    ssize_t n;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);

    if (fd < 0)
        return MW_ERR_IO;
    n = write(fd, text, len);
    if (fchmod(fd, (mode_t)mode) != 0)
        n = -1;
    close(fd);
    return n == (ssize_t)len ? MW_OK : MW_ERR_IO;
}

/* Content of a file, or NULL when it cannot be read. */
static char *read_text(const char *path)
{
    char *buf = malloc(4096);
    size_t got = 0;
    int fd = open(path, O_RDONLY);

    if (!buf)
        return NULL;
    if (fd < 0) {
        free(buf);
        return NULL;
    }
    while (got < 4095) {
        ssize_t n = read(fd, buf + got, 4095 - got);

        if (n <= 0)
            break;
        got += (size_t)n;
    }
    close(fd);
    buf[got] = '\0';
    return buf;
}

static int contains(const char *path, const char *needle)
{
    char *text = read_text(path);
    int found = text && strstr(text, needle) != NULL;

    free(text);
    return found;
}

static size_t file_size(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 ? (size_t)st.st_size : (size_t)-1;
}

static void backup_name(char *out, size_t cap, const char *path)
{
    (void)snprintf(out, cap, "%s.%s-backup", path, MW_PRODUCT_SLUG);
}

static void remove_path(const char *name)
{
    char path[300], backup[400];

    path_of(path, sizeof path, name);
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
}

static void test_regular_file(void)
{
    static const char original[] =
        "nameserver 192.0.2.53\nsearch example.test\n";
    char path[300], backup[400];
    mw_resolvconf rc;

    path_of(path, sizeof path, "regular.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0640) == MW_OK);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(rc.kind == MW_RC_FILE);
    MW_CHECK(rc.len == strlen(original));
    MW_CHECK(rc.recovered == 0);
    /* Capturing must not touch the file. */
    MW_CHECK(file_size(path) == strlen(original));

    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") == MW_OK);
    MW_CHECK(contains(path, "nameserver 127.0.0.1"));
    MW_CHECK(contains(path, "DNS takeover"));
    MW_CHECK(access(backup, F_OK) == 0);

    MW_CHECK(mw_rc_restore(&rc) == MW_OK);
    MW_CHECK(file_size(path) == strlen(original));
    {
        char *got = read_text(path);

        MW_CHECK_STR(got, original);
        free(got);
    }
    {
        struct stat st;

        MW_CHECK(stat(path, &st) == 0 && (st.st_mode & 07777) == 0640);
    }
    MW_CHECK(access(backup, F_OK) != 0);
    mw_rc_free(&rc);
}

static void test_symlink(void)
{
    static const char target[] = "/run/systemd/resolve/stub-resolv.conf";
    char path[300], backup[400];
    char link[300];
    struct stat st;
    mw_resolvconf rc;
    ssize_t n;

    path_of(path, sizeof path, "link.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(symlink(target, path) == 0);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(rc.kind == MW_RC_SYMLINK);

    /* Pointing must replace the link, never write through it. */
    MW_CHECK(mw_rc_point(&rc, "::1") == MW_OK);
    MW_CHECK(lstat(path, &st) == 0 && S_ISREG(st.st_mode));
    MW_CHECK(contains(path, "nameserver ::1"));

    MW_CHECK(mw_rc_restore(&rc) == MW_OK);
    MW_CHECK(lstat(path, &st) == 0 && S_ISLNK(st.st_mode));
    n = readlink(path, link, sizeof link - 1);
    MW_CHECK(n > 0);
    if (n > 0) {
        link[n] = '\0';
        MW_CHECK_STR(link, target);
    }
    MW_CHECK(access(backup, F_OK) != 0);
    mw_rc_free(&rc);
}

static void test_missing(void)
{
    char path[300], backup[400];
    mw_resolvconf rc;

    path_of(path, sizeof path, "absent.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(rc.kind == MW_RC_MISSING);
    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") == MW_OK);
    MW_CHECK(access(path, F_OK) == 0);
    MW_CHECK(mw_rc_restore(&rc) == MW_OK);
    MW_CHECK(access(path, F_OK) != 0);
    mw_rc_free(&rc);
}

/* A daemon killed between point and restore leaves the backup behind. The next
 * start must put the original back before capturing, or it would adopt its own
 * takeover as the real file. */
static void test_crash_recovery(void)
{
    static const char original[] = "nameserver 192.0.2.1\n";
    char path[300], backup[400];
    mw_resolvconf first, second;

    path_of(path, sizeof path, "crash.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0644) == MW_OK);

    memset(&first, 0, sizeof first);
    MW_CHECK(mw_rc_capture(&first, path) == MW_OK);
    MW_CHECK(mw_rc_point(&first, "127.0.0.1") == MW_OK);
    mw_rc_free(&first); /* as if the process died here */
    MW_CHECK(access(backup, F_OK) == 0);

    memset(&second, 0, sizeof second);
    MW_CHECK(mw_rc_capture(&second, path) == MW_OK);
    MW_CHECK(second.recovered == 1);
    MW_CHECK(second.kind == MW_RC_FILE);
    MW_CHECK(file_size(path) == strlen(original));
    MW_CHECK(access(backup, F_OK) != 0);

    /* And a takeover can start again from the recovered state. */
    MW_CHECK(mw_rc_point(&second, "127.0.0.1") == MW_OK);
    MW_CHECK(mw_rc_restore(&second) == MW_OK);
    MW_CHECK(file_size(path) == strlen(original));
    mw_rc_free(&second);
}

static void test_refusals(void)
{
    static const char original[] = "nameserver 192.0.2.1\n";
    char path[300], backup[400];
    mw_resolvconf rc;

    path_of(path, sizeof path, "refuse.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0644) == MW_OK);

    /* Not a literal address: a newline or space would add resolv.conf lines. */
    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(mw_rc_point(&rc, "8.8.8.8\nnameserver 6.6.6.6") != MW_OK);
    MW_CHECK(mw_rc_point(&rc, "dns.google") != MW_OK);
    MW_CHECK(mw_rc_point(&rc, "") != MW_OK);
    MW_CHECK(file_size(path) == strlen(original));

    /* A second takeover over an active one is refused, not stacked. */
    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") == MW_OK);
    MW_CHECK(mw_rc_point(&rc, "127.0.0.2") != MW_OK);
    MW_CHECK(contains(path, "nameserver 127.0.0.1"));

    /* Our marker without a backup: the original is gone, so refuse to take
     * over again rather than save our own file as the original. */
    MW_CHECK(unlink(backup) == 0);
    mw_rc_free(&rc);
    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(mw_rc_point(&rc, "127.0.0.3") != MW_OK);

    /* A corrupt backup must stop the takeover, not be overwritten. */
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0644) == MW_OK);
    MW_CHECK(write_text(backup, "not a backup", 0600) == MW_OK);
    mw_rc_free(&rc);
    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_ERR_PARSE);
    MW_CHECK(file_size(path) == strlen(original));
    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") != MW_OK);
    mw_rc_free(&rc);

    /* A directory is not a resolv.conf. */
    path_of(path, sizeof path, "adir");
    (void)rmdir(path);
    MW_CHECK(mkdir(path, 0700) == 0);
    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_ERR_INVALID);
    mw_rc_free(&rc);
}

/* A restore that cannot write leaves the backup alone, so the next start (or a
 * retry) can still put the original back. */
static void test_restore_failure_retry(void)
{
    static const char original[] = "nameserver 192.0.2.53\n";
    char path[300], backup[400];
    mw_resolvconf rc;

    path_of(path, sizeof path, "retry.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0644) == MW_OK);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") == MW_OK);
    MW_CHECK(access(backup, F_OK) == 0);

    if (geteuid() == 0) {
        /* root ignores the mode, so the write cannot be made to fail */
        MW_CHECK(mw_rc_restore(&rc) == MW_OK);
        mw_rc_free(&rc);
        return;
    }

    MW_CHECK(chmod(path, 0444) == 0);
    MW_CHECK(mw_rc_restore(&rc) != MW_OK);
    MW_CHECK(access(backup, F_OK) == 0);
    MW_CHECK(contains(path, "DNS takeover"));

    MW_CHECK(chmod(path, 0644) == 0);
    MW_CHECK(mw_rc_restore(&rc) == MW_OK);
    {
        char *got = read_text(path);

        MW_CHECK_STR(got, original);
        free(got);
    }
    MW_CHECK(access(backup, F_OK) != 0);
    mw_rc_free(&rc);
}

/* A marker write that fails must put the captured original back and only then
 * drop the backup; if even that restore fails, the backup stays. */
static void test_point_failure(void)
{
    static const char original[] = "nameserver 192.0.2.53\n";
    char path[300], backup[400];
    mw_resolvconf rc;

    path_of(path, sizeof path, "pointfail.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, original, 0644) == MW_OK);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    if (geteuid() == 0) {
        mw_rc_free(&rc);
        return; /* root ignores the mode */
    }

    MW_CHECK(chmod(path, 0444) == 0);
    MW_CHECK(mw_rc_point(&rc, "127.0.0.1") != MW_OK);
    /* Restore could not run either, so the backup is kept for recovery. */
    MW_CHECK(access(backup, F_OK) == 0);
    MW_CHECK(contains(path, "192.0.2.53"));

    MW_CHECK(chmod(path, 0644) == 0);
    MW_CHECK(mw_rc_restore(&rc) == MW_OK);
    MW_CHECK(access(backup, F_OK) != 0);
    {
        char *got = read_text(path);

        MW_CHECK_STR(got, original);
        free(got);
    }
    mw_rc_free(&rc);
}

/* A marker write that fails after the backup is saved, while putting the
 * original back still succeeds, must restore the original and drop the
 * backup. An empty original needs no bytes back, and RLIMIT_FSIZE lets the
 * 24-byte backup through while failing the longer marker write. */
static void test_point_failure_restored(void)
{
    char path[300], backup[400];
    struct rlimit old, lim;
    void (*old_handler)(int);
    mw_resolvconf rc;
    mw_err err;

    path_of(path, sizeof path, "partial.conf");
    backup_name(backup, sizeof backup, path);
    (void)unlink(path);
    (void)unlink(backup);
    MW_CHECK(write_text(path, "", 0644) == MW_OK);

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_rc_capture(&rc, path) == MW_OK);
    MW_CHECK(rc.kind == MW_RC_FILE);
    MW_CHECK(rc.len == 0);

    MW_CHECK(getrlimit(RLIMIT_FSIZE, &old) == 0);
    lim = old;
    lim.rlim_cur = 32;
    if (lim.rlim_max != RLIM_INFINITY && lim.rlim_cur > lim.rlim_max)
        lim.rlim_cur = lim.rlim_max;
    if (lim.rlim_cur < 32) {
        mw_rc_free(&rc);
        return; /* cannot make the limit small enough on this host */
    }
    old_handler = signal(SIGXFSZ, SIG_IGN);
    MW_CHECK(setrlimit(RLIMIT_FSIZE, &lim) == 0);
    err = mw_rc_point(&rc, "127.0.0.1");
    MW_CHECK(setrlimit(RLIMIT_FSIZE, &old) == 0);
    (void)signal(SIGXFSZ, old_handler);

    MW_CHECK(err != MW_OK);
    MW_CHECK(access(backup, F_OK) != 0);
    MW_CHECK(file_size(path) == 0);
    mw_rc_free(&rc);
}

int main(void)
{
    char tmpl[] = "/tmp/mw-rc-XXXXXX";

    if (!mkdtemp(tmpl)) {
        perror("mkdtemp");
        return 1;
    }
    (void)snprintf(dir, sizeof dir, "%s", tmpl);
    test_regular_file();
    test_symlink();
    test_missing();
    test_crash_recovery();
    test_restore_failure_retry();
    test_point_failure();
    test_point_failure_restored();
    test_refusals();
    if (mw_test_failures != 0) {
        fprintf(stderr, "left %s for inspection\n", dir);
    } else {
        remove_path("regular.conf");
        remove_path("link.conf");
        remove_path("absent.conf");
        remove_path("crash.conf");
        remove_path("retry.conf");
        remove_path("pointfail.conf");
        remove_path("partial.conf");
        remove_path("refuse.conf");
        remove_path("adir");
        (void)rmdir(dir);
    }
    printf("resolvconf: %d failure(s)\n", mw_test_failures);
    return mw_test_failures == 0 ? 0 : 1;
}
