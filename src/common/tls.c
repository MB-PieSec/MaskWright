/* Validated SSL_CERT_FILE override shared by HTTPS and DNS-over-TLS. */

#define _DEFAULT_SOURCE

#include <mw/tls.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

mw_err mw_tls_ca_override_open(int *fd, char *proc_path, size_t cap)
{
    const char *path = getenv("SSL_CERT_FILE");
    struct stat st;
    int out_fd;
    int n;

    if (!fd || !proc_path || cap == 0)
        return MW_ERR_INVALID;
    *fd = -1;
    proc_path[0] = '\0';
    /* SSL_CERT_DIR would make libcurl/OpenSSL consult unvalidated directory
     * trust anchors; the product supports only the file override explicitly. */
    if (getenv("SSL_CERT_DIR") != NULL)
        return MW_ERR_INVALID;
    if (!path)
        return MW_OK;
    if (path[0] != '/')
        return MW_ERR_INVALID;
    out_fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (out_fd < 0)
        return MW_ERR_IO;
    if (fstat(out_fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 ||
        (st.st_uid != 0 && st.st_uid != geteuid()) ||
        (st.st_mode & 0022) != 0) {
        (void)close(out_fd);
        return MW_ERR_IO;
    }
    n = snprintf(proc_path, cap, "/proc/self/fd/%d", out_fd);
    if (n < 0 || (size_t)n >= cap) {
        (void)close(out_fd);
        return MW_ERR_RANGE;
    }
    *fd = out_fd;
    return MW_OK;
}
