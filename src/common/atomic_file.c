#define _GNU_SOURCE /* O_CLOEXEC, PATH_MAX */

#include <mw/atomic_file.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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

mw_err mw_atomic_save(const char *path, mw_atomic_fill_fn fill, void *ctx)
{
    char tmp[PATH_MAX];
    int fd = -1;
    int n;

    if (!path || !fill)
        return MW_ERR_INVALID;
    n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof tmp)
        return MW_ERR_RANGE;
    (void)unlink(tmp);

    /* Same directory as the target, so rename() stays atomic; O_EXCL stops
     * a pre-existing temp file (or symlink) from being followed. */
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0)
        return MW_ERR_IO;
    if (fill(fd, ctx) == MW_OK && fchmod(fd, 0600) == 0 && fsync(fd) == 0 &&
        close(fd) == 0) {
        fd = -1;
        if (rename(tmp, path) == 0)
            return MW_OK;
    }
    if (fd >= 0)
        (void)close(fd);
    (void)unlink(tmp);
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
