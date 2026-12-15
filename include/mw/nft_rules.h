#ifndef MW_NFT_RULES_H
#define MW_NFT_RULES_H

#include <mw/err.h>
#include <stddef.h>

/* The kill-switch ruleset is generated as text and applied as one nft
 * transaction (M3.2b). This header only renders text; nothing here touches
 * the system. */

#define MW_NFT_MAX_PINS 4
#define MW_NFT_MAX_EXEMPT 16
#define MW_NFT_IFNAME_MAX 16 /* IFNAMSIZ */
#define MW_NFT_ADDR_MAX 46 /* longest IPv6 text plus NUL */

/* Firewall mark on the daemon's own resolver/check sockets (SO_MARK). The
 * blocked ruleset allows exactly this mark, so protected requests can proceed. */
#define MW_FW_MARK 0x4d570001u

typedef struct mw_nft_pin {
    char addr[MW_NFT_ADDR_MAX]; /* IPv4 or IPv6, validated on generate */
    unsigned port;              /* 1..65535, matched for both tcp and udp */
} mw_nft_pin;

typedef struct mw_nft_config {
    int allow_lan;
    int dns_takeover; /* M4.3: blocked ruleset drops direct 53/853 */
    int ipv6_allow_tunnel; /* M4.4: allow ip6 only via recognized tunnel names */
    size_t pin_count;
    mw_nft_pin pins[MW_NFT_MAX_PINS];
    /* Interfaces exempted from the kill switch (M5.6). Empty means every
     * interface is protected, which is the fail-closed default: a new
     * adapter is covered until the user explicitly exempts it by name. */
    size_t exempt_count;
    char exempt[MW_NFT_MAX_EXEMPT][MW_NFT_IFNAME_MAX];
} mw_nft_config;

/* Linux interface name that is safe to embed in nft text: non-empty, shorter
 * than MW_NFT_IFNAME_MAX, and only [A-Za-z0-9_.:-]. */
int mw_nft_ifname_valid(const char *name);

/* Parses "1.2.3.4:51820" or "[2001:db8::1]:51820" into a pin. Hostnames and
 * port 0 are rejected: the kill-switch exception must be a literal address,
 * or resolving it would need the network the kill switch is controlling. */
mw_err mw_nft_pin_parse(const char *text, mw_nft_pin *out);

/* Formats a parsed pin back as "1.2.3.4:51820" or "[2001:db8::1]:51820", the
 * text mw_nft_pin_parse() accepts. MW_ERR_RANGE when out is too small. */
mw_err mw_nft_pin_format(const mw_nft_pin *pin, char *out, size_t cap);

/* Renders the "blocked" ruleset: drop all output except loopback, the pinned
 * endpoints, exempt interfaces, and (optionally) LAN ranges. The text replaces
 * the product's table as a whole. MW_ERR_INVALID for bad arguments/pins/names,
 * MW_ERR_RANGE when out is too small. */
mw_err mw_nft_ruleset(const mw_nft_config *cfg, char *out, size_t cap);

/* Renders an "armed" ruleset: the product table with a policy-accept output
 * chain holding only the given pre-compiled statements (from
 * mw_rules_compile_nft), in order. This is what user cgroup block/direct
 * rules look like while the kill switch is healthy. It must never carry
 * traffic past a triggered kill switch: callers replace it with the blocked
 * ruleset above the moment the expected IP stops matching. */
mw_err mw_nft_ruleset_rules(const char *lines, char *out, size_t cap);

#endif /* MW_NFT_RULES_H */
