#ifndef MW_ATOMIC_FILE_H
#define MW_ATOMIC_FILE_H

#include <mw/err.h>
#include <stddef.h>

/* Atomic file replacement shared by the settings/config/history saves
 * (BUG-009/048/052): write a temp file in the same directory (mode 0600,
 * O_EXCL), fsync it, then rename over the target. Every failure path
 * closes the fd and unlinks the temp file — the old per-file copies
 * leaked the fd whenever an early condition short-circuited the chain. */
typedef mw_err (*mw_atomic_fill_fn)(int fd, void *ctx);

/* Writes all bytes, retrying on EINTR. MW_ERR_IO on any failure. */
mw_err mw_write_all_fd(int fd, const void *buf, size_t len);

/* Runs fill(fd, ctx) against a fresh temp file, fsyncs, closes and
 * renames it over path. On any failure the temp file is removed and
 * the fd is closed before returning. */
mw_err mw_atomic_save(const char *path, mw_atomic_fill_fn fill, void *ctx);

/* Convenience form for whole-buffer payloads. */
mw_err mw_atomic_write(const char *path, const void *data, size_t len);

#endif
