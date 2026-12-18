#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/apps.h>
#include <mw/atomic_file.h>
#include <mw/config.h>
#include <mw/history.h>
#include <mw/profile.h>
#include <mw/rules.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef MW_TEST_TMP_DIR
#error "MW_TEST_TMP_DIR must be defined by CMake"
#endif

/* Fault injection for fsync/openat/unlinkat/renameat failures, distinguishing
 * the file fsync from the post-rename directory fsync (linked with --wrap). */
int __real_fsync(int fd);
int __real_openat(int dirfd, const char *path, int flags, ...);
int __real_unlinkat(int dirfd, const char *path, int flags);
int __real_renameat(int olddirfd, const char *oldpath, int newdirfd,
                    const char *newpath);
static int fail_file_fsync;
static int fail_dir_fsync;
static int fail_temp_open;
static int fail_temp_eexist;
static int fail_rename;
static unsigned temp_open_attempts;
static int unlinkat_calls;

int __wrap_fsync(int fd)
{
    struct stat st;

    if (fstat(fd, &st) == 0 && S_ISDIR(st.st_mode)) {
        if (fail_dir_fsync) {
            errno = EIO;
            return -1;
        }
    } else if (fail_file_fsync) {
        errno = EIO;
        return -1;
    }
    return __real_fsync(fd);
}

int __wrap_openat(int dirfd, const char *path, int flags, ...)
{
    mode_t mode = 0;

    if ((flags & O_CREAT) != 0) {
        va_list ap;

        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (path && strstr(path, ".tmp.") != NULL) {
        temp_open_attempts++;
        if (fail_temp_eexist) {
            errno = EEXIST;
            return -1;
        }
        if (fail_temp_open) {
            errno = EIO;
            return -1;
        }
    }
    if ((flags & O_CREAT) != 0)
        return __real_openat(dirfd, path, flags, mode);
    return __real_openat(dirfd, path, flags);
}

int __wrap_unlinkat(int dirfd, const char *path, int flags)
{
    unlinkat_calls++;
    return __real_unlinkat(dirfd, path, flags);
}

int __wrap_renameat(int olddirfd, const char *oldpath, int newdirfd,
                    const char *newpath)
{
    if (fail_rename) {
        errno = EIO;
        return -1;
    }
    return __real_renameat(olddirfd, oldpath, newdirfd, newpath);
}

static int count_fds(void)
{
    DIR *d = opendir("/proc/self/fd");
    struct dirent *e;
    int n = 0;

    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] != '.')
            n++;
    }
    (void)closedir(d);
    return n;
}

static int dir_entry_count(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;

    if (!d)
        return -1;
    while ((e = readdir(d)) != NULL) {
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0)
            n++;
    }
    (void)closedir(d);
    return n;
}

static int has_temp_entry(const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int found = 0;

    if (!d)
        return 1;
    while ((e = readdir(d)) != NULL) {
        if (strstr(e->d_name, ".tmp.") != NULL) {
            found = 1;
            break;
        }
    }
    (void)closedir(d);
    return found;
}

static int write_raw(const char *path, const char *text)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    size_t len = strlen(text);
    ssize_t w;

    if (fd < 0)
        return -1;
    w = write(fd, text, len);
    (void)close(fd);
    return w == (ssize_t)len ? 0 : -1;
}

static int read_text(const char *path, char *buf, size_t cap)
{
    int fd = open(path, O_RDONLY);
    ssize_t n;

    if (fd < 0)
        return -1;
    n = read(fd, buf, cap - 1);
    (void)close(fd);
    if (n < 0 || (size_t)n >= cap)
        return -1;
    buf[n] = '\0';
    return (int)n;
}

static mw_err inner_fill(int fd, void *ctx)
{
    (void)ctx;
    return mw_write_all_fd(fd, "inner\n", 6);
}

struct reentrant_ctx {
    const char *path;
    int inner_done;
};

/* Deliberately calls mw_atomic_save on the same target before this outer
 * save writes its own temp file. The old same-pid temp name collided. */
