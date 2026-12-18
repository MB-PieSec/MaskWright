#define _GNU_SOURCE /* O_CLOEXEC, O_DIRECTORY, O_NOFOLLOW, PATH_MAX */

#include <mw/atomic_file.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

mw_err mw_write_all_fd(int fd, const void *buf, size_t len)
{
    const unsigned char *p = buf;

    while (len > 0) {
        ssize_t w = write(fd, p, len);

        if (w < 0 && errno == EINTR)
            continue;
        if (w <= 0)
            return MW_ERR_IO;
        p += (size_t)w;
        len -= (size_t)w;
    }
    return MW_OK;
}

struct data_ctx {
    const void *data;
    size_t len;
};

static mw_err fill_data(int fd, void *ctx)
{
    const struct data_ctx *d = ctx;

    return mw_write_all_fd(fd, d->data, d->len);
}

/* Random suffix for the temp name. O_EXCL is the real safety property; the
 * suffix only needs to avoid collisions across processes and retries. */
static unsigned long long temp_nonce(void)
{
    unsigned long long value = 0;
    ssize_t got;
    struct timespec ts;

    do {
        got = getrandom(&value, sizeof value, 0);
    } while (got < 0 && errno == EINTR);
    if (got == (ssize_t)sizeof value)
        return value;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0)
        value = ((unsigned long long)ts.tv_sec << 32) ^
                (unsigned long long)ts.tv_nsec;
    value ^= (unsigned long long)getpid() << 16;
    value ^= (unsigned long long)(size_t)&value;
    return value * 0x9e3779b97f4a7c15ULL;
}

mw_err mw_atomic_save(const char *path, mw_atomic_fill_fn fill, void *ctx)
{
    char tmpname[PATH_MAX];
    char parent[PATH_MAX];
    const char *slash;
    const char *base;
    struct stat st;
    int dirfd = -1;
    int fd = -1;
    int created = 0;
    int renamed = 0;
    int i;
    int n;

    if (!path || !fill)
        return MW_ERR_INVALID;
    slash = strrchr(path, '/');
    if (!slash) {
        parent[0] = '.';
        parent[1] = '\0';
        base = path;
    } else if (slash == path) {
        parent[0] = '/';
        parent[1] = '\0';
        base = slash + 1;
    } else {
        size_t plen = (size_t)(slash - path);

        if (plen >= sizeof parent)
            return MW_ERR_RANGE;
        memcpy(parent, path, plen);
        parent[plen] = '\0';
        base = slash + 1;
    }
    if (base[0] == '\0' || strcmp(base, ".") == 0 ||
        strcmp(base, "..") == 0)
        return MW_ERR_INVALID;

    /* Reject non-canonical parent forms that would make open(O_NOFOLLOW)
     * follow a symlink final component (trailing slash, final "." or "..").
     * "." itself is the ordinary no-slash relative path. */
    if (strcmp(parent, ".") != 0) {
        size_t plen = strlen(parent);
        const char *last;

        if (plen > 1 && parent[plen - 1] == '/')
            return MW_ERR_IO;
        last = strrchr(parent, '/');
        last = last ? last + 1 : parent;
        if (strcmp(last, ".") == 0 || strcmp(last, "..") == 0)
            return MW_ERR_IO;
    }

    /* Validate the parent directory once, then use that same dirfd for every
     * operation so the path string is never re-resolved mid-save. */
    dirfd = open(parent, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dirfd < 0)
        return MW_ERR_IO;
    if (fstat(dirfd, &st) != 0 || !S_ISDIR(st.st_mode) ||
        (st.st_uid != 0 && st.st_uid != geteuid()) ||
        (st.st_mode & 0002) != 0) {
        (void)close(dirfd);
        return MW_ERR_IO;
    }

    /* Unique name relative to the validated dirfd: O_EXCL/O_NOFOLLOW mean a
     * pre-existing file or symlink is never opened or unlinked. */
    for (i = 0; i < 128; i++) {
        unsigned long long nonce = temp_nonce() ^ (unsigned long long)i;

        n = snprintf(tmpname, sizeof tmpname, "%s.tmp.%016llx", base, nonce);
        if (n < 0 || (size_t)n >= sizeof tmpname) {
            (void)close(dirfd);
            return MW_ERR_RANGE;
        }
        fd = openat(dirfd, tmpname,
                    O_RDWR | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                    0600);
        if (fd >= 0) {
            created = 1;
            break;
        }
        if (errno != EEXIST)
            break;
    }
    if (!created)
        goto fail;
    if (fill(fd, ctx) != MW_OK || fchmod(fd, 0600) != 0 ||
        fsync(fd) != 0)
        goto fail;
    if (close(fd) != 0) {
        fd = -1;
        goto fail;
    }
    fd = -1;
    if (renameat(dirfd, tmpname, dirfd, base) != 0)
        goto fail;
    renamed = 1;
    /* The target now has the new contents; a failed directory fsync means
     * durability is not confirmed, so report that without touching target. */
    if (fsync(dirfd) != 0) {
        (void)close(dirfd);
        return MW_ERR_DURABILITY;
    }
    (void)close(dirfd);
    return MW_OK;

fail:
    if (fd >= 0)
        (void)close(fd);
    if (created && !renamed)
        (void)unlinkat(dirfd, tmpname, 0);
    if (dirfd >= 0)
        (void)close(dirfd);
    return MW_ERR_IO;
}

mw_err mw_atomic_write(const char *path, const void *data, size_t len)
{
    struct data_ctx ctx;

    if (!data && len > 0)
        return MW_ERR_INVALID;
    ctx.data = data;
    ctx.len = len;
    return mw_atomic_save(path, fill_data, &ctx);
}
