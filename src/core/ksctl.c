#include <mw/ksctl.h>
#include <string.h>

static int same_ip(const mw_public_ip *a, const mw_public_ip *b)
{
    return a->family == b->family && strcmp(a->address, b->address) == 0;
}

/* INIT is included: until the first check verifies the expected IP, the
 * blocking ruleset stays installed. Paused allows traffic; only blocked
 * states filter once monitoring has started. */
static int state_blocks(mw_ks_state state)
{
    return state == MW_KS_INIT || state == MW_KS_BLOCKED_IP_CHANGED ||
           state == MW_KS_BLOCKED_NO_CONNECTION;
}

static mw_err sync_fw(mw_ksctl *c)
{
    char text[MW_RULE_TEXT_MAX];
    mw_err rc;

    /* A triggered kill switch always replaces any user-rules ruleset in one
     * atomic apply, so a "direct" rule can never be read while blocked. */
    if (state_blocks(c->ks.state)) {
        if (c->applied)
            return MW_OK;
        rc = mw_nft_ruleset(&c->cfg, text, sizeof text);
        if (rc != MW_OK)
            return rc;
        rc = mw_fw_apply(c->fw, text);
        if (rc != MW_OK)
            return rc;
        c->applied = 1;
        c->rules_applied = 0;
        return MW_OK;
    }
    /* Healthy and armed: the user's cgroup rules are the only table. */
    if (c->ks.state == MW_KS_ARMED_OK && c->rules[0] != '\0') {
        if (c->rules_applied)
            return MW_OK;
        rc = mw_nft_ruleset_rules(c->rules, text, sizeof text);
        if (rc != MW_OK)
            return rc;
        rc = mw_fw_apply(c->fw, text);
        if (rc != MW_OK)
            return rc;
        c->rules_applied = 1;
        c->applied = 0;
        return MW_OK;
    }
    /* Paused (explicitly allowed) or armed with nothing to enforce. */
    if (!c->applied && !c->rules_applied)
        return MW_OK;
    rc = mw_fw_clear(c->fw);
    if (rc != MW_OK)
        return rc;
    c->applied = 0;
    c->rules_applied = 0;
    return MW_OK;
}

mw_err mw_ksctl_init(mw_ksctl *c, mw_fw_backend *fw, const mw_nft_config *cfg,
                     const mw_public_ip *expected, unsigned auto_resume_secs)
{
    mw_err rc;

    if (!c || !fw || !cfg || !expected)
        return MW_ERR_INVALID;
    if (cfg->pin_count > MW_NFT_MAX_PINS)
        return MW_ERR_INVALID;
    if (expected->address[0] == '\0' ||
        (expected->family != MW_IP_V4 && expected->family != MW_IP_V6))
        return MW_ERR_INVALID;

    memset(c, 0, sizeof *c);
    c->fw = fw;
    c->cfg = *cfg;
    c->expected = *expected;

    rc = mw_ks_init(&c->ks, auto_resume_secs);
    if (rc != MW_OK)
        return rc;
    return sync_fw(c);
}

mw_err mw_ksctl_observe(mw_ksctl *c, const mw_public_ip *ip,
                        unsigned long long now, mw_ks_result *out)
{
    mw_ks_state before;
    mw_ks_result step;
    mw_err rc;

    if (!c || !ip || !out)
        return MW_ERR_INVALID;

    before = c->ks.state;
    out->from = before;
    out->to = before;
    out->changed = 0;

    /* INIT only leaves on ARMED; monitoring starting is that signal. */
    if (c->ks.state == MW_KS_INIT) {
        rc = mw_ks_step(&c->ks, MW_KS_EV_ARMED, now, &step);
        if (rc != MW_OK)
            return rc;
    }
    rc = mw_ks_step(&c->ks,
                    same_ip(&c->expected, ip) ? MW_KS_EV_CONNECTION_OK
                                              : MW_KS_EV_IP_CHANGED,
                    now, &step);
    if (rc != MW_OK)
        return rc;

    out->to = c->ks.state;
    out->changed = out->from != out->to;
    return sync_fw(c);
}