static mw_err outer_reentrant_fill(int fd, void *ctx)
{
    struct reentrant_ctx *c = ctx;

    if (mw_atomic_save(c->path, inner_fill, NULL) != MW_OK)
        return MW_ERR_IO;
    c->inner_done = 1;
    return mw_write_all_fd(fd, "outer\n", 6);
}

#define CHECK_FSYNC_LEAK(call)                                              \
    do {                                                                    \
        int before_ = count_fds();                                          \
        int i_;                                                             \
                                                                            \
        MW_CHECK(before_ >= 0);                                             \
        fail_file_fsync = 1;                                                \
        for (i_ = 0; i_ < 5; i_++)                                          \
            MW_CHECK((call) == MW_ERR_IO);                                  \
        fail_file_fsync = 0;                                                \
        MW_CHECK(count_fds() == before_);                                   \
    } while (0)

#define CHECK_DURABILITY(call)                                              \
    do {                                                                    \
        int before_ = count_fds();                                          \
        int i_;                                                             \
                                                                            \
        MW_CHECK(before_ >= 0);                                             \
        fail_dir_fsync = 1;                                                 \
        for (i_ = 0; i_ < 5; i_++)                                          \
            MW_CHECK((call) == MW_ERR_DURABILITY);                          \
        fail_dir_fsync = 0;                                                 \
        MW_CHECK(count_fds() == before_);                                   \
    } while (0)

