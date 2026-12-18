#ifndef MW_TLS_H
#define MW_TLS_H

#include <mw/err.h>
#include <stddef.h>

/* Outbound TLS CA trust policy for HTTPS GET/POST and DNS-over-TLS. Normal
 * operation uses the system trust store. An operator or packaged test may
 * override it with SSL_CERT_FILE; it replaces (not augments) the trust store,
 * and the file must be an absolute, regular, non-symlink readable file owned
 * by root or the current effective uid and not group/world writable. If the
 * variable is set but invalid, calls fail closed instead of falling back to
 * the system store.
 *
 * On MW_OK: *fd is -1 when no override is active, or an open descriptor for
 * the bundle and proc_path is "/proc/self/fd/<fd>" (stable against path swaps
 * while the descriptor stays open). The caller closes *fd. */
mw_err mw_tls_ca_override_open(int *fd, char *proc_path, size_t cap);

#endif /* MW_TLS_H */
