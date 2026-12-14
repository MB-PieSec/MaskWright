#ifndef MW_DNS_H
#define MW_DNS_H

#include <mw/err.h>
#include <mw/profile.h>
#include <mw/rules.h>
#include <stddef.h>

/* The daemon's local DNS forwarder (M4.1): DNS over UDP to one configured
 * upstream using plain UDP, HTTPS POST, or TLS. It is how user traffic reaches
 * a resolver when the daemon points the system at this listener (M4.2) and how
 * DNS policy is enforced later (M4.3/M7.3). Queries are forwarded byte for
 * byte. Nothing is logged per query: browsing hostnames never reach the log. */

#define MW_DNS_MSG_MAX 4096 /* larger UDP replies are dropped, not truncated */

typedef struct mw_dns mw_dns;

/* Both specs are "ADDR:PORT" or "[ADDR]:PORT" literals; port 0 in the listen
 * spec asks the kernel for a free port. Hostnames are rejected: a forwarder
 * must not need DNS to find its upstream, or a kill switch block could never
 * be resolved. */
mw_err mw_dns_open(const char *listen_spec, const char *upstream_spec,
                   mw_dns **out);

/* Opens the same local UDP listener with HTTPS DNS POST (M4.5a) instead of a
 * plain UDP upstream. doh_url must be https:// and is used verbatim for POST;
 * the application/dns-message body and response must be bounded DNS wire. */
mw_err mw_dns_open_doh(const char *listen_spec, const char *doh_url,
                       mw_dns **out);

/* Opens the listener with DNS-over-TLS (M4.5b). dot_spec is HOST:PORT or
 * [IPv6]:PORT; port 0 is rejected and the TLS peer name/IP is verified. */
mw_err mw_dns_open_dot(const char *listen_spec, const char *dot_spec,
                       mw_dns **out);

/* The listening socket, for the daemon's poll loop. */
int mw_dns_fd(const mw_dns *dns);

/* The port actually bound (useful when the spec asked for 0). */
unsigned mw_dns_port(const mw_dns *dns);

/* The nameserver line resolv.conf would need to reach this listener: its bound
 * address, canonical, written to out. MW_ERR_INVALID when the listener is on a
 * wildcard address or on any port but 53, because resolv.conf carries neither
 * a port field nor a sensible meaning for "every address". */
mw_err mw_dns_nameserver(const mw_dns *dns, char *out, size_t cap);

/* Reads one pending datagram, forwards it, and sends the reply back to the
 * sender. Blocks for at most ~2s per query, so it is safe to call from the
 * poll loop. Invalid or oversized queries are dropped and count as success;
 * MW_ERR_TIMEOUT/IO means the upstream did not answer. */
mw_err mw_dns_handle(mw_dns *dns);

/* Installs the resolver identity used to enforce site/domain rules
 * (mw_rules_dns_decide) on every query. The set and profiles are copied, so
 * the caller keeps ownership. ip/country may be "" when unknown; a pinned
 * expectation is then refused (fail closed). Passing NULL clears policy. */
mw_err mw_dns_set_rules(mw_dns *dns, const mw_rule_set *rules,
                        const mw_profile_set *profiles, const char *ip,
                        const char *country);

void mw_dns_close(mw_dns *dns);

#endif /* MW_DNS_H */
