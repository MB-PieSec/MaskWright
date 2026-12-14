/* The dashboard hero picks its state from the status reply alone (DESIGN.md
 * §5.1). Wrong mapping means the UI claims a protection level it does not
 * have, so every killswitch string is pinned here. */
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

    if (failed) {
        printf("dashboard UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("dashboard UI: all checks passed\n");
    return 0;
}