int main(void)
{
    char scratch[512];
    char path[600];
    char legacy[700];
    char buf[128];
    struct stat st;
    mw_config *cfg = NULL;
    mw_profile_set profiles;
    mw_rule_set rules;
    mw_app_set apps;
    mw_history history;
    int n;

    n = snprintf(scratch, sizeof scratch, "%s/atomic-%ld",
                 MW_TEST_TMP_DIR, (long)getpid());
    MW_CHECK(n > 0 && (size_t)n < sizeof scratch);
    if (n <= 0 || (size_t)n >= sizeof scratch)
        return 1;
    MW_CHECK(mkdir(scratch, 0700) == 0);

    /* Reentrant save of the same path: both saves succeed and the outer
     * payload is the final content. */
    n = snprintf(path, sizeof path, "%s/reentrant.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        struct reentrant_ctx ctx;

        ctx.path = path;
        ctx.inner_done = 0;
        MW_CHECK(mw_atomic_save(path, outer_reentrant_fill, &ctx) == MW_OK);
        MW_CHECK(ctx.inner_done == 1);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "outer\n");
    }
    (void)unlink(path);

    /* A pre-existing legacy temp-name symlink or regular file is not
     * unlinked, and a save succeeds without touching it. */
    n = snprintf(path, sizeof path, "%s/race-sym.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        char victim[600];

        n = snprintf(victim, sizeof victim, "%s/victim", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof victim);
        MW_CHECK(write_raw(victim, "victim-data") == 0);
        n = snprintf(legacy, sizeof legacy, "%s.tmp.%ld", path,
                     (long)getpid());
        MW_CHECK(n > 0 && (size_t)n < sizeof legacy);
        MW_CHECK(symlink(victim, legacy) == 0);
        MW_CHECK(mw_atomic_write(path, "new1", 4) == MW_OK);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "new1");
        MW_CHECK(read_text(victim, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "victim-data");
        MW_CHECK(lstat(legacy, &st) == 0 && S_ISLNK(st.st_mode));
        (void)unlink(legacy);
        (void)unlink(victim);
    }
    (void)unlink(path);

    n = snprintf(path, sizeof path, "%s/race-reg.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        n = snprintf(legacy, sizeof legacy, "%s.tmp.%ld", path,
                     (long)getpid());
        MW_CHECK(n > 0 && (size_t)n < sizeof legacy);
        MW_CHECK(write_raw(legacy, "keep") == 0);
        MW_CHECK(mw_atomic_write(path, "new2", 4) == MW_OK);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "new2");
        MW_CHECK(lstat(legacy, &st) == 0 && S_ISREG(st.st_mode));
        MW_CHECK(read_text(legacy, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "keep");
        (void)unlink(legacy);
    }
    (void)unlink(path);

    /* Directory fsync failure after a successful file fsync and rename:
     * report MW_ERR_DURABILITY, leave no temp file, keep the renamed target,
     * and leak no fd across repeated failures. */
    n = snprintf(path, sizeof path, "%s/dirfail.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(write_raw(path, "old") == 0);
    {
        int before = count_fds();
        int fi;

        MW_CHECK(before >= 0);
        fail_dir_fsync = 1;
        for (fi = 0; fi < 5; fi++)
            MW_CHECK(mw_atomic_write(path, "new", 3) == MW_ERR_DURABILITY);
        fail_dir_fsync = 0;
        MW_CHECK(count_fds() == before);
    }
    MW_CHECK(read_text(path, buf, sizeof buf) > 0);
    MW_CHECK_STR(buf, "new");
    MW_CHECK(!has_temp_entry(scratch));
    (void)unlink(path);

    /* Rename failure cleans up its own unique temp, preserves the old target,
     * and leaks no descriptor. */
    n = snprintf(path, sizeof path, "%s/renamefail.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        int before = count_fds();

        MW_CHECK(write_raw(path, "old") == 0);
        unlinkat_calls = 0;
        fail_rename = 1;
        MW_CHECK(mw_atomic_write(path, "new", 3) == MW_ERR_IO);
        fail_rename = 0;
        MW_CHECK(unlinkat_calls == 1);
        MW_CHECK(count_fds() == before);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "old");
        MW_CHECK(!has_temp_entry(scratch));
        (void)unlink(path);
    }

    /* Temp creation failure must not unlink anything: the created guard leaves
     * pre-existing files alone and no cleanup unlinkat is attempted. */
    n = snprintf(path, sizeof path, "%s/openfail.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        char sentinel[700];

        MW_CHECK(write_raw(path, "old") == 0);
        n = snprintf(sentinel, sizeof sentinel, "%s.tmp.sentinel", path);
        MW_CHECK(n > 0 && (size_t)n < sizeof sentinel);
        MW_CHECK(write_raw(sentinel, "keep") == 0);
        unlinkat_calls = 0;
        fail_temp_open = 1;
        MW_CHECK(mw_atomic_write(path, "new", 3) == MW_ERR_IO);
        fail_temp_open = 0;
        MW_CHECK(unlinkat_calls == 0);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "old");
        MW_CHECK(read_text(sentinel, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "keep");
        (void)unlink(sentinel);
        (void)unlink(path);
        MW_CHECK(!has_temp_entry(scratch));
    }

    /* All temp open attempts returning EEXIST exhaust the retry loop without
     * touching the old target, pre-existing temp-like sentinel, or an unlink. */
    n = snprintf(path, sizeof path, "%s/exhaust.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    {
        char sentinel[700];
        int before = count_fds();

        MW_CHECK(write_raw(path, "old") == 0);
        n = snprintf(sentinel, sizeof sentinel, "%s.tmp.sentinel", path);
        MW_CHECK(n > 0 && (size_t)n < sizeof sentinel);
        MW_CHECK(write_raw(sentinel, "keep") == 0);
        temp_open_attempts = 0;
        unlinkat_calls = 0;
        fail_temp_eexist = 1;
        MW_CHECK(mw_atomic_write(path, "new", 3) == MW_ERR_IO);
        fail_temp_eexist = 0;
        MW_CHECK(temp_open_attempts == 128);
        MW_CHECK(unlinkat_calls == 0);
        MW_CHECK(count_fds() == before);
        MW_CHECK(read_text(path, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "old");
        MW_CHECK(read_text(sentinel, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "keep");
        (void)unlink(sentinel);
        (void)unlink(path);
        MW_CHECK(!has_temp_entry(scratch));
    }

    /* True parallel same-path saves from several processes: unique O_EXCL
     * temp names prevent collisions, and the final file is one whole payload
     * with no temp files left behind. */
    {
        char par_path[600];
        const int children = 4;
        const int loops = 20;
        pid_t kids[4];
        int ci;
        int all_ok = 1;

        n = snprintf(par_path, sizeof par_path, "%s/parallel.conf", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof par_path);
        for (ci = 0; ci < children; ci++) {
            pid_t p = fork();

            MW_CHECK(p >= 0);
            if (p == 0) {
                char payload[128];
                int pos = snprintf(payload, sizeof payload, "child-%d-", ci);
                int j;
                int ok = 1;

                memset(payload + pos, 'a' + ci, 64);
                pos += 64;
                pos += snprintf(payload + pos, sizeof payload - (size_t)pos,
                                "-%d", ci);
                MW_CHECK(pos > 0 && (size_t)pos < sizeof payload);
                for (j = 0; j < loops; j++) {
                    if (mw_atomic_write(par_path, payload, (size_t)pos) !=
                        MW_OK)
                        ok = 0;
                }
                _exit(ok ? 0 : 1);
            }
            kids[ci] = p;
        }
        for (ci = 0; ci < children; ci++) {
            int wst = 0;

            if (kids[ci] > 0) {
                MW_CHECK(waitpid(kids[ci], &wst, 0) == kids[ci]);
                if (!WIFEXITED(wst) || WEXITSTATUS(wst) != 0)
                    all_ok = 0;
            } else {
                all_ok = 0;
            }
        }
        MW_CHECK(all_ok == 1);
        MW_CHECK(read_text(par_path, buf, sizeof buf) > 0);
        if (all_ok) {
            int matched = 0;

            for (ci = 0; ci < children; ci++) {
                char expected[128];
                int pos = snprintf(expected, sizeof expected, "child-%d-",
                                   ci);

                memset(expected + pos, 'a' + ci, 64);
                pos += 64;
                pos += snprintf(expected + pos,
                                sizeof expected - (size_t)pos, "-%d", ci);
                if (strcmp(buf, expected) == 0)
                    matched = 1;
            }
            MW_CHECK(matched == 1);
        }
        MW_CHECK(!has_temp_entry(scratch));
        (void)unlink(par_path);
    }

    /* World-writable parent directory is rejected before creating any file,
     * without leaking fds. */
    {
        char world[600];
        char target[700];
        int before = count_fds();
        int wi;

        MW_CHECK(before >= 0);
        n = snprintf(world, sizeof world, "%s/world", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof world);
        MW_CHECK(mkdir(world, 0700) == 0);
        MW_CHECK(chmod(world, 0777) == 0);
        n = snprintf(target, sizeof target, "%s/target.conf", world);
        MW_CHECK(n > 0 && (size_t)n < sizeof target);
        for (wi = 0; wi < 5; wi++)
            MW_CHECK(mw_atomic_write(target, "x", 1) == MW_ERR_IO);
        MW_CHECK(count_fds() == before);
        MW_CHECK(stat(target, &st) != 0 && errno == ENOENT);
        MW_CHECK(dir_entry_count(world) == 0);
        MW_CHECK(has_temp_entry(world) == 0);
        MW_CHECK(chmod(world, 0700) == 0);
        MW_CHECK(rmdir(world) == 0);
    }

    /* Group-writable parent owned by the effective uid is accepted (the
     * trusted group is assumed not to race the directory). */
    {
        char group[600];
        char target[700];

        n = snprintf(group, sizeof group, "%s/group", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof group);
        MW_CHECK(mkdir(group, 0700) == 0);
        MW_CHECK(chmod(group, 0770) == 0);
        n = snprintf(target, sizeof target, "%s/target.conf", group);
        MW_CHECK(n > 0 && (size_t)n < sizeof target);
        MW_CHECK(mw_atomic_write(target, "g", 1) == MW_OK);
        MW_CHECK(read_text(target, buf, sizeof buf) > 0);
        MW_CHECK_STR(buf, "g");
        (void)unlink(target);
        MW_CHECK(chmod(group, 0700) == 0);
        MW_CHECK(rmdir(group) == 0);
    }

    /* A symlinked final parent component is rejected, including non-canonical
     * parent forms that would otherwise make open(O_NOFOLLOW) follow it
     * (ancestor symlinks remain the documented trusted-parent ceiling). */
    {
        char real[600];
        char link[600];
        char target[700];
        static const char *const suffixes[] = {
            "/target.conf", "//target.conf", "///target.conf",
            "/./target.conf", "/../target.conf"
        };
        size_t si;
        int before = count_fds();

        MW_CHECK(before >= 0);
        n = snprintf(real, sizeof real, "%s/real", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof real);
        MW_CHECK(mkdir(real, 0700) == 0);
        n = snprintf(link, sizeof link, "%s/link", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof link);
        MW_CHECK(symlink(real, link) == 0);
        for (si = 0; si < sizeof suffixes / sizeof suffixes[0]; si++) {
            n = snprintf(target, sizeof target, "%s%s", link,
                         suffixes[si]);
            MW_CHECK(n > 0 && (size_t)n < sizeof target);
            MW_CHECK(mw_atomic_write(target, "x", 1) == MW_ERR_IO);
            MW_CHECK(dir_entry_count(real) == 0);
        }
        MW_CHECK(count_fds() == before);
        (void)unlink(link);
        MW_CHECK(rmdir(real) == 0);
    }

    /* Failed file fsync must not leak fds or temp files for every caller
     * routed through mw_atomic_save. */
    n = snprintf(path, sizeof path, "%s/config.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(mw_config_new(&cfg) == MW_OK);
    MW_CHECK(mw_config_set(cfg, "k", "v") == MW_OK);
    MW_CHECK(mw_config_save(path, cfg) == MW_OK);
    CHECK_FSYNC_LEAK(mw_config_save(path, cfg));
    CHECK_DURABILITY(mw_config_save(path, cfg));
    mw_config_free(cfg);
    (void)unlink(path);
    MW_CHECK(!has_temp_entry(scratch));

    n = snprintf(path, sizeof path, "%s/profiles.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(mw_profiles_parse(&profiles, "home||DE|follow-ip||\n",
                               sizeof("home||DE|follow-ip||\n") - 1) ==
             MW_OK);
    MW_CHECK(mw_profiles_save(path, &profiles) == MW_OK);
    CHECK_FSYNC_LEAK(mw_profiles_save(path, &profiles));
    CHECK_DURABILITY(mw_profiles_save(path, &profiles));
    (void)unlink(path);
    MW_CHECK(!has_temp_entry(scratch));

    n = snprintf(path, sizeof path, "%s/rules.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(mw_rules_parse(&rules, "site|example.com|block|\n",
                            sizeof("site|example.com|block|\n") - 1) ==
             MW_OK);
    MW_CHECK(mw_rules_save(path, &rules) == MW_OK);
    CHECK_FSYNC_LEAK(mw_rules_save(path, &rules));
    CHECK_DURABILITY(mw_rules_save(path, &rules));
    (void)unlink(path);
    MW_CHECK(!has_temp_entry(scratch));

    n = snprintf(path, sizeof path, "%s/apps.conf", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(mw_apps_parse(&apps, "browser|/usr/bin/firefox||home|0\n",
                            sizeof("browser|/usr/bin/firefox||home|0\n") -
                                1) == MW_OK);
    MW_CHECK(mw_apps_save(path, &apps) == MW_OK);
    CHECK_FSYNC_LEAK(mw_apps_save(path, &apps));
    CHECK_DURABILITY(mw_apps_save(path, &apps));
    (void)unlink(path);
    MW_CHECK(!has_temp_entry(scratch));

    n = snprintf(path, sizeof path, "%s/history.bin", scratch);
    MW_CHECK(n > 0 && (size_t)n < sizeof path);
    MW_CHECK(mw_history_open(&history, path) == MW_OK);
    MW_CHECK(mw_history_create(&history, "correct horse battery staple") ==
             MW_OK);
    CHECK_FSYNC_LEAK(mw_history_save(&history));
    CHECK_DURABILITY(mw_history_save(&history));
    MW_CHECK(history.exists == 1 && mw_history_unlocked(&history));
    MW_CHECK(mw_history_lock(&history) == MW_OK);
    (void)unlink(path);
    MW_CHECK(!has_temp_entry(scratch));

    /* Create can also hit post-rename durability failure: it stays unlocked,
     * marks the store existing, and leaves a readable file on disk. */
    {
        char create_path[600];
        mw_history created;

        n = snprintf(create_path, sizeof create_path, "%s/create.bin",
                     scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof create_path);
        MW_CHECK(mw_history_open(&created, create_path) == MW_OK);
        fail_dir_fsync = 1;
        MW_CHECK(mw_history_create(&created,
                                    "correct horse battery staple") ==
                 MW_ERR_DURABILITY);
        fail_dir_fsync = 0;
        MW_CHECK(created.exists == 1 && mw_history_unlocked(&created));
        MW_CHECK(access(create_path, F_OK) == 0);
        MW_CHECK(mw_history_lock(&created) == MW_OK);
        MW_CHECK(mw_history_open(&created, create_path) == MW_OK);
        MW_CHECK(mw_history_unlock(&created,
                                    "correct horse battery staple") == MW_OK);
        MW_CHECK(mw_history_count(&created) == 0);
        MW_CHECK(mw_history_lock(&created) == MW_OK);
        (void)unlink(create_path);
        MW_CHECK(!has_temp_entry(scratch));
    }

    /* Transactional history helpers commit on post-rename durability failure:
     * return MW_ERR_DURABILITY, adopt records/exists, leak no fd, leave empty
     * disk state after wipe. */
    {
        char txpath[600];
        mw_history tx;
        int before = count_fds();
        int ti;

        n = snprintf(txpath, sizeof txpath, "%s/history-tx.bin", scratch);
        MW_CHECK(n > 0 && (size_t)n < sizeof txpath);
        MW_CHECK(before >= 0);
        MW_CHECK(mw_history_open(&tx, txpath) == MW_OK);
        MW_CHECK(mw_history_create(&tx, "correct horse battery staple") ==
                 MW_OK);
        fail_dir_fsync = 1;
        for (ti = 0; ti < 5; ti++) {
            MW_CHECK(mw_history_put_save(&tx, "dur.example",
                                          "203.0.113.9") ==
                     MW_ERR_DURABILITY);
            MW_CHECK(tx.exists == 1 &&
                     mw_history_find(&tx, "dur.example") != NULL);
            MW_CHECK(mw_history_forget_save(&tx, "dur.example") ==
                     MW_ERR_DURABILITY);
            MW_CHECK(mw_history_find(&tx, "dur.example") == NULL);
            MW_CHECK(mw_history_put_save(&tx, "dur.example",
                                          "203.0.113.9") ==
                     MW_ERR_DURABILITY);
            MW_CHECK(mw_history_wipe_save(&tx) == MW_ERR_DURABILITY);
            MW_CHECK(tx.exists == 1 && mw_history_count(&tx) == 0);
        }
        fail_dir_fsync = 0;
        MW_CHECK(count_fds() == before);
        MW_CHECK(mw_history_lock(&tx) == MW_OK);
        MW_CHECK(mw_history_open(&tx, txpath) == MW_OK);
        MW_CHECK(mw_history_unlock(&tx, "correct horse battery staple") ==
                 MW_OK);
        MW_CHECK(mw_history_count(&tx) == 0);
        MW_CHECK(mw_history_lock(&tx) == MW_OK);
        (void)unlink(txpath);
        MW_CHECK(!has_temp_entry(scratch));
    }

    MW_CHECK(dir_entry_count(scratch) == 0);
    MW_CHECK(rmdir(scratch) == 0);

    return mw_test_failures ? 1 : 0;
}
