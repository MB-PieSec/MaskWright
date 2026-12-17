/* System resolver takeover: replace resolv.conf with one nameserver and put
 * the previous state back afterwards. Small on purpose: the file is the only
 * thing edited, and the backup makes a crash recoverable.
 *
 * A regular file is rewritten in place, not renamed over: inside containers
 * resolv.conf is often a bind mount, and rename() onto a mount point fails
 * (EBUSY). A crash mid-write can leave a partial file, but the backup written
 * first restores it on the next start. A symlink is replaced with a new file
 * (its target must not be touched: systemd-resolved owns it), so that case
 * still uses a temporary name and rename(). */

#define _DEFAULT_SOURCE

#include <mw/resolvconf.h>
#include <mw/branding.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MW_RC_MAGIC "MWRB1"
#define MW_RC_HDR   24 /* 5 magic, 1 kind, 2 reserved, 4 x 4 fields */

static void put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v & 0xff);
    p[1] = (unsigned char)((v >> 8) & 0xff);
    p[2] = (unsigned char)((v >> 16) & 0xff);
    p[3] = (unsigned char)((v >> 24) & 0xff);
}

static unsigned get32(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 |
           (unsigned)p[3] << 24;
}

/* Creates or truncates path, writes all of data, then fixes mode and owner.
 * fsync so a returning success means the bytes are on disk, not just cached. */
static mw_err write_regular(const char *path, const void *data, size_t len,
                            unsigned mode, unsigned uid, unsigned gid)
{
    const unsigned char *p = data;
    size_t off = 0;
    int fd;
    int ok;

    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0)
        return MW_ERR_IO;
    while (off < len) {
        ssize_t n = write(fd, p + off, len - off);

        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        off += (size_t)n;
    }
    ok = off == len && fchmod(fd, (mode_t)(mode & 07777)) == 0 &&
         fchown(fd, (uid_t)uid, (gid_t)gid) == 0 && fsync(fd) == 0;
    if (close(fd) != 0)
        ok = 0;
    return ok ? MW_OK : MW_ERR_IO;
}

static mw_err write_symlink(const char *path, const char *target)
{
    char tmp[MW_RC_PATH_MAX];
    int n;

    n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof tmp)
        return MW_ERR_RANGE;
    (void)unlink(tmp);
    if (symlink(target, tmp) != 0)
        return MW_ERR_IO;
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    return MW_OK;
}

static mw_err read_file(const char *path, char **out, size_t *len,
                        struct stat *st)
{
    unsigned char *buf;
    size_t off = 0;
    int fd;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return MW_ERR_IO;
    if (fstat(fd, st) != 0 || st->st_size < 0 ||
        (unsigned long long)st->st_size > MW_RC_PAYLOAD_MAX) {
        close(fd);
        return MW_ERR_RANGE;
    }
    buf = malloc((size_t)st->st_size + 1);
    if (!buf) {
        close(fd);
        return MW_ERR_NOMEM;
    }
    while (off < (size_t)st->st_size) {
        ssize_t n = read(fd, buf + off, (size_t)st->st_size - off);

        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        off += (size_t)n;
    }
    close(fd);
    if (off != (size_t)st->st_size) {
        free(buf);
        return MW_ERR_IO;
    }
    buf[off] = '\0';
    *out = (char *)buf;
    *len = off;
    return MW_OK;
}

/* Fills kind/mode/uid/gid/payload from what path currently is. */
static mw_err read_state(mw_resolvconf *rc)
{
    struct stat st;
    ssize_t n;

    if (lstat(rc->path, &st) != 0) {
        if (errno == ENOENT) {
            rc->kind = MW_RC_MISSING;
            rc->len = 0;
            rc->payload = NULL;
            return MW_OK;
        }
        return MW_ERR_IO;
    }
    rc->mode = (unsigned)(st.st_mode & 07777);
    rc->uid = (unsigned)st.st_uid;
    rc->gid = (unsigned)st.st_gid;

    if (S_ISLNK(st.st_mode)) {
        char target[MW_RC_PATH_MAX];

        if (st.st_size <= 0 || (size_t)st.st_size >= sizeof target)
            return MW_ERR_RANGE;
        n = readlink(rc->path, target, sizeof target - 1);
        if (n < 0)
            return MW_ERR_IO;
        target[n] = '\0';
        rc->payload = malloc((size_t)n + 1);
        if (!rc->payload)
            return MW_ERR_NOMEM;
        memcpy(rc->payload, target, (size_t)n + 1);
        rc->len = (size_t)n;
        rc->kind = MW_RC_SYMLINK;
        return MW_OK;
    }
    if (S_ISREG(st.st_mode)) {
        char *data = NULL;

        if (read_file(rc->path, &data, &rc->len, &st) != MW_OK)
            return MW_ERR_IO;
        rc->payload = data;
        rc->kind = MW_RC_FILE;
        return MW_OK;
    }
    return MW_ERR_INVALID; /* a directory or device: not something we manage */
}

