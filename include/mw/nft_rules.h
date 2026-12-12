#ifndef MW_NFT_RULES_H
#define MW_NFT_RULES_H

#include <mw/err.h>
#include <stddef.h>

/* The kill-switch ruleset is generated as text and applied as one nft
 * transaction (M3.2b). This header only renders text; nothing here touches
 * the system. */

#define MW_NFT_MAX_PINS 4
#define MW_NFT_ADDR_MAX 46 /* longest IPv6 text plus NUL */

typedef struct mw_nft_pin {
    char addr[MW_NFT_ADDR_MAX]; /* IPv4 or IPv6, validated on generate */
    unsigned port;              /* 1..65535, matched for both tcp and udp */
} mw_nft_pin;

typedef struct mw_nft_config {
    int allow_lan;
    size_t pin_count;
    mw_nft_pin pins[MW_NFT_MAX_PINS];
} mw_nft_config;

/* Renders the "blocked" ruleset: drop all output except loopback, the pinned
 * endpoints, and (optionally) LAN ranges. The text replaces the product's
 * table as a whole. MW_ERR_INVALID for bad arguments/pins, MW_ERR_RANGE when
 * out is too small. */
mw_err mw_nft_ruleset(const mw_nft_config *cfg, char *out, size_t cap);

#endif /* MW_NFT_RULES_H */
