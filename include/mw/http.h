#ifndef MW_HTTP_H
#define MW_HTTP_H

#include <mw/err.h>
#include <stddef.h>

/* Fetches an https:// URL and stores the body in buf, NUL-terminated.
 * Only HTTP 200 is accepted. TLS is verified, redirects are not followed,
 * proxy environment variables are ignored, and libcurl signals are off.
 * Fixed limits: 5s connect, 10s total, no body larger than cap-1 bytes.
 * On success *len is the body length (excluding the NUL). */
mw_err mw_http_get(const char *url, char *buf, size_t cap, size_t *len);

#endif /* MW_HTTP_H */
