#ifndef MW_NFT_RULES_H
#define MW_NFT_RULES_H

#include <mw/err.h>
#include <stddef.h>

/* The kill-switch ruleset is generated as text and applied as one nft
 * transaction (M3.2b). This header only renders text; nothing here touches
 * the system. */

#define MW_NFT_MAX_PINS 4
#define MW_NFT_ADDR_MAX 46 /* longest IPv6 text plus NUL */

/* Firewall mark on the daemon's own HTTPS sockets (SO_MARK). The blocked
 * ruleset allows exactly this mark, so the IP check can still observe the
 * address while all other output is held. */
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
} mw_nft_config;

/* Parses "1.2.3.4:51820" or "[2001:db8::1]:51820" into a pin. Hostnames and
 * port 0 are rejected: the kill-switch exception must be a literal address,
 * or resolving it would need the network the kill switch is controlling. */
mw_err mw_nft_pin_parse(const char *text, mw_nft_pin *out);

/* Renders the "blocked" ruleset: drop all output except loopback, the pinned
 * endpoints, and (optionally) LAN ranges. The text replaces the product's
 * table as a whole. MW_ERR_INVALID for bad arguments/pins, MW_ERR_RANGE when
 * out is too small. */
mw_err mw_nft_ruleset(const mw_nft_config *cfg, char *out, size_t cap);

#endif /* MW_NFT_RULES_H */