static mw_err apply_state(const mw_resolvconf *rc)
{
    switch (rc->kind) {
    case MW_RC_MISSING:
        if (unlink(rc->path) != 0 && errno != ENOENT)
            return MW_ERR_IO;
        return MW_OK;
    case MW_RC_SYMLINK:
        return write_symlink(rc->path, rc->payload);
    case MW_RC_FILE:
        return write_regular(rc->path, rc->payload, rc->len, rc->mode, rc->uid,
                             rc->gid);
    default:
        return MW_ERR_INVALID;
    }
}

static mw_err save_backup(const mw_resolvconf *rc)
{
    unsigned char *buf;
    mw_err err;

    if (rc->len > MW_RC_PAYLOAD_MAX)
        return MW_ERR_RANGE;
    buf = malloc(MW_RC_HDR + rc->len);
    if (!buf)
        return MW_ERR_NOMEM;
    memcpy(buf, MW_RC_MAGIC, 5);
    buf[5] = (unsigned char)rc->kind;
    buf[6] = 0;
    buf[7] = 0;
    put32(buf + 8, rc->mode);
    put32(buf + 12, rc->uid);
    put32(buf + 16, rc->gid);
    put32(buf + 20, (unsigned)rc->len);
    if (rc->len > 0)
        memcpy(buf + MW_RC_HDR, rc->payload, rc->len);
    err = write_regular(rc->backup, buf, MW_RC_HDR + rc->len, 0600,
                        (unsigned)geteuid(), (unsigned)getegid());
    free(buf);
    return err;
}

/* Loads a backup into rc (kind/mode/uid/gid/payload). */
static mw_err load_backup(mw_resolvconf *rc)
{
    struct stat st;
    char *buf = NULL;
    size_t len = 0;
    unsigned kind;

    if (read_file(rc->backup, &buf, &len, &st) != MW_OK)
        return MW_ERR_IO;
    if (len < MW_RC_HDR || memcmp(buf, MW_RC_MAGIC, 5) != 0 ||
        (size_t)get32((unsigned char *)buf + 20) != len - MW_RC_HDR) {
        free(buf);
        return MW_ERR_PARSE;
    }
    kind = (unsigned char)buf[5];
    if (kind != MW_RC_MISSING && kind != MW_RC_FILE && kind != MW_RC_SYMLINK) {
        free(buf);
        return MW_ERR_PARSE;
    }
    rc->kind = (int)kind;
    rc->mode = get32((unsigned char *)buf + 8);
    rc->uid = get32((unsigned char *)buf + 12);
    rc->gid = get32((unsigned char *)buf + 16);
    rc->len = len - MW_RC_HDR;
    memmove(buf, buf + MW_RC_HDR, rc->len);
    buf[rc->len] = '\0';
    rc->payload = buf;
    return MW_OK;
}

/* True when the file already carries our takeover marker. */
static int is_ours(const char *path)
{
    char head[256];
    FILE *f;
    size_t n;

    f = fopen(path, "r");
    if (!f)
        return 0;
    n = fread(head, 1, sizeof head - 1, f);
    fclose(f);
    head[n] = '\0';
    return strstr(head, "# " MW_PRODUCT_SLUG ": DNS takeover") != NULL;
}

