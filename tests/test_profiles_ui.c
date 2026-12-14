/* Drives the Profiles screen's real drawing code with synthetic mouse input:
 * Add must add a card every time, and Delete must remove the card that was
 * clicked, not the last one (both were broken once, see reports.md M6.1b). */
#define main ui_main_unused
#include "../src/ui/strings.c"
#include "../src/ui/daemon_client.c"
#include "../src/ui/page_profiles.c"
#undef main

#include <cui/cui_render.h>
#include <stdio.h>
#include <string.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
} while (0)

static void frames(cui_ctx *ui, profiles_state *p, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        cui_begin_frame(ui, 1.0f / 60.0f);
        draw_profiles(ui, "/tmp/no-such-socket", p);
        cui_end_frame(ui);
    }
}

static void click(cui_ctx *ui, profiles_state *p, const char *id, float dy)
{
    cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));

    cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2 + dy);
    frames(ui, p, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frames(ui, p, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frames(ui, p, 3);
}

int main(void)
{
    cui_sw_renderer *sw = cui_sw_create();
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    profiles_state p;
    char del[64];

    memset(&p, 0, sizeof p);
    p.ok = 1; /* pretend the daemon answered with an empty set */
    cui_set_viewport(ui, 480, 560, 1);
    cui_set_reduced_motion(ui, true);
    frames(ui, &p, 3);

    click(ui, &p, text.profiles_add, 0);
    CHECK(p.set.count == 1);
    click(ui, &p, text.profiles_add, 0);
    CHECK(p.set.count == 2);
    CHECK(p.set.count == 2 && strcmp(p.set.items[1].name, "profile2") == 0);

    /* The first card's Delete starts below the scroll view, so scroll to it. */
    (void)snprintf(del, sizeof del, "%s###p0", text.profiles_remove);
    cui_scroll_to(ui, "profiles", 300);
    frames(ui, &p, 3);
    click(ui, &p, del, 0);
    CHECK(p.set.count == 1);
    CHECK(p.set.count == 1 && strcmp(p.set.items[0].name, "profile2") == 0);

    cui_destroy(ui);
    cui_sw_destroy(sw);
    if (failed) {
        printf("profiles UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("profiles UI: all checks passed\n");
    return 0;
}
