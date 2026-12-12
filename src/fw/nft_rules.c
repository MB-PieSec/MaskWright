#include <mw/nft_rules.h>
#include <mw/branding.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>

/* Bounded appender: once anything does not fit, the whole render fails
 * instead of returning a silently truncated ruleset. */
struct out {
    char *p;
    size_t left;
    int full;
};

static void put(struct out *o, const char *s)
{
    size_t n = strlen(s);

    if (o->full)
        return;
    if (n >= o->left) {
        o->full = 1;
        return;
    }
    memcpy(o->p, s, n + 1);
    o->p += n;
    o->left -= n;
}

/* Validates a pin and appends its tcp and udp lines. The address is
 * re-emitted from inet_ntop, so caller text can never inject nft syntax. */
static mw_err put_pin(struct out *o, const mw_nft_pin *pin)
{
    char canon[INET6_ADDRSTRLEN];
    char line[128];
    struct in_addr a4;
    struct in6_addr a6;
    const char *kw;

    if (pin->port < 1 || pin->port > 65535)
        return MW_ERR_INVALID;
    if (inet_pton(AF_INET, pin->addr, &a4) == 1) {
        kw = "ip";
        if (!inet_ntop(AF_INET, &a4, canon, sizeof canon))
            return MW_ERR_INVALID;
    } else if (inet_pton(AF_INET6, pin->addr, &a6) == 1) {
        kw = "ip6";
        if (!inet_ntop(AF_INET6, &a6, canon, sizeof canon))
            return MW_ERR_INVALID;
    } else {
        return MW_ERR_INVALID;
    }

    snprintf(line, sizeof line,
             "        %s daddr %s tcp dport %u accept\n", kw, canon,
             pin->port);
    put(o, line);
    snprintf(line, sizeof line,
             "        %s daddr %s udp dport %u accept\n", kw, canon,
             pin->port);
    put(o, line);
    return MW_OK;
}

mw_err mw_nft_ruleset(const mw_nft_config *cfg, char *out, size_t cap)
{
    struct out o;
    size_t i;

    if (!cfg || !out || cap == 0)
        return MW_ERR_INVALID;
    if (cfg->pin_count > MW_NFT_MAX_PINS)
        return MW_ERR_RANGE;

    out[0] = '\0';
    o.p = out;
    o.left = cap;
    o.full = 0;

    put(&o, "# " MW_PRODUCT_SLUG
            ": generated kill-switch ruleset; replaced as a whole, do not"
            " edit\n"
            "table inet " MW_PRODUCT_SLUG " { }\n"
            "delete table inet " MW_PRODUCT_SLUG "\n"
            "table inet " MW_PRODUCT_SLUG " {\n"
            "    chain output {\n"
            "        type filter hook output priority 0; policy drop;\n"
            "        oifname \"lo\" accept\n");

    for (i = 0; i < cfg->pin_count; i++) {
        mw_err rc = put_pin(&o, &cfg->pins[i]);

        if (rc != MW_OK)
            return rc;
    }

    if (cfg->allow_lan)
        put(&o, "        ip daddr { 10.0.0.0/8, 172.16.0.0/12,"
                " 192.168.0.0/16 } accept\n"
                "        ip6 daddr { fc00::/7, fe80::/10 } accept\n");

    put(&o, "    }\n}\n");

    return o.full ? MW_ERR_RANGE : MW_OK;
}
