/* Drives the Site history screen with synthetic input (M7.1): the lock/unlock
 * and create forms, the passphrase buffer, and what a missing daemon does. */
#define main ui_main_unused
#include "../src/ui/strings.c"
#include "../src/ui/daemon_client.c"
#include "../src/ui/page_history.c"
#undef main

#include <cui/cui_render.h>
#include <stdio.h>
#include <string.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failed++; } \
} while (0)

static void frames(cui_ctx *ui, dashboard_state *d, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        cui_begin_frame(ui, 1.0f / 60.0f);
        draw_history(ui, "/tmp/no-such-socket", d);
        draw_mismatch_dialog(ui, d);
        cui_end_frame(ui);
    }
}

static void click(cui_ctx *ui, dashboard_state *d, const char *id)
{
    cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));

    cui_input_mouse_move(ui, r.x + r.w / 2, r.y + r.h / 2);
    frames(ui, d, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, true);
    frames(ui, d, 1);
    cui_input_mouse_button(ui, CUI_MOUSE_LEFT, false);
    frames(ui, d, 3);
}

int main(void)
{
    cui_sw_renderer *sw = cui_sw_create();
    cui_ctx *ui = cui_create(&(cui_ctx_desc){ .renderer = cui_sw_iface(sw) });
    dashboard_state d;

    memset(&d, 0, sizeof d);
    cui_set_viewport(ui, 900, 1200, 1);
    cui_set_reduced_motion(ui, true);
    frames(ui, &d, 3); /* first read: the loading card, no crash */

    /* Locked with an existing file: type a passphrase, then unlock. The daemon
     * is not there, so the failure is reported and the buffer is wiped. */
    d.history.ok = 1;
    d.history.checked = 1;
    d.history.locked = 1;
    d.history.exists = 1;
    frames(ui, &d, 2);
    click(ui, &d, "history-passphrase");
    cui_input_text(ui, "correct horse");
    frames(ui, &d, 2);
    CHECK(strcmp(d.history.passphrase, "correct horse") == 0);
    click(ui, &d, text.history_unlock);
    CHECK(d.history.notice == text.history_unavailable);
    CHECK(d.history.notice_tone == CUI_TONE_DANGER);
    CHECK(d.history.passphrase[0] == '\0');

    /* No file yet: Create is disabled under the minimum length. */
    d.history.exists = 0;
    d.history.notice = NULL;
    frames(ui, &d, 2);
    click(ui, &d, "history-passphrase");
    cui_input_text(ui, "short");
    frames(ui, &d, 2);
    click(ui, &d, text.history_create);
    CHECK(d.history.notice == NULL);
    CHECK(strcmp(d.history.passphrase, "short") == 0);

    /* Long enough: the click reaches the daemon client, which cannot connect. */
    click(ui, &d, "history-passphrase");
    cui_input_text(ui, "er!!");
    frames(ui, &d, 2);
    click(ui, &d, text.history_create);
    CHECK(d.history.notice == text.history_unavailable);
    CHECK(d.history.passphrase[0] == '\0');

    /* Unlocked: Lock now reports the same missing daemon. */
    d.history.ok = 1;
    d.history.locked = 0;
    d.history.exists = 1;
    d.history.count = 3;
    d.history.notice = NULL;
    frames(ui, &d, 2);
    click(ui, &d, text.history_lock);
    CHECK(d.history.notice == text.history_unavailable);
    CHECK(d.history.notice_tone == CUI_TONE_DANGER);

    /* The mismatch dialog (M7.3) shows the remembered and current identity and
     * closes on its button without reopening for the same sequence number. */
    d.history.ok = 1;
    d.history.locked = 0;
    d.history.exists = 1;
    d.history.notice = NULL;
    d.history.mismatch.seq = 2;
    (void)snprintf(d.history.mismatch.site,
                   sizeof d.history.mismatch.site, "shop.example.co.uk");
    (void)snprintf(d.history.mismatch.seen_ip,
                   sizeof d.history.mismatch.seen_ip, "203.0.113.9");
    (void)snprintf(d.history.mismatch.seen_where,
                   sizeof d.history.mismatch.seen_where, "Amsterdam, NL");
    (void)snprintf(d.history.mismatch.now_ip,
                   sizeof d.history.mismatch.now_ip, "198.51.100.7");
    (void)snprintf(d.history.mismatch.now_where,
                   sizeof d.history.mismatch.now_where, "Paris, FR");
    d.history.mismatch_seen = 1;
    d.history.mismatch_dialog = true;
    frames(ui, &d, 3);
    click(ui, &d, text.mismatch_close);
    CHECK(!d.history.mismatch_dialog);

    /* A dialog flag with no site (the daemon locked the history) draws
     * nothing and must not crash. */
    d.history.mismatch.site[0] = '\0';
    d.history.mismatch_dialog = true;
    frames(ui, &d, 2);
    CHECK(d.history.mismatch_dialog); /* untouched: nothing to close */

    /* Unreachable daemon: the page says so instead of showing stale state. */
    d.history.ok = 0;
    frames(ui, &d, 2);

    cui_destroy(ui);
    cui_sw_destroy(sw);
    if (failed) {
        printf("history UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("history UI: all checks passed\n");
    return 0;
}
