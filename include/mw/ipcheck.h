#ifndef MW_IPCHECK_H
#define MW_IPCHECK_H

#include <mw/err.h>
#include <stddef.h>

#define MW_IP_TEXT_MAX 46 /* INET6_ADDRSTRLEN */

/* Settings limits shared by the daemon, its IPC settings command and the UI.
 * Endpoint URLs must be https:// and fit in MW_ENDPOINT_URL_MAX-1 bytes. */
#define MW_ENDPOINT_MAX     4
#define MW_ENDPOINT_URL_MAX 256
#define MW_POLL_MIN_S       1
#define MW_POLL_MAX_S       3600

typedef enum mw_ip_family {
    MW_IP_V4 = 4,
    MW_IP_V6 = 6
} mw_ip_family;

typedef struct mw_public_ip {
    char address[MW_IP_TEXT_MAX]; /* canonical text, NUL-terminated */
    mw_ip_family family;
} mw_public_ip;

/* Parses one IPv4/IPv6 literal, ignoring leading/trailing ASCII whitespace,
 * and stores it in canonical form. */
mw_err mw_ip_parse(const char *text, size_t len, mw_public_ip *out);

/* Queries urls in order and returns the first valid answer. Each URL must be
 * https://. No endpoint is contacted unless the caller passes it.
 * Fixed limits: 5s connect, 10s total, 128-byte response, no redirects. */
mw_err mw_ipcheck_fetch(const char *const *urls, size_t count,
                        mw_public_ip *out);

#endif /* MW_IPCHECK_H */
