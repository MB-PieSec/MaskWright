/* Test-only LD_PRELOAD shim: when MW_TEST_FAIL_DIR_FSYNC=1, fsync() on a
 * directory fails with EIO so daemon persistence callers can be exercised in
 * their post-rename durability-warning path without touching real hardware. */
#define _GNU_SOURCE

#include <dlfcn.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef int (*fsync_fn)(int);

static fsync_fn real_fsync;

int fsync(int fd)
{
    struct stat st;

    if (!real_fsync) {
        union {
            void *sym;
            fsync_fn fn;
        } u;

        u.sym = dlsym(RTLD_NEXT, "fsync");
        if (!u.sym) {
            errno = ENOSYS;
            return -1;
        }
        real_fsync = u.fn;
    }
    {
        const char *fail = getenv("MW_TEST_FAIL_DIR_FSYNC");

        if (fail && strcmp(fail, "1") == 0 && fstat(fd, &st) == 0 &&
            S_ISDIR(st.st_mode)) {
            errno = EIO;
            return -1;
        }
    }
    return real_fsync(fd);
}
