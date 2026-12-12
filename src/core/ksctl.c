#include <mw/ksctl.h>
#include <string.h>

static int same_ip(const mw_public_ip *a, const mw_public_ip *b)
{
    return a->family == b->family && strcmp(a->address, b->address) == 0;
}

/* Paused and INIT allow traffic; only the two blocked states filter. */
static int state_blocks(mw_ks_state state)
{
    return state == MW_KS_BLOCKED_IP_CHANGED ||
           state == MW_KS_BLOCKED_NO_CONNECTION;
}

static mw_err sync_fw(mw_ksctl *c)
{
    char rules[4096];
    mw_err rc;

    if (state_blocks(c->ks.state)) {
        if (c->applied && c->rules_current)
            return MW_OK;
        rc = mw_nft_ruleset(&c->cfg, rules, sizeof rules);
        if (rc != MW_OK)
            return rc;
        rc = mw_fw_apply(c->fw, rules);
        if (rc != MW_OK)
            return rc;
        c->applied = 1;
        c->rules_current = 1;
        return MW_OK;
    }
    if (!c->applied) {
        c->rules_current = 1;
        return MW_OK;
    }
    rc = mw_fw_clear(c->fw);
    if (rc != MW_OK)
        return rc;
    c->applied = 0;
    c->rules_current = 1;
    return MW_OK;
}

mw_err mw_ksctl_init(mw_ksctl *c, mw_fw_backend *fw, const mw_nft_config *cfg,
                     const mw_public_ip *expected, unsigned auto_resume_secs)
{
    int armed = 0;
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

    /* Rules left by an earlier run are kept (fail closed) but re-applied once
     * before we trust them, since the pins may have changed. */
    rc = mw_fw_is_armed(fw, &armed);
    if (rc != MW_OK)
        return rc;
    c->applied = armed;
    c->rules_current = !armed;

    return mw_ks_init(&c->ks, auto_resume_secs);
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
