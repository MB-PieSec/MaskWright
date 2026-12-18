#include <mw/nft_rules.h>
#include <mw/branding.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int mw_nft_ifname_valid(const char *name)
{
    size_t i, len;

    if (!name)
        return 0;
    len = strlen(name);
    if (len == 0 || len >= MW_NFT_IFNAME_MAX)
        return 0;
    for (i = 0; i < len; i++) {
        char c = name[i];

        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' ||
              c == ':'))
            return 0;
    }
    return 1;
}

mw_err mw_nft_pin_parse(const char *s, mw_nft_pin *out)
{
    const char *host = s;
    const char *colon;
    char hostbuf[MW_NFT_ADDR_MAX];
    struct in_addr a4;
    struct in6_addr a6;
    unsigned long port;
    char *end;
    size_t host_len;

    if (!s || !out)
        return MW_ERR_INVALID;
    if (s[0] == '[') {
        const char *close = strchr(s, ']');

        if (!close || close[1] != ':')
            return MW_ERR_INVALID;
        host = s + 1;
        host_len = (size_t)(close - host);
        colon = close + 1;
    } else {
        colon = strrchr(s, ':');
        if (!colon)
            return MW_ERR_INVALID;
        host_len = (size_t)(colon - s);
    }
    if (host_len == 0 || host_len >= sizeof hostbuf)
        return MW_ERR_INVALID;
    memcpy(hostbuf, host, host_len);
    hostbuf[host_len] = '\0';

    if (inet_pton(AF_INET, hostbuf, &a4) != 1 &&
        inet_pton(AF_INET6, hostbuf, &a6) != 1)
        return MW_ERR_INVALID;

    errno = 0;
    port = strtoul(colon + 1, &end, 10);
    if (errno != 0 || *end != '\0' || port < 1 || port > 65535)
        return MW_ERR_INVALID;

    memcpy(out->addr, hostbuf, host_len + 1);
    out->port = (unsigned)port;
    return MW_OK;
}

mw_err mw_nft_pin_format(const mw_nft_pin *pin, char *out, size_t cap)
{
    int n;

    if (!pin || !out || pin->port == 0 || pin->addr[0] == '\0')
        return MW_ERR_INVALID;
    if (strchr(pin->addr, ':'))
        n = snprintf(out, cap, "[%s]:%u", pin->addr, pin->port);
    else
        n = snprintf(out, cap, "%s:%u", pin->addr, pin->port);
    if (n < 0 || (size_t)n >= cap)
        return MW_ERR_RANGE;
    return MW_OK;
}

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
    if (cfg->exempt_count > MW_NFT_MAX_EXEMPT)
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
    {
        char line[64];

        snprintf(line, sizeof line, "        meta mark 0x%08x accept\n",
                 MW_FW_MARK);
        put(&o, line);
    }

    if (cfg->exempt_count > 0) {
        put(&o, "        oifname { ");
        for (i = 0; i < cfg->exempt_count; i++) {
            if (!mw_nft_ifname_valid(cfg->exempt[i]))
                return MW_ERR_INVALID;
            if (i > 0)
                put(&o, ", ");
            put(&o, "\"");
            put(&o, cfg->exempt[i]);
            put(&o, "\"");
        }
        put(&o, " } accept\n");
    }

    /* First-match chain: explicit accepts (pins and LAN) must precede the
     * blanket IPv6 drop; pins must precede the DNS-takeover drops so a
     * pinned endpoint on 53/853 stays reachable. DNS drops stay before
     * allow-LAN so direct DNS to a LAN resolver remains blocked. */
    for (i = 0; i < cfg->pin_count; i++) {
        mw_err rc = put_pin(&o, &cfg->pins[i]);

        if (rc != MW_OK)
            return rc;
    }

    if (cfg->dns_takeover) {
        put(&o, "        udp dport 53 drop\n");
        put(&o, "        tcp dport 53 drop\n");
        put(&o, "        udp dport 853 drop\n");
        put(&o, "        tcp dport 853 drop\n");
    }

    if (cfg->ipv6_allow_tunnel)
        put(&o, "        meta nfproto ipv6 oifname { \"tun*\", \"wg*\","
                " \"ppp*\", \"tap*\", \"ipsec*\", \"vti*\", \"gre*\","
                " \"sit*\", \"nordlynx*\", \"tailscale*\", \"utun*\","
                " \"zt*\" } accept\n");

    if (cfg->allow_lan)
        put(&o, "        ip daddr { 10.0.0.0/8, 172.16.0.0/12,"
                " 192.168.0.0/16 } accept\n"
                "        ip6 daddr { fc00::/7, fe80::/10 } accept\n");

    put(&o, "        meta nfproto ipv6 drop\n");

    put(&o, "    }\n}\n");

    return o.full ? MW_ERR_RANGE : MW_OK;
}

mw_err mw_nft_ruleset_rules(const char *lines, char *out, size_t cap)
{
    struct out o;

    if (!lines || !out || cap == 0)
        return MW_ERR_INVALID;

    out[0] = '\0';
    o.p = out;
    o.left = cap;
    o.full = 0;

    put(&o, "# " MW_PRODUCT_SLUG
            ": generated user-rules ruleset; replaced as a whole\n"
            "table inet " MW_PRODUCT_SLUG " { }\n"
            "delete table inet " MW_PRODUCT_SLUG "\n"
            "table inet " MW_PRODUCT_SLUG " {\n"
            "    chain output {\n"
            "        type filter hook output priority 0; policy accept;\n");
    put(&o, lines); /* caller text from mw_rules_compile_nft (validated) */
    put(&o, "    }\n}\n");

    return o.full ? MW_ERR_RANGE : MW_OK;
}
