#include "mw_test.h"
#include <mw/branding.h>
#include <mw/nft_rules.h>
#include <stdio.h>
#include <string.h>

static void expect(const char *text, const char *needle)
{
    MW_CHECK(strstr(text, needle) != NULL);
}

int main(void)
{
    mw_nft_config cfg;
    char out[4096];

    memset(&cfg, 0, sizeof cfg);

    /* Default: everything blocked except loopback, and the table is replaced
     * as a whole so repeated applies cannot stack rules. */
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "table inet " MW_PRODUCT_SLUG);
    expect(out, "delete table inet " MW_PRODUCT_SLUG);
    expect(out, "type filter hook output priority 0; policy drop;");
    expect(out, "oifname \"lo\" accept");
    MW_CHECK(strstr(out, "10.0.0.0/8") == NULL);
    {
        char mark[48];

        snprintf(mark, sizeof mark, "meta mark 0x%08x accept", MW_FW_MARK);
        expect(out, mark);
    }

    /* DNS takeover allows only the marked resolver path plus loopback; direct
     * DNS and DoT are not allowed to bypass the local forwarder. */
    cfg.dns_takeover = 1;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "udp dport 53 drop");
    expect(out, "tcp dport 53 drop");
    expect(out, "udp dport 853 drop");
    expect(out, "tcp dport 853 drop");

    /* Pinned endpoints are emitted canonically as tcp and udp. */
    cfg.pin_count = 2;
    snprintf(cfg.pins[0].addr, sizeof cfg.pins[0].addr, "%s", "203.0.113.9");
    cfg.pins[0].port = 51820;
    snprintf(cfg.pins[1].addr, sizeof cfg.pins[1].addr, "%s",
             "2001:0db8:0:0:0:0:0:0001");
    cfg.pins[1].port = 443;
    cfg.allow_lan = 1;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "ip daddr 203.0.113.9 tcp dport 51820 accept");
    expect(out, "ip daddr 203.0.113.9 udp dport 51820 accept");
    expect(out, "ip6 daddr 2001:db8::1 tcp dport 443 accept");
    expect(out, "ip6 daddr 2001:db8::1 udp dport 443 accept");
    expect(out, "ip daddr { 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16 }"
                " accept");
    expect(out, "ip6 daddr { fc00::/7, fe80::/10 } accept");

    /* IPv6 is blocked by default. An opt-in tunnel exception is name-based,
     * so a newly-created VPN interface is covered without index updates. */
    cfg.dns_takeover = 0;
    cfg.ipv6_allow_tunnel = 0;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "meta nfproto ipv6 drop");
    MW_CHECK(strstr(out, "oifname { \"tun*\"") == NULL);

    cfg.ipv6_allow_tunnel = 1;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "meta nfproto ipv6 oifname { \"tun*\", \"wg*\"");
    expect(out, "\"tailscale*\", \"utun*\", \"zt*\" } accept");

    /* Exempt interfaces are the only traffic let out beside loopback, pins and
     * LAN. Names are validated because they are pasted into nft text. */
    cfg.ipv6_allow_tunnel = 0;
    cfg.allow_lan = 0;
    cfg.pin_count = 0;
    cfg.exempt_count = 1;
    snprintf(cfg.exempt[0], sizeof cfg.exempt[0], "%s", "wg0");
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "oifname { \"wg0\" } accept");
    cfg.exempt_count = 2;
    snprintf(cfg.exempt[1], sizeof cfg.exempt[1], "%s", "eth0.100");
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    expect(out, "oifname { \"wg0\", \"eth0.100\" } accept");
    snprintf(cfg.exempt[1], sizeof cfg.exempt[1], "%s", "eth0\" accept\n");
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.exempt_count = 0;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_OK);
    MW_CHECK(strstr(out, "oifname {") == NULL);
    cfg.exempt_count = MW_NFT_MAX_EXEMPT + 1;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_RANGE);
    cfg.exempt_count = 0;

    MW_CHECK(mw_nft_ifname_valid("wg0"));
    MW_CHECK(mw_nft_ifname_valid("eth0.100"));
    MW_CHECK(mw_nft_ifname_valid("123456789012345"));
    MW_CHECK(!mw_nft_ifname_valid("1234567890123456"));
    MW_CHECK(!mw_nft_ifname_valid(""));
    MW_CHECK(!mw_nft_ifname_valid("bad name"));
    MW_CHECK(!mw_nft_ifname_valid("bad\"name"));
    MW_CHECK(!mw_nft_ifname_valid(NULL));

    /* The armed (user-rules) ruleset: policy accept, statements verbatim,
     * same table replace pattern. Empty statements are a valid table. */
    MW_CHECK(mw_nft_ruleset_rules(
                 "        socket cgroupv2 level 2 \"a/b\" drop\n",
                 out, sizeof out) == MW_OK);
    expect(out, "type filter hook output priority 0; policy accept;");
    expect(out, "socket cgroupv2 level 2 \"a/b\" drop");
    expect(out, "delete table inet " MW_PRODUCT_SLUG);
    MW_CHECK(strstr(out, "policy drop") == NULL);
    MW_CHECK(mw_nft_ruleset_rules("", out, sizeof out) == MW_OK);
    expect(out, "policy accept;");
    MW_CHECK(mw_nft_ruleset_rules(NULL, out, sizeof out) == MW_ERR_INVALID);
    MW_CHECK(mw_nft_ruleset_rules("x", NULL, 10) == MW_ERR_INVALID);
    MW_CHECK(mw_nft_ruleset_rules("x", out, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_nft_ruleset_rules("x", out, 16) == MW_ERR_RANGE);

    /* Bad arguments. */
    MW_CHECK(mw_nft_ruleset(NULL, out, sizeof out) == MW_ERR_INVALID);
    MW_CHECK(mw_nft_ruleset(&cfg, NULL, 10) == MW_ERR_INVALID);
    MW_CHECK(mw_nft_ruleset(&cfg, out, 0) == MW_ERR_INVALID);
    cfg.pin_count = MW_NFT_MAX_PINS + 1;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_RANGE);

    /* Bad pins never reach the ruleset text. */
    cfg.pin_count = 1;
    snprintf(cfg.pins[0].addr, sizeof cfg.pins[0].addr, "%s", "203.0.113.9");
    cfg.pins[0].port = 0;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.pins[0].port = 65536;
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.pins[0].port = 51820;
    snprintf(cfg.pins[0].addr, sizeof cfg.pins[0].addr, "%s",
             "203.0.113.9 accept\n");
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    snprintf(cfg.pins[0].addr, sizeof cfg.pins[0].addr, "%s",
             "vpn.example.com");
    MW_CHECK(mw_nft_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);

    /* A short buffer fails instead of returning a truncated ruleset. */
    cfg.pin_count = 0;
    cfg.allow_lan = 0;
    MW_CHECK(mw_nft_ruleset(&cfg, out, 16) == MW_ERR_RANGE);

    /* Pin parsing: only literal addresses with a real port. */
    {
        mw_nft_pin pin;

        MW_CHECK(mw_nft_pin_parse("203.0.113.9:51820", &pin) == MW_OK);
        MW_CHECK_STR(pin.addr, "203.0.113.9");
        MW_CHECK(pin.port == 51820);
        MW_CHECK(mw_nft_pin_parse("[2001:db8::1]:443", &pin) == MW_OK);
        MW_CHECK_STR(pin.addr, "2001:db8::1");
        MW_CHECK(pin.port == 443);

        MW_CHECK(mw_nft_pin_parse("vpn.example.com:51820", &pin) ==
                 MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9:0", &pin) == MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9:65536", &pin) ==
                 MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9:", &pin) == MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9", &pin) == MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9:51820x", &pin) ==
                 MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("[2001:db8::1]", &pin) == MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse(NULL, &pin) == MW_ERR_INVALID);
        MW_CHECK(mw_nft_pin_parse("203.0.113.9:51820", NULL) ==
                 MW_ERR_INVALID);

        /* Formatting round-trips, because that text is what the settings file
         * stores and the parser reads back on the next start. */
        {
            char text[64];

            MW_CHECK(mw_nft_pin_parse("203.0.113.9:51820", &pin) == MW_OK);
            MW_CHECK(mw_nft_pin_format(&pin, text, sizeof text) == MW_OK);
            MW_CHECK_STR(text, "203.0.113.9:51820");
            MW_CHECK(mw_nft_pin_parse("[2001:db8::1]:443", &pin) == MW_OK);
            MW_CHECK(mw_nft_pin_format(&pin, text, sizeof text) == MW_OK);
            MW_CHECK_STR(text, "[2001:db8::1]:443");
            MW_CHECK(mw_nft_pin_format(&pin, text, 8) == MW_ERR_RANGE);
            MW_CHECK(mw_nft_pin_format(NULL, text, sizeof text) ==
                     MW_ERR_INVALID);
        }
    }

    return mw_test_failures ? 1 : 0;
}