mw_err mw_rc_capture(mw_resolvconf *rc, const char *path)
{
    mw_resolvconf old;
    mw_err err;

    if (!rc || !path || path[0] == '\0')
        return MW_ERR_INVALID;
    memset(rc, 0, sizeof *rc);
    if (strlen(path) > sizeof rc->path - strlen(MW_PRODUCT_SLUG) - 9)
        return MW_ERR_RANGE;
    (void)snprintf(rc->path, sizeof rc->path, "%s", path);
    (void)snprintf(rc->backup, sizeof rc->backup, "%s.%s-backup", path,
                   MW_PRODUCT_SLUG);

    if (access(rc->backup, F_OK) == 0) {
        memset(&old, 0, sizeof old);
        (void)snprintf(old.path, sizeof old.path, "%s", rc->path);
        (void)snprintf(old.backup, sizeof old.backup, "%s", rc->backup);
        err = load_backup(&old);
        if (err != MW_OK) {
            mw_rc_free(&old);
            return err; /* do not adopt our own takeover as the original */
        }
        err = apply_state(&old);
        mw_rc_free(&old);
        if (err != MW_OK)
            return err;
        (void)unlink(rc->backup);
        rc->recovered = 1;
    }
    return read_state(rc);
}

/* Puts the marker in place. A symlink is replaced, never written through: its
 * target belongs to systemd-resolved. A regular file is rewritten in place,
 * because inside containers it is often a bind mount that rename() rejects. */
static mw_err write_marker(const char *path, const char *data, size_t len)
{
    char tmp[MW_RC_PATH_MAX];
    struct stat st;
    int n;

    if (lstat(path, &st) != 0 || !S_ISLNK(st.st_mode))
        return write_regular(path, data, len, 0644, (unsigned)geteuid(),
                             (unsigned)getegid());
    n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof tmp)
        return MW_ERR_RANGE;
    (void)unlink(tmp);
    if (write_regular(tmp, data, len, 0644, (unsigned)geteuid(),
                      (unsigned)getegid()) != MW_OK) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    return MW_OK;
}

/* The shared tail of every takeover: refuse if one is already in progress,
 * save the original, then put the new bytes in place. */
static mw_err write_owned(mw_resolvconf *rc, const char *data, size_t len)
{
    mw_err err;

    if (access(rc->backup, F_OK) == 0)
        return MW_ERR_INVALID; /* a takeover is already in progress */
    if (is_ours(rc->path))
        return MW_ERR_INVALID; /* ours, but the original is unrecoverable */

    err = save_backup(rc);
    if (err != MW_OK)
        return err;
    err = write_marker(rc->path, data, len);
    if (err != MW_OK) {
        mw_err restore;

        /* The write may have truncated or half-written the file: put the
         * captured original back before dropping the backup. */
        restore = apply_state(rc);
        if (restore != MW_OK)
            return restore; /* backup stays for the next start to recover */
        (void)unlink(rc->backup);
    }
    return err;
}

mw_err mw_rc_point(mw_resolvconf *rc, const char *nameserver)
{
    char content[MW_RC_PATH_MAX + 256];
    int n;

    if (!rc || !nameserver || rc->path[0] == '\0' || nameserver[0] == '\0')
        return MW_ERR_INVALID;
    /* resolv.conf is a line format: a stray space or newline would turn the
     * rest of the string into other directives. Only hex, colon and dot. */
    if (strspn(nameserver, "0123456789abcdefABCDEF:.") != strlen(nameserver))
        return MW_ERR_INVALID;

    n = snprintf(content, sizeof content,
                 "# " MW_PRODUCT_SLUG ": DNS takeover active; the original is"
                 " restored when the daemon stops\n"
                 "nameserver %s\n", nameserver);
    if (n < 0 || (size_t)n >= sizeof content)
        return MW_ERR_RANGE;
    return write_owned(rc, content, (size_t)n);
}

mw_err mw_rc_write(mw_resolvconf *rc, const char *content)
{
    if (!rc || !content || rc->path[0] == '\0')
        return MW_ERR_INVALID;
    return write_owned(rc, content, strlen(content));
}

mw_err mw_rc_restore(mw_resolvconf *rc)
{
    mw_err err;

    if (!rc || rc->path[0] == '\0')
        return MW_ERR_INVALID;
    err = apply_state(rc);
    if (err == MW_OK)
        (void)unlink(rc->backup);
    return err;
}

void mw_rc_free(mw_resolvconf *rc)
{
    if (!rc)
        return;
    free(rc->payload);
    rc->payload = NULL;
    rc->len = 0;
    rc->path[0] = '\0';
    rc->backup[0] = '\0';
}
