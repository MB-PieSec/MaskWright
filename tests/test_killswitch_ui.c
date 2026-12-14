/* Kill switch interface exemptions (M5.6): the list is a set with a hard cap,
 * kept in sync when a Protect switch is toggled. */
#define main ui_main_unused
#include "../src/ui/daemon_client.c"
#undef main

#include <stdio.h>
#include <string.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
} while (0)

int main(void)
{
    kill_switch_settings_state k;
    int i;

    memset(&k, 0, sizeof k);
    set_exempt(&k, "eth0", 1);
    set_exempt(&k, "wg0", 1);
    set_exempt(&k, "eth0", 1); /* duplicate must not add a second entry */
    CHECK(k.exempt_count == 2);
    CHECK(exempted(&k, "eth0") && exempted(&k, "wg0"));
    set_exempt(&k, "eth0", 0);
    CHECK(k.exempt_count == 1 && !exempted(&k, "eth0"));
    CHECK(exempted(&k, "wg0"));

    for (i = 0; i < MW_NFT_MAX_EXEMPT; i++) {
        char name[MW_NFT_IFNAME_MAX];

        (void)snprintf(name, sizeof name, "if%d", i);
        set_exempt(&k, name, 1);
    }
    CHECK(k.exempt_count == MW_NFT_MAX_EXEMPT);
    set_exempt(&k, "overflow", 1); /* over the cap: ignored, never overflows */
    CHECK(k.exempt_count == MW_NFT_MAX_EXEMPT);

    if (failed) {
        printf("kill switch UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("kill switch UI: all checks passed\n");
    return 0;
}
