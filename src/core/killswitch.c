#include <mw/killswitch.h>
#include <limits.h>
#include <stddef.h>

static void to_armed(mw_ks *ks)
{
    ks->state = MW_KS_ARMED_OK;
    ks->blocked_since = 0;
    ks->paused_until = 0;
    ks->dirty_while_paused = 0;
    ks->panic_latched = 0;
    ks->dirty_state = MW_KS_INIT;
}

static void to_blocked(mw_ks *ks, mw_ks_state state, unsigned long long now)
{
    ks->state = state;
    ks->blocked_since = now;
    ks->paused_until = 0;
    ks->dirty_while_paused = 0;
    ks->dirty_state = MW_KS_INIT;
}

static int auto_resume_ok(const mw_ks *ks, unsigned long long now)
{
    if (ks->panic_latched)
        return 0;
    if (ks->auto_resume_secs == 0)
        return 0;
    if (now < ks->blocked_since)
        return 0;
    return now - ks->blocked_since <= ks->auto_resume_secs;
}

mw_err mw_ks_init(mw_ks *ks, unsigned auto_resume_secs)
{
    if (!ks)
        return MW_ERR_INVALID;
    ks->state = MW_KS_INIT;
    ks->auto_resume_secs = auto_resume_secs;
    ks->blocked_since = 0;
    ks->paused_until = 0;
    ks->paused_from = MW_KS_INIT;
    ks->dirty_while_paused = 0;
    ks->panic_latched = 0;
    ks->dirty_state = MW_KS_INIT;
    return MW_OK;
}

/* Leaving a pause: a change that happened meanwhile wins over the old state,
 * so resuming never silently accepts a different IP. */
static void end_pause(mw_ks *ks, unsigned long long now)
{
    if (ks->dirty_while_paused)
        to_blocked(ks, ks->dirty_state, now);
    else {
        ks->state = ks->paused_from;
        ks->paused_until = 0;
        ks->dirty_while_paused = 0;
        ks->dirty_state = MW_KS_INIT;
    }
}

mw_err mw_ks_step(mw_ks *ks, mw_ks_event ev, unsigned long long now,
                  mw_ks_result *out)
{
    if (!ks || !out)
        return MW_ERR_INVALID;

    out->from = ks->state;
    out->changed = 0;

    if (ev == MW_KS_EV_PANIC) {
        to_blocked(ks, MW_KS_BLOCKED_NO_CONNECTION, now);
        ks->panic_latched = 1;
    } else {
        switch (ks->state) {
        case MW_KS_INIT:
            if (ev == MW_KS_EV_ARMED)
                to_armed(ks);
            break;

        case MW_KS_ARMED_OK:
            if (ev == MW_KS_EV_IP_CHANGED)
                to_blocked(ks, MW_KS_BLOCKED_IP_CHANGED, now);
            else if (ev == MW_KS_EV_CONNECTION_LOST)
                to_blocked(ks, MW_KS_BLOCKED_NO_CONNECTION, now);
            break;

        case MW_KS_BLOCKED_IP_CHANGED:
            if (ev == MW_KS_EV_CONNECTION_LOST) {
                to_blocked(ks, MW_KS_BLOCKED_NO_CONNECTION, now);
            } else if (ev == MW_KS_EV_USER_RESUME) {
                to_armed(ks);
            } else if (ev == MW_KS_EV_CONNECTION_OK &&
                       auto_resume_ok(ks, now)) {
                to_armed(ks);
            }
            break;

        case MW_KS_BLOCKED_NO_CONNECTION:
            if (ev == MW_KS_EV_IP_CHANGED) {
                to_blocked(ks, MW_KS_BLOCKED_IP_CHANGED, now);
            } else if (ev == MW_KS_EV_USER_RESUME) {
                to_armed(ks);
            } else if (ev == MW_KS_EV_CONNECTION_OK &&
                       auto_resume_ok(ks, now)) {
                to_armed(ks);
            }
            break;

        case MW_KS_PAUSED_BY_USER:
            if (ev == MW_KS_EV_IP_CHANGED) {
                ks->dirty_while_paused = 1;
                ks->dirty_state = MW_KS_BLOCKED_IP_CHANGED;
            } else if (ev == MW_KS_EV_CONNECTION_LOST) {
                ks->dirty_while_paused = 1;
                ks->dirty_state = MW_KS_BLOCKED_NO_CONNECTION;
            } else if (ev == MW_KS_EV_CONNECTION_OK) {
                ks->dirty_while_paused = 0;
            } else if (ev == MW_KS_EV_USER_RESUME) {
                end_pause(ks, now);
            } else if (ev == MW_KS_EV_PAUSE_EXPIRED &&
                       now >= ks->paused_until) {
                end_pause(ks, now);
            }
            break;
        }
    }

    out->to = ks->state;
    out->changed = out->from != out->to;
    return MW_OK;
}

mw_err mw_ks_pause(mw_ks *ks, unsigned seconds, unsigned long long now,
                   mw_ks_result *out)
{
    if (!ks || !out)
        return MW_ERR_INVALID;

    out->from = ks->state;
    out->to = ks->state;
    out->changed = 0;

    if (seconds == 0 || seconds > MW_KS_PAUSE_MAX)
        return MW_ERR_RANGE;
    if (now > ULLONG_MAX - seconds)
        return MW_ERR_RANGE;
    if (ks->state == MW_KS_INIT)
        return MW_ERR_INVALID;

    if (ks->state != MW_KS_PAUSED_BY_USER) {
        ks->paused_from = ks->state;
        ks->dirty_while_paused = 0;
        ks->dirty_state = MW_KS_INIT;
        ks->state = MW_KS_PAUSED_BY_USER;
        ks->paused_until = now + seconds;
    } else if (now + seconds > ks->paused_until) {
        /* Pausing again extends; a shorter re-pause never shortens it. */
        ks->paused_until = now + seconds;
    }

    out->to = ks->state;
    out->changed = out->from != out->to;
    return MW_OK;
}

const char *mw_ks_state_name(mw_ks_state state)
{
    switch (state) {
    case MW_KS_INIT:
        return "init";
    case MW_KS_ARMED_OK:
        return "armed-ok";
    case MW_KS_BLOCKED_IP_CHANGED:
        return "blocked-ip-changed";
    case MW_KS_BLOCKED_NO_CONNECTION:
        return "blocked-no-connection";
    case MW_KS_PAUSED_BY_USER:
        return "paused-by-user";
    }
    return "unknown";
}

unsigned long long mw_ks_pause_until(const mw_ks *ks)
{
    if (!ks || ks->state != MW_KS_PAUSED_BY_USER)
        return 0;
    return ks->paused_until;
}

int mw_ks_panic_latched(const mw_ks *ks)
{
    return ks ? ks->panic_latched : 0;
}
