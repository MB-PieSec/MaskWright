#include "mw_test.h"
#include <mw/wfp_rules.h>
#include <string.h>

int main(void)
{
    mw_wfp_config cfg;
    mw_wfp_pin pin;
    mw_wfp_rules parsed;
    char out[4096];
    char small[8];

    /* Pin parsing/formatting mirrors the Linux ruleset format. */
    MW_CHECK(mw_wfp_pin_parse("1.2.3.4:51820", &pin) == MW_OK);
    MW_CHECK_STR(pin.addr, "1.2.3.4");
    MW_CHECK(pin.port == 51820);
    MW_CHECK(mw_wfp_pin_parse("[2001:db8::1]:443", &pin) == MW_OK);
    MW_CHECK(pin.port == 443);
    MW_CHECK(mw_wfp_pin_format(&pin, out, sizeof out) == MW_OK);
    MW_CHECK_STR(out, "[2001:db8::1]:443");
    MW_CHECK(mw_wfp_pin_parse("example.com:443", &pin) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_pin_parse("1.2.3.4:0", &pin) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_pin_parse("1.2.3.4:65536", &pin) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_pin_parse("1.2.3.4", &pin) == MW_ERR_INVALID);

    memset(&cfg, 0, sizeof cfg);
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_OK);
    MW_CHECK_STR(out, "block\nallow loopback\n");
    MW_CHECK(mw_wfp_rules_parse(out, &parsed) == MW_OK);
    MW_CHECK(parsed.count == 2);
    MW_CHECK(parsed.rules[0].type == MW_WFP_RULE_BLOCK);
    MW_CHECK(parsed.rules[1].type == MW_WFP_RULE_LOOPBACK);

    cfg.allow_lan = 1;
    MW_CHECK(mw_wfp_pin_parse("203.0.113.5:51820", &cfg.pins[0]) == MW_OK);
    cfg.pin_count = 1;
    MW_CHECK(mw_wfp_pin_parse("[2001:db8::2]:1194", &cfg.pins[1]) == MW_OK);
    cfg.pin_count = 2;
    memcpy(cfg.exempt[0], "Ethernet 2", sizeof "Ethernet 2");
    cfg.exempt_count = 1;
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_OK);
    MW_CHECK_STR(out,
                 "block\nallow loopback\nallow lan\n"
                 "allow 203.0.113.5:51820\nallow [2001:db8::2]:1194\n"
                 "allow-if Ethernet 2\n");
    MW_CHECK(mw_wfp_rules_parse(out, &parsed) == MW_OK);
    MW_CHECK(parsed.count == 6);
    MW_CHECK(parsed.rules[3].type == MW_WFP_RULE_PIN &&
             parsed.rules[3].port == 51820 && !parsed.rules[3].ipv6);
    MW_CHECK(parsed.rules[4].type == MW_WFP_RULE_PIN &&
             parsed.rules[4].ipv6);
    MW_CHECK(parsed.rules[5].type == MW_WFP_RULE_IF);
    MW_CHECK_STR(parsed.rules[5].ifname, "Ethernet 2");

    /* Bounds are errors, never silent truncation. */
    MW_CHECK(mw_wfp_ruleset(&cfg, small, sizeof small) == MW_ERR_RANGE);
    cfg.pin_count = MW_WFP_MAX_PINS + 1;
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.pin_count = 0;
    memcpy(cfg.exempt[0], "bad\nname", sizeof "bad\nname");
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.exempt_count = 0;

    /* Fail-closed grammar: block is required and may appear only once. */
    MW_CHECK(mw_wfp_rules_parse("allow loopback\n", &parsed) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("block\nblock\n", &parsed) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("block\nbogus\n", &parsed) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("block\nallow 1.2.3.4:0\n", &parsed) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("block\nallow-if \n", &parsed) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("  # comment\nblock\r\n\r\nallow lan\n",
                                &parsed) == MW_OK);
    MW_CHECK(parsed.count == 2);

    /* App rules are a separate fail-closed ruleset, never an exception to the
     * kill switch. The parser preserves their order for WFP weights. */
    memset(&cfg, 0, sizeof cfg);
    cfg.no_block = 1;
    cfg.app_count = 2;
    cfg.apps[0].allow = 0;
    memcpy(cfg.apps[0].path, "C:\\\\Apps\\\\blocked.exe", 22);
    cfg.apps[1].allow = 1;
    memcpy(cfg.apps[1].path, "\\\\server\\\\tool.exe", 19);
    MW_CHECK(mw_wfp_app_path_valid(cfg.apps[0].path));
    MW_CHECK(mw_wfp_app_path_valid(cfg.apps[1].path));
    MW_CHECK(!mw_wfp_app_path_valid("tool.exe"));
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_OK);
    MW_CHECK_STR(out, "block-app C:\\\\Apps\\\\blocked.exe\n"
                      "allow-app \\\\server\\\\tool.exe\n");
    MW_CHECK(mw_wfp_rules_parse(out, &parsed) == MW_OK);
    MW_CHECK(parsed.count == 2);
    MW_CHECK(parsed.rules[0].type == MW_WFP_RULE_APP_BLOCK);
    MW_CHECK(parsed.rules[1].type == MW_WFP_RULE_APP_ALLOW);
    MW_CHECK(mw_wfp_rules_parse("block\nblock-app C:\\\\x.exe\n", &parsed) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("block-app C:\\\\x.exe\nallow loopback\n",
                                &parsed) == MW_ERR_INVALID);
    MW_CHECK(mw_wfp_rules_parse("allow loopback\nblock-app C:\\\\x.exe\n",
                                &parsed) == MW_ERR_INVALID);
    cfg.no_block = 0;
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);
    cfg.no_block = 1;
    cfg.app_count = 0;
    MW_CHECK(mw_wfp_ruleset(&cfg, out, sizeof out) == MW_ERR_INVALID);

    return mw_test_failures ? 1 : 0;
}