mw_err mw_ksctl_pause(mw_ksctl *c, unsigned seconds, unsigned long long now,
                      mw_ks_result *out)
{
    mw_ks before;
    mw_err rc;

    if (!c || !out)
        return MW_ERR_INVALID;
    before = c->ks;
    rc = mw_ks_pause(&c->ks, seconds, now, out);
    if (rc != MW_OK)
        return rc;
    rc = sync_fw(c);
    if (rc != MW_OK)
        c->ks = before;
    return rc;
}

mw_err mw_ksctl_resume(mw_ksctl *c, unsigned long long now,
                       mw_ks_result *out)
{
    mw_ks before;
    mw_err rc;

    if (!c || !out)
        return MW_ERR_INVALID;
    if (c->ks.state == MW_KS_INIT)
        return MW_ERR_INVALID;
    before = c->ks;
    rc = mw_ks_step(&c->ks, MW_KS_EV_USER_RESUME, now, out);
    if (rc != MW_OK)
        return rc;
    rc = sync_fw(c);
    if (rc != MW_OK)
        c->ks = before;
    return rc;
}

mw_err mw_ksctl_panic(mw_ksctl *c, unsigned long long now,
                      mw_ks_result *out)
{
    mw_ks before;
    mw_err rc;

    if (!c || !out)
        return MW_ERR_INVALID;
    before = c->ks;
    rc = mw_ks_step(&c->ks, MW_KS_EV_PANIC, now, out);
    if (rc != MW_OK)
        return rc;
    rc = sync_fw(c);
    if (rc != MW_OK)
        c->ks = before;
    return rc;
}

mw_err mw_ksctl_expire_pause(mw_ksctl *c, unsigned long long now,
                              mw_ks_result *out)
{
    mw_ks before;
    mw_err rc;

    if (!c || !out)
        return MW_ERR_INVALID;
    out->from = c->ks.state;
    out->to = c->ks.state;
    out->changed = 0;
    if (c->ks.state != MW_KS_PAUSED_BY_USER ||
        now < mw_ks_pause_until(&c->ks))
        return MW_OK;
    before = c->ks;
    rc = mw_ks_step(&c->ks, MW_KS_EV_PAUSE_EXPIRED, now, out);
    if (rc != MW_OK)
        return rc;
    rc = sync_fw(c);
    if (rc != MW_OK)
        c->ks = before;
    return rc;
}

mw_err mw_ksctl_set_user_rules(mw_ksctl *c, const char *compiled)
{
    size_t len;

    if (!c || !compiled)
        return MW_ERR_INVALID;
    len = strlen(compiled);
    if (len >= sizeof c->rules)
        return MW_ERR_RANGE; /* keep the previous statements */
    memcpy(c->rules, compiled, len + 1);
    /* Force the next sync_fw to reinstall the user rules. An empty set must
     * NOT clear rules_applied first, or sync_fw would think no table of ours
     * is installed and leave the stale one in place. While blocked the
     * blocked ruleset stays (applied is untouched, so nothing is re-applied
     * and no "direct" rule can leak through); while paused the table stays
     * clear and the statements wait for ARMED_OK. */
    if (len > 0)
        c->rules_applied = 0;
    if (c->ks.state == MW_KS_ARMED_OK)
        return sync_fw(c);
    return MW_OK;
}

int mw_ksctl_rules_applied(const mw_ksctl *c)
{
    return c ? c->rules_applied : 0;
}

mw_ks_state mw_ksctl_state(const mw_ksctl *c)
{
    return c ? c->ks.state : MW_KS_INIT;
}

int mw_ksctl_applied(const mw_ksctl *c)
{
    return c ? c->applied : 0;
}

const mw_public_ip *mw_ksctl_expected(const mw_ksctl *c)
{
    return c ? &c->expected : NULL;
}
