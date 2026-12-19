#ifndef MW_DNSQUERY_H
#define MW_DNSQUERY_H

#include <mw/err.h>
#include <stddef.h>

#define MW_DNS_ADDR_MAX 46 /* longest IPv6 text plus NUL */
#define MW_DNS_MAX_ADDRS 4

/* Copies the A/AAAA records out of one DNS response, skipping CNAMEs and
 * anything it does not understand. Returns the number found (0 for a reply
 * that is not a successful DNS response). Pure: safe to call with hostile
 * bytes, so it is tested directly. */
size_t mw_dns_answer_addrs(const unsigned char *pkt, size_t len,
                           char addrs[][MW_DNS_ADDR_MAX], size_t max);

/* Resolves host through the system nameservers over TCP, with the sockets
 * marked MW_FW_MARK so the query still leaves while the kill switch blocks
 * everything else. Uses systemd-resolved's upstream list when it exists,
 * because its 127.0.0.53 stub forwards over unmarked sockets. This is only for
 * the daemon's own endpoint lookups; user traffic goes to the forwarder in
 * mw/dns.h once the system is pointed at it (M4.2). All nameservers and
 * A/AAAA attempts share one bounded (~2s) query deadline, so a slow or
 * trickling server cannot stall the caller indefinitely. Returns MW_ERR_IO
 * when nothing answers; *count is then 0. */
mw_err mw_dns_query(const char *host, char addrs[][MW_DNS_ADDR_MAX],
                    size_t max, size_t *count);

#endif /* MW_DNSQUERY_H */
