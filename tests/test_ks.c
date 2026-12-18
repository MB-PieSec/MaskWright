#include "mw_test.h"
#include <mw/killswitch.h>
#include <limits.h>

static mw_ks_result step(mw_ks *ks, mw_ks_event ev, unsigned long long now)
{
    mw_ks_result r;

    MW_CHECK(mw_ks_step(ks, ev, now, &r) == MW_OK);
    return r;
}

static void armed(mw_ks *ks, unsigned auto_resume)
{
    MW_CHECK(mw_ks_init(ks, auto_resume) == MW_OK);
    step(ks, MW_KS_EV_ARMED, 100);
    MW_CHECK(ks->state == MW_KS_ARMED_OK);
}

int main(void)
{
    mw_ks ks;
    mw_ks_result r;

    /* Argument and name contract. */
    MW_CHECK(mw_ks_init(NULL, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_ks_init(&ks, 0) == MW_OK);
    MW_CHECK(mw_ks_step(NULL, MW_KS_EV_ARMED, 0, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_ks_step(&ks, MW_KS_EV_ARMED, 0, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_ks_pause(NULL, 10, 0, &r) == MW_ERR_INVALID);
    MW_CHECK(mw_ks_pause(&ks, 10, 0, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_ks_pause_until(NULL) == 0);
    MW_CHECK(mw_ks_panic_latched(NULL) == 0);
    MW_CHECK_STR(mw_ks_state_name(MW_KS_INIT), "init");
    MW_CHECK_STR(mw_ks_state_name(MW_KS_ARMED_OK), "armed-ok");
    MW_CHECK_STR(mw_ks_state_name(MW_KS_BLOCKED_IP_CHANGED),
                 "blocked-ip-changed");
    MW_CHECK_STR(mw_ks_state_name(MW_KS_BLOCKED_NO_CONNECTION),
                 "blocked-no-connection");
    MW_CHECK_STR(mw_ks_state_name(MW_KS_PAUSED_BY_USER), "paused-by-user");
    MW_CHECK_STR(mw_ks_state_name((mw_ks_state)99), "unknown");

    /* INIT: only ARMED moves it; every other event is ignored. */
    MW_CHECK(mw_ks_init(&ks, 0) == MW_OK);
    MW_CHECK(mw_ks_pause(&ks, 10, 50, &r) == MW_ERR_INVALID);
    MW_CHECK(ks.state == MW_KS_INIT);
    r = step(&ks, MW_KS_EV_CONNECTION_LOST, 60);
    MW_CHECK(!r.changed && r.from == MW_KS_INIT && r.to == MW_KS_INIT);
    r = step(&ks, MW_KS_EV_USER_RESUME, 61);
    MW_CHECK(!r.changed && ks.state == MW_KS_INIT);
    r = step(&ks, MW_KS_EV_ARMED, 62);
    MW_CHECK(r.changed && r.from == MW_KS_INIT && r.to == MW_KS_ARMED_OK);
    r = step(&ks, MW_KS_EV_ARMED, 63); /* idempotent */
    MW_CHECK(!r.changed && ks.state == MW_KS_ARMED_OK);

    /* ARMED_OK: an IP change or a lost connection blocks. */
    armed(&ks, 0);
    r = step(&ks, MW_KS_EV_IP_CHANGED, 200);
    MW_CHECK(r.changed && r.from == MW_KS_ARMED_OK);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(ks.blocked_since == 200);

    armed(&ks, 0);
    r = step(&ks, MW_KS_EV_CONNECTION_LOST, 210);
    MW_CHECK(r.changed && ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(ks.blocked_since == 210);

    /* ARMED_OK ignores events that do not change anything. */
    armed(&ks, 0);
    MW_CHECK(!step(&ks, MW_KS_EV_CONNECTION_OK, 220).changed);
    MW_CHECK(!step(&ks, MW_KS_EV_USER_RESUME, 221).changed);
    MW_CHECK(!step(&ks, MW_KS_EV_PAUSE_EXPIRED, 222).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    /* Blocked: user confirmation always resumes. */
    armed(&ks, 0);
    step(&ks, MW_KS_EV_IP_CHANGED, 300);
    r = step(&ks, MW_KS_EV_USER_RESUME, 301);
    MW_CHECK(r.changed && ks.state == MW_KS_ARMED_OK);
    MW_CHECK(ks.blocked_since == 0);
    MW_CHECK(ks.paused_until == 0);

    armed(&ks, 0);
    step(&ks, MW_KS_EV_CONNECTION_LOST, 310);
    MW_CHECK(step(&ks, MW_KS_EV_USER_RESUME, 311).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    /* Auto-resume off by default. */
    armed(&ks, 0);
    step(&ks, MW_KS_EV_IP_CHANGED, 400);
    MW_CHECK(!step(&ks, MW_KS_EV_CONNECTION_OK, 401).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);

    /* Auto-resume window: inclusive at N, expired at N+1. */
    armed(&ks, 5);
    step(&ks, MW_KS_EV_IP_CHANGED, 500);
    MW_CHECK(step(&ks, MW_KS_EV_CONNECTION_OK, 505).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    armed(&ks, 5);
    step(&ks, MW_KS_EV_IP_CHANGED, 600);
    MW_CHECK(!step(&ks, MW_KS_EV_CONNECTION_OK, 606).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);

    /* A timestamp before the block cannot resume. */
    armed(&ks, 5);
    step(&ks, MW_KS_EV_IP_CHANGED, 700);
    MW_CHECK(!step(&ks, MW_KS_EV_CONNECTION_OK, 699).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);

    /* Auto-resume also applies when the connection was lost. */
    armed(&ks, 5);
    step(&ks, MW_KS_EV_CONNECTION_LOST, 800);
    MW_CHECK(step(&ks, MW_KS_EV_CONNECTION_OK, 804).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    /* Blocked states switch to the more accurate one, restarting the window. */
    armed(&ks, 5);
    step(&ks, MW_KS_EV_IP_CHANGED, 900);
    r = step(&ks, MW_KS_EV_CONNECTION_LOST, 901);
    MW_CHECK(r.changed && ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(ks.blocked_since == 901);
    r = step(&ks, MW_KS_EV_IP_CHANGED, 902);
    MW_CHECK(r.changed && ks.state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(ks.blocked_since == 902);
    r = step(&ks, MW_KS_EV_CONNECTION_LOST, 903);
    MW_CHECK(r.changed && ks.state == MW_KS_BLOCKED_NO_CONNECTION);

    /* Pause from ARMED_OK: expiry restores ARMED_OK. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 30, 1000, &r) == MW_OK);
    MW_CHECK(r.changed && r.from == MW_KS_ARMED_OK &&
             r.to == MW_KS_PAUSED_BY_USER);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);
    MW_CHECK(mw_ks_pause_until(&ks) == 1030);
    MW_CHECK(!step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1029).changed);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);
    r = step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1030);
    MW_CHECK(r.changed && ks.state == MW_KS_ARMED_OK);
    MW_CHECK(mw_ks_pause_until(&ks) == 0);

    /* Pause from a blocked state returns to the same block on expiry. */
    armed(&ks, 0);
    step(&ks, MW_KS_EV_IP_CHANGED, 1100);
    MW_CHECK(mw_ks_pause(&ks, 10, 1200, &r) == MW_OK);
    MW_CHECK(mw_ks_pause_until(&ks) == 1210);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1210);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(ks.blocked_since == 1100);

    /* Something changes during a pause: fail closed on expiry. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1300, &r) == MW_OK);
    MW_CHECK(!step(&ks, MW_KS_EV_IP_CHANGED, 1301).changed);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);
    MW_CHECK(step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1310).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(ks.blocked_since == 1310);

    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1400, &r) == MW_OK);
    step(&ks, MW_KS_EV_CONNECTION_LOST, 1401);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1410);
    MW_CHECK(ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(ks.blocked_since == 1410);

    /* If the expected IP comes back during the pause, it is clean again. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1500, &r) == MW_OK);
    step(&ks, MW_KS_EV_IP_CHANGED, 1501);
    step(&ks, MW_KS_EV_CONNECTION_OK, 1502);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1510);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    /* Explicit resume from a pause: same fail-closed rule. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1600, &r) == MW_OK);
    MW_CHECK(step(&ks, MW_KS_EV_USER_RESUME, 1601).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1700, &r) == MW_OK);
    step(&ks, MW_KS_EV_IP_CHANGED, 1701);
    MW_CHECK(step(&ks, MW_KS_EV_USER_RESUME, 1702).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ks_pause_until(&ks) == 0);

    /* Pausing again extends the timer and keeps the original state. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 10, 1800, &r) == MW_OK);
    MW_CHECK(mw_ks_pause(&ks, 20, 1805, &r) == MW_OK);
    MW_CHECK(!r.changed && r.from == MW_KS_PAUSED_BY_USER &&
             r.to == MW_KS_PAUSED_BY_USER);
    MW_CHECK(ks.paused_from == MW_KS_ARMED_OK);
    MW_CHECK(mw_ks_pause_until(&ks) == 1825);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1810);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 1825);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);

    /* A shorter/equal re-pause never moves the deadline earlier and keeps
     * paused_from plus dirty-while-paused state (BUG-047). */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 20, 3000, &r) == MW_OK);
    MW_CHECK(mw_ks_pause_until(&ks) == 3020);
    step(&ks, MW_KS_EV_IP_CHANGED, 3001);
    MW_CHECK(mw_ks_pause(&ks, 5, 3002, &r) == MW_OK);
    MW_CHECK(!r.changed && r.from == MW_KS_PAUSED_BY_USER &&
             r.to == MW_KS_PAUSED_BY_USER);
    MW_CHECK(mw_ks_pause_until(&ks) == 3020);
    MW_CHECK(ks.paused_from == MW_KS_ARMED_OK);
    MW_CHECK(ks.dirty_while_paused == 1);
    MW_CHECK(ks.dirty_state == MW_KS_BLOCKED_IP_CHANGED);
    MW_CHECK(mw_ks_pause(&ks, 10, 3010, &r) == MW_OK); /* equal deadline */
    MW_CHECK(!r.changed && r.from == MW_KS_PAUSED_BY_USER &&
             r.to == MW_KS_PAUSED_BY_USER);
    MW_CHECK(mw_ks_pause_until(&ks) == 3020);
    MW_CHECK(mw_ks_pause(&ks, 25, 3011, &r) == MW_OK); /* extends */
    MW_CHECK(!r.changed && r.from == MW_KS_PAUSED_BY_USER &&
             r.to == MW_KS_PAUSED_BY_USER);
    MW_CHECK(mw_ks_pause_until(&ks) == 3036);
    MW_CHECK(ks.dirty_while_paused == 1);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 3020);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);
    step(&ks, MW_KS_EV_PAUSE_EXPIRED, 3036);
    MW_CHECK(ks.state == MW_KS_BLOCKED_IP_CHANGED);

    /* Pause bounds and overflow. */
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 0, 1900, &r) == MW_ERR_RANGE);
    MW_CHECK(mw_ks_pause(&ks, MW_KS_PAUSE_MAX + 1, 1900, &r) ==
             MW_ERR_RANGE);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);
    MW_CHECK(mw_ks_pause(&ks, 10, ULLONG_MAX - 5, &r) == MW_ERR_RANGE);
    MW_CHECK(ks.state == MW_KS_ARMED_OK);
    MW_CHECK(mw_ks_pause(&ks, 10, ULLONG_MAX - 20, &r) == MW_OK);
    MW_CHECK(mw_ks_pause_until(&ks) == ULLONG_MAX - 10);
    MW_CHECK(mw_ks_pause(&ks, 10, ULLONG_MAX - 5, &r) == MW_ERR_RANGE);
    MW_CHECK(mw_ks_pause_until(&ks) == ULLONG_MAX - 10);
    MW_CHECK(ks.state == MW_KS_PAUSED_BY_USER);

    /* Panic blocks from every state and defeats auto-resume until confirmation. */
    MW_CHECK(mw_ks_init(&ks, 5) == MW_OK);
    r = step(&ks, MW_KS_EV_PANIC, 2000);
    MW_CHECK(r.changed && ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(ks.panic_latched && mw_ks_panic_latched(&ks));
    step(&ks, MW_KS_EV_ARMED, 2001);
    MW_CHECK(!step(&ks, MW_KS_EV_CONNECTION_OK, 2002).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(step(&ks, MW_KS_EV_USER_RESUME, 2003).changed);
    MW_CHECK(ks.state == MW_KS_ARMED_OK && !ks.panic_latched);

    armed(&ks, 0);
    MW_CHECK(step(&ks, MW_KS_EV_PANIC, 2010).to ==
             MW_KS_BLOCKED_NO_CONNECTION);
    armed(&ks, 0);
    step(&ks, MW_KS_EV_IP_CHANGED, 2020);
    MW_CHECK(step(&ks, MW_KS_EV_PANIC, 2021).to ==
             MW_KS_BLOCKED_NO_CONNECTION);
    armed(&ks, 0);
    step(&ks, MW_KS_EV_CONNECTION_LOST, 2030);
    MW_CHECK(!step(&ks, MW_KS_EV_PANIC, 2031).changed);
    armed(&ks, 0);
    MW_CHECK(mw_ks_pause(&ks, 30, 2040, &r) == MW_OK);
    MW_CHECK(step(&ks, MW_KS_EV_PANIC, 2041).changed);
    MW_CHECK(ks.state == MW_KS_BLOCKED_NO_CONNECTION);
    MW_CHECK(mw_ks_pause_until(&ks) == 0 && ks.panic_latched);

    return mw_test_failures ? 1 : 0;
}
