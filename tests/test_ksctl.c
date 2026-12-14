#include "mw_test.h"
#include <mw/ksctl.h>
#include <string.h>

static mw_public_ip ip_of(const char *text)
{
    mw_public_ip out;

    memset(&out, 0, sizeof out);
    MW_CHECK(mw_ip_parse(text, strlen(text), &out) == MW_OK);
    return out;
}

static mw_nft_config config(void)
{
    mw_nft_config cfg;

    memset(&cfg, 0, sizeof cfg);
    MW_CHECK(mw_nft_pin_parse("203.0.113.9:51820", &cfg.pins[0]) == MW_OK);
    cfg.pin_count = 1;
    return cfg;
}

static int fw_armed(mw_fw_backend *fw)
{
    int armed = -1;

    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK);
    return armed;
}

int main(void)
{
    mw_ksctl ctl;
    mw_ks_result r;
    mw_nft_config cfg = config();
    mw_public_ip expected = ip_of("198.51.100.7");
    mw_public_ip other = ip_of("198.51.100.8");
    mw_fw_backend *fw = NULL;
    mw_fw_backend *fw2 = NULL;
    mw_fw_backend *fw3 = NULL;
    mw_fw_backend *fw4 = NULL;
    mw_fw_backend *fw5 = NULL;
    mw_nft_config bad_cfg;

    /* Argument contract. */
    MW_CHECK(mw_ksctl_init(NULL, NULL, NULL, NULL, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_state(NULL) == MW_KS_INIT);
    MW_CHECK(mw_ksctl_applied(NULL) == 0);
    MW_CHECK(mw_ksctl_expected(NULL) == NULL);
    MW_CHECK(mw_fw_open("mock", &fw) == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, NULL, &cfg, &expected, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_init(&ctl, fw, NULL, &expected, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_init(&ctl, fw, &cfg, NULL, 0) == MW_ERR_INVALID);
    {
        mw_public_ip empty = {0};

        MW_CHECK(mw_ksctl_init(&ctl, fw, &cfg, &empty, 0) == MW_ERR_INVALID);
    }
    bad_cfg = cfg;
    bad_cfg.pin_count = MW_NFT_MAX_PINS + 1;
    MW_CHECK(mw_ksctl_init(&ctl, fw, &bad_cfg, &expected, 0) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_observe(NULL, &expected, 0, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_observe(&ctl, NULL, 0, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 0, NULL) == MW_ERR_INVALID);

    /* INIT is fail-closed: the blocking ruleset is installed before any check,
     * and the expected IP is exactly what was set. */
    MW_CHECK(mw_ksctl_init(&ctl, fw, &cfg, &expected, 0) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_INIT);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(fw_armed(fw) == 1);
    MW_CHECK_STR(mw_ksctl_expected(&ctl)->address, "198.51.100.7");
    MW_CHECK(mw_ksctl_expected(&ctl)->family == MW_IP_V4);

    /* First matching observation arms; the ruleset is removed. */
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 10, &r) == MW_OK);
    MW_CHECK(r.changed && r.from == MW_KS_INIT && r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw) == 0);

    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 11, &r) == MW_OK);
    MW_CHECK(!r.changed);
    MW_CHECK(fw_armed(fw) == 0);

    /* A different IP blocks: the ruleset is applied once, not per check. */
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 12, &r) == MW_OK);
    MW_CHECK(r.changed && r.from == MW_KS_ARMED_OK &&
             r.to == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(fw_armed(fw) == 1);
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 13, &r) == MW_OK);
    MW_CHECK(!r.changed);
    MW_CHECK(fw_armed(fw) == 1);

    /* Auto-resume is off by default: the right IP coming back is not enough. */
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 14, &r) == MW_OK);
    MW_CHECK(!r.changed && mw_ksctl_state(&ctl) == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(fw_armed(fw) == 1);

    /* With a window, the expected IP returning clears the rules again. */
    MW_CHECK(mw_fw_open("mock", &fw2) == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, fw2, &cfg, &expected, 5) == MW_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 100, &r) == MW_OK &&
             r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 101, &r) == MW_OK &&
             r.to == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(fw_armed(fw2) == 1);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 106, &r) == MW_OK);
    MW_CHECK(r.changed && r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw2) == 0);

    /* One second past the window stays blocked. */
    MW_CHECK(mw_ksctl_init(&ctl, fw2, &cfg, &expected, 5) == MW_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 200, &r) == MW_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 201, &r) == MW_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 207, &r) == MW_OK);
    MW_CHECK(!r.changed && mw_ksctl_state(&ctl) == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(fw_armed(fw2) == 1);

    /* A ruleset that cannot be rendered fails at init, before the daemon can
     * run and pretend to be protected. */
    MW_CHECK(mw_fw_open("mock", &fw3) == MW_OK);
    bad_cfg = config();
    bad_cfg.pins[0].port = 0;
    MW_CHECK(mw_ksctl_init(&ctl, fw3, &bad_cfg, &expected, 0) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw3) == 0);

    /* Rules left by an earlier run are replaced at init and removed as soon as
     * the expected IP is seen. */
    MW_CHECK(mw_fw_open("mock", &fw4) == MW_OK);
    MW_CHECK(mw_fw_apply(fw4, "table inet probe { }\n") == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, fw4, &cfg, &expected, 0) == MW_OK);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 400, &r) == MW_OK);
    MW_CHECK(r.to == MW_KS_ARMED_OK && mw_ksctl_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw4) == 0);

    MW_CHECK(mw_fw_apply(fw4, "table inet probe { }\n") == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, fw4, &cfg, &expected, 0) == MW_OK);
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 500, &r) == MW_OK);
    MW_CHECK(r.to == MW_KS_BLOCKED_IP_CHANGED && mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(fw_armed(fw4) == 1);

    /* Timed pause, explicit resume, and panic keep the mock firewall in step. */
    MW_CHECK(mw_fw_open("mock", &fw5) == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, fw5, &cfg, &expected, 5) == MW_OK);
    MW_CHECK(mw_ksctl_pause(&ctl, 30, 600, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 601, &r) == MW_OK);
    MW_CHECK(mw_ksctl_pause(&ctl, 30, 602, &r) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_PAUSED_BY_USER);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_expire_pause(&ctl, 631, &r) == MW_OK && !r.changed);
    MW_CHECK(mw_ksctl_expire_pause(&ctl, 632, &r) == MW_OK && r.changed);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_ARMED_OK);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_panic(&ctl, 640, &r) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(fw_armed(fw5) == 1);
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 641, &r) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(mw_ksctl_resume(&ctl, 642, &r) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_ARMED_OK);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 643, &r) == MW_OK);
    MW_CHECK(mw_ksctl_pause(&ctl, 10, 644, &r) == MW_OK);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_expire_pause(&ctl, 654, &r) == MW_OK && r.changed);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(fw_armed(fw5) == 1);
    MW_CHECK(mw_ksctl_panic(&ctl, 655, &r) == MW_OK);
    MW_CHECK(mw_ksctl_state(&ctl) == MW_KS_BLOCKED_NO_CONNECTION);

    /* User cgroup rules (M6.4): installed only while ARMED_OK, and a
     * triggered kill switch replaces them with the full block. */
    mw_fw_close(fw5);
    MW_CHECK(mw_fw_open("mock", &fw5) == MW_OK);
    MW_CHECK(mw_ksctl_init(&ctl, fw5, &cfg, &expected, 0) == MW_OK);
    MW_CHECK(mw_ksctl_set_user_rules(NULL, "x") == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_set_user_rules(&ctl, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_ksctl_rules_applied(NULL) == 0);
    /* INIT: stored, not applied (the blocked ruleset is what runs). */
    MW_CHECK(mw_ksctl_set_user_rules(
                 &ctl,
                 "        socket cgroupv2 level 2 \"a/b\" drop\n") == MW_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    /* Arm with the expected IP: user rules go in. */
    MW_CHECK(mw_ksctl_observe(&ctl, &expected, 700, &r) == MW_OK);
    MW_CHECK(r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 1);
    MW_CHECK(mw_ksctl_applied(&ctl) == 0);
    /* Changing them while armed replaces them atomically. */
    MW_CHECK(mw_ksctl_set_user_rules(&ctl, "") == MW_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_set_user_rules(
                 &ctl,
                 "        socket cgroupv2 level 2 \"a/b\" accept\n") == MW_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 1);
    /* IP change: the full block wins and the user table is gone. */
    MW_CHECK(mw_ksctl_observe(&ctl, &other, 701, &r) == MW_OK);
    MW_CHECK(r.to == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0);
    /* Updating rules while blocked must not punch through. */
    MW_CHECK(mw_ksctl_set_user_rules(&ctl, "") == MW_OK);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(mw_ksctl_resume(&ctl, 702, &r) == MW_OK);
    MW_CHECK(r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0); /* empty now */
    MW_CHECK(mw_ksctl_set_user_rules(
                 &ctl,
                 "        socket cgroupv2 level 2 \"a/b\" drop\n") == MW_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 1);
    /* Pause clears the table; expiry to ARMED_OK reinstalls. */
    MW_CHECK(mw_ksctl_pause(&ctl, 30, 703, &r) == MW_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0);
    MW_CHECK(fw_armed(fw5) == 0);
    MW_CHECK(mw_ksctl_expire_pause(&ctl, 734, &r) == MW_OK && r.changed);
    MW_CHECK(r.to == MW_KS_ARMED_OK);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 1);
    /* Panic: blocked again, user rules gone. */
    MW_CHECK(mw_ksctl_panic(&ctl, 735, &r) == MW_OK);
    MW_CHECK(mw_ksctl_applied(&ctl) == 1);
    MW_CHECK(mw_ksctl_rules_applied(&ctl) == 0);

    mw_fw_close(fw5);
    mw_fw_close(fw4);
    mw_fw_close(fw3);
    mw_fw_close(fw2);
    mw_fw_close(fw);
    return mw_test_failures ? 1 : 0;
}
