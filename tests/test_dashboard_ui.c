/* The dashboard hero picks its state from the status reply alone (DESIGN.md
 * §5.1), and its animation is gated by state (§5.3): only Protected gets the
 * travelling beam and the drifting headline, only Blocked pulses its icon,
 * the still states animate nothing. A wrong mapping means the UI claims a
 * protection level it does not have, so every killswitch string and every
 * gate is pinned here. */
#define main ui_main_unused
#include "../src/ui/strings.c"
#include "../src/ui/daemon_client.c"
#include "../src/ui/page_dashboard.c"
#undef main

#include "../src/ui/ui.h"
#include <stdio.h>
#include <string.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failed++; \
    } \
} while (0)

static void check_gates(enum hero_state state, int beam, int drift, int pulse)
{
    hero_look look;

    hero_look_of(state, &look);
    if (look.beam != beam || look.drift != drift || look.pulse != pulse) {
        printf("FAIL gates state=%d got beam=%d drift=%d pulse=%d "
               "want beam=%d drift=%d pulse=%d\n",
               (int)state, look.beam, look.drift, look.pulse, beam, drift,
               pulse);
        failed++;
    }
}

int main(void)
{
    /* No daemon connection: unreachable wins over every other field. */
    CHECK(hero_state_of(0, "armed-ok") == HERO_UNREACHABLE);
    CHECK(hero_state_of(0, NULL) == HERO_UNREACHABLE);

    CHECK(hero_state_of(1, NULL) == HERO_INACTIVE);
    CHECK(hero_state_of(1, "") == HERO_INACTIVE);
    CHECK(hero_state_of(1, "init") == HERO_INACTIVE);
    CHECK(hero_state_of(1, "armed-ok") == HERO_PROTECTED);
    CHECK(hero_state_of(1, "paused-by-user") == HERO_PAUSED);
    CHECK(hero_state_of(1, "blocked-ip-changed") == HERO_BLOCKED_IP);
    CHECK(hero_state_of(1, "blocked-no-connection") == HERO_BLOCKED_NET);
    /* An unknown state must never look protected. */
    CHECK(hero_state_of(1, "armed-somehow") == HERO_INACTIVE);

    /* Animation gates (DESIGN 5.3): beam+drift only in Protected, pulse only
     * in Blocked, nothing in Paused/Inactive/Unreachable. */
    check_gates(HERO_PROTECTED, 1, 1, 0);
    check_gates(HERO_PAUSED, 0, 0, 0);
    check_gates(HERO_BLOCKED_IP, 0, 0, 1);
    check_gates(HERO_BLOCKED_NET, 0, 0, 1);
    check_gates(HERO_INACTIVE, 0, 0, 0);
    check_gates(HERO_UNREACHABLE, 0, 0, 0);

    /* Color roles: Protected is the only ACTIVE fill, the two still states
     * are INACTIVE, unreachable keeps an INACTIVE fill, BLOCKED edge. */

    {
        hero_look look;

        hero_look_of(HERO_PROTECTED, &look);
        CHECK(look.fill == MW_UI_ACTIVE && look.edge == MW_UI_ACTIVE);
        hero_look_of(HERO_PAUSED, &look);
        CHECK(look.fill == MW_UI_PAUSED && look.edge == MW_UI_PAUSED);
        hero_look_of(HERO_BLOCKED_IP, &look);
        CHECK(look.fill == MW_UI_BLOCKED && look.edge == MW_UI_BLOCKED);
        hero_look_of(HERO_INACTIVE, &look);
        CHECK(look.fill == MW_UI_INACTIVE && look.edge == MW_UI_INACTIVE);
        CHECK(look.gradient == 0);
        hero_look_of(HERO_UNREACHABLE, &look);
        CHECK(look.fill == MW_UI_INACTIVE && look.edge == MW_UI_BLOCKED);
        CHECK(look.gradient == 0);
    }

    if (failed) {
        printf("dashboard UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("dashboard UI: all checks passed\n");
    return 0;
}
