#ifndef MW_KSCTL_H
#define MW_KSCTL_H

#include <mw/err.h>
#include <mw/fw.h>
#include <mw/ipcheck.h>
#include <mw/killswitch.h>
#include <mw/nft_rules.h>
#include <mw/rules.h>

/* Glue between the kill-switch state machine (M3.3) and a firewall backend
 * (M3.1/M3.2). It turns each observed public IP into one event, keeps the
 * backend in step with the resulting state, and never touches the network
 * itself. The expected IP is explicit: nothing is adopted silently. */
typedef struct mw_ksctl {
    mw_ks ks;
    mw_fw_backend *fw; /* not owned */
    mw_nft_config cfg;
    mw_public_ip expected;
    int applied;       /* 1 while our blocking ruleset is applied */
    int resync_pending; /* a prior restore failed; retry even in empty states */
    /* User cgroup block/direct statements (from mw_rules_compile_nft),
     * rendered into the armed ruleset while ARMED_OK. Empty means no user
     * rules. They never appear in the blocked ruleset, so a triggered kill
     * switch always wins over a "direct" rule. */
    char rules[MW_RULE_TEXT_MAX];
    int rules_applied; /* 1 while the user-rules ruleset is installed */
} mw_ksctl;

/* Installs the blocking ruleset immediately (INIT is fail-closed) and returns
 * an error if it cannot, so a daemon that cannot protect must not keep running.
 * fw stays owned by the caller. auto_resume_secs = 0 disables auto-resume. */
mw_err mw_ksctl_init(mw_ksctl *c, mw_fw_backend *fw, const mw_nft_config *cfg,
                     const mw_public_ip *expected, unsigned auto_resume_secs);

/* Feeds one observation. The first observation also arms the machine when it
 * is still in INIT. Applies or clears the blocking ruleset as needed; on a
 * backend error the state still reflects reality and the next observation
 * retries. out is always filled. */
mw_err mw_ksctl_observe(mw_ksctl *c, const mw_public_ip *ip,
                        unsigned long long now, mw_ks_result *out);

/* User actions always synchronize the firewall before returning. Panic stays
 * blocked until an explicit resume, even when automatic resume is configured. */
mw_err mw_ksctl_pause(mw_ksctl *c, unsigned seconds, unsigned long long now,
                      mw_ks_result *out);
mw_err mw_ksctl_resume(mw_ksctl *c, unsigned long long now,
                       mw_ks_result *out);
mw_err mw_ksctl_panic(mw_ksctl *c, unsigned long long now,
                      mw_ks_result *out);
/* Completes a pause only when its monotonic deadline has passed. */
mw_err mw_ksctl_expire_pause(mw_ksctl *c, unsigned long long now,
                              mw_ks_result *out);

/* Replaces the user-rule statements and re-syncs the firewall: applied at
 * once while ARMED_OK, cleared otherwise, and remembered so the next
 * transition to ARMED_OK installs them. */
mw_err mw_ksctl_set_user_rules(mw_ksctl *c, const char *compiled);

/* Replaces the active firewall configuration (pins, LAN/IPv6, DNS takeover)
 * and resynchronizes the installed ruleset immediately, so runtime DNS
 * takeover changes cannot leave stale 53/853 rules in the active table. On a
 * backend failure the previous configuration is restored from the old logical
 * snapshot (a pending resync is normalized to the blocked or user-rules
 * ruleset instead of "no table"), then resync_pending is cleared on a
 * successful restore or new sync; if the restore also fails, the applied
 * flags are cleared and resync_pending is set so a later sync retries. */
mw_err mw_ksctl_set_config(mw_ksctl *c, const mw_nft_config *cfg);

/* 1 while the user-rules ruleset is installed (ARMED_OK with statements). */
int mw_ksctl_rules_applied(const mw_ksctl *c);

mw_ks_state mw_ksctl_state(const mw_ksctl *c);

/* 1 while the blocking ruleset is applied (the daemon must not silently
 * remove it on shutdown). */
int mw_ksctl_applied(const mw_ksctl *c);

/* Never NULL. */
const mw_public_ip *mw_ksctl_expected(const mw_ksctl *c);

#endif /* MW_KSCTL_H */
