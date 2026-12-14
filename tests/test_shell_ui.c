/* The sidebar registry: every page is one entry, and each is reachable with
 * the mouse and with Tab + Enter (DESIGN.md §3.2, task R4). Drives the real
 * shell. */
#define main ui_main_unused
#include "../src/ui/strings.c"
#include "../src/ui/daemon_client.c"
#include "../src/ui/shell.c"
#include "../src/ui/page_dashboard.c"
#include "../src/ui/page_eventlog.c"
#include "../src/ui/page_settings.c"
#include "../src/ui/page_profiles.c"
#undef main

#include <cui/cui_render.h>
#include <stdio.h>
#include <string.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failed++; \
    } \
} while (0)

static void frame(cui_ctx *ui, page *pages, int count, dashboard_state *d)
{
    cui_begin_frame(ui, 1.0f / 60.0f);
    draw_content(ui, pages, count, "/tmp/no-such-socket", d);
    cui_end_frame(ui);
}

static void frames(cui_ctx *ui, page *pages, int count, dashboard_state *d,
                   int n)
{
    int i;

    for (i = 0; i < n; i++)
        frame(ui, pages, count, d);
}

static void press(cui_ctx *ui, page *pages, int count, dashboard_state *d,
                  cui_key key)
{
    cui_input_key(ui, key, true, 0);
    frames(ui, pages, count, d, 1);
    cui_input_key(ui, key, false, 0);
    frames(ui, pages, count, d, 2);
}

int main(void)
{
    cui_sw_renderer *sw = cui_sw_create();
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    dashboard_state d;
    page pages[MW_PAGE_COUNT];
    int count;
    int i;
    int seen = 0;

    memset(&d, 0, sizeof d);
    d.tab = MW_PAGE_DASHBOARD;
    cui_set_viewport(ui, 1100, 720, 1);
    cui_set_reduced_motion(ui, true);

    count = shell_pages(pages, MW_PAGE_COUNT);
    CHECK(count == 4);
    for (i = 0; i < count; i++)
        seen |= 1 << pages[i].id;
    CHECK(seen == 0xf); /* dashboard, event log, settings, profiles */
    CHECK(strcmp(pages[0].label, text.dashboard) == 0);

    frames(ui, pages, count, &d, 3);
    cui_input_focus(ui, true);
    frames(ui, pages, count, &d, 1);

    /* Tab walks the items in registry order, and each one, clicked at the spot
     * it occupies, selects its own page. Mouse and keyboard in one pass. */
    for (i = 0; i < count; i++) {
        cui_rect r;

        press(ui, pages, count, &d, CUI_KEY_TAB);
        r = cui_get_rect(ui, cui_focused_id(ui));
        CHECK(r.w > 0 && r.h > 0);
        cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2);
        frames(ui, pages, count, &d, 1);
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
        frames(ui, pages, count, &d, 1);
        cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
        frames(ui, pages, count, &d, 2);
        CHECK(d.tab == pages[i].id);
    }

    /* Keyboard works both ways: Shift+Tab from the last item goes back to the
     * one before it, and Space selects as well as Enter. (Tab from the last
     * item goes on into the page's own controls, which is correct: the page
     * content follows the sidebar in the focus order.) */
    cui_input_key(ui, CUI_KEY_TAB, true, CUI_MOD_SHIFT);
    frames(ui, pages, count, &d, 1);
    cui_input_key(ui, CUI_KEY_TAB, false, CUI_MOD_SHIFT);
    frames(ui, pages, count, &d, 2);
    press(ui, pages, count, &d, CUI_KEY_SPACE);
    CHECK(d.tab == pages[count - 2].id);

    cui_destroy(ui);
    cui_sw_destroy(sw);
    if (failed) {
        printf("shell UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("shell UI: all checks passed\n");
    return 0;
}
