/* Site history (M7.1, M7.3): the lock state of the encrypted site memory, the
 * unlock/create flow, and the dialog explaining a site the resolver refused
 * because it was remembered with another IP. The browsable site list and the
 * allow/remember/block actions arrive with M7.4. */
#include <stdio.h>
#include <string.h>

#include <mw/mem.h>

#include "daemon_client.h"
#include "palette.h"
#include "ui.h"

static void passphrase_wipe(history_state *history)
{
    mw_memzero(history->passphrase, sizeof history->passphrase);
}

static void history_loading(cui_ctx *ui)
{
    cui_card(ui, .id = "history-loading", .pad = MW_UI_SPACE_4,
             .gap = MW_UI_SPACE_3, .width = CUI_FILL) {
        cui_skeleton_group(ui, .dither = true) {
            cui_skeleton(ui, CUI_PCT(30), 20);
            cui_skeleton(ui, CUI_FILL, 12);
            cui_skeleton(ui, CUI_FILL, 44);
        }
        cui_secondary(ui, text.loading);
    }
}

/* Runs the requested action outside the CUI block, so the passphrase buffer is
 * cleared and the state refreshed without shifting widget ids mid-frame. */
static void history_submit(const char *socket_path, history_state *history,
                           int create)
{
    int rc = create ? history_create(socket_path, history->passphrase)
                    : history_unlock(socket_path, history->passphrase);

    passphrase_wipe(history);
    if (rc == 1) {
        history->notice = create ? text.history_created_toast
                                 : text.history_unlocked_toast;
        history->notice_tone = CUI_TONE_SUCCESS;
        (void)read_history(socket_path, history);
    } else if (rc < 0) {
        history->notice = create ? text.history_create_failed
                                 : text.history_wrong_passphrase;
        history->notice_tone = CUI_TONE_DANGER;
    } else {
        history->notice = text.history_unavailable;
        history->notice_tone = CUI_TONE_DANGER;
    }
}

void draw_history(cui_ctx *ui, const char *socket_path,
                  dashboard_state *dashboard)
{
    history_state *history = &dashboard->history;
    size_t len = strlen(history->passphrase);
    int submit = 0; /* 0 none, 1 unlock, 2 create */

    cui_column(ui, .pad = MW_UI_SPACE_5, .gap = MW_UI_SPACE_3,
               .width = CUI_FILL) {
        cui_heading(ui, text.history, 2);
        cui_secondary(ui, text.history_description);

        if (!history->checked) {
            history_loading(ui);
        } else if (!history->ok) {
            cui_alert(ui, text.history_unavailable, .tone = CUI_TONE_DANGER);
        } else if (history->locked) {
            cui_alert(ui, text.history_locked_banner,
                      .tone = CUI_TONE_WARNING);
            cui_card(ui, .id = "history-unlock", .pad = MW_UI_SPACE_4,
                     .gap = MW_UI_SPACE_3, .width = CUI_FILL) {
                if (!history->exists)
                    cui_secondary(ui, text.history_create_hint);
                if (cui_input(ui, "history-passphrase", history->passphrase,
                              sizeof history->passphrase,
                              .label = text.history_passphrase,
                              .hint = text.history_passphrase_hint,
                              .password = true,
                              .autofocus = true) &
                    CUI_SUBMITTED)
                    submit = history->exists ? 1 : 2;
                if (history->exists) {
                    if (cui_button(ui, text.history_unlock,
                                   .variant = CUI_BUTTON_PRIMARY,
                                   .disabled = len == 0))
                        submit = 1;
                } else if (cui_button(ui, text.history_create,
                                      .variant = CUI_BUTTON_PRIMARY,
                                      .disabled = len < MW_HISTORY_PASS_MIN)) {
                    submit = 2;
                }
            }
        } else {
            char count_line[64];

            (void)snprintf(count_line, sizeof count_line,
                           text.history_sites_format, history->count);
            cui_alert(ui, count_line, .tone = CUI_TONE_SUCCESS);
            if (cui_button(ui, text.history_lock,
                           .variant = CUI_BUTTON_OUTLINE)) {
                if (history_lock(socket_path) == 1) {
                    history->notice = text.history_locked_toast;
                    history->notice_tone = CUI_TONE_WARNING;
                } else {
                    history->notice = text.history_unavailable;
                    history->notice_tone = CUI_TONE_DANGER;
                }
                passphrase_wipe(history);
                (void)read_history(socket_path, history);
            }
        }

        if (history->notice)
            cui_alert(ui, history->notice, .tone = history->notice_tone);
    }

    if (submit)
        history_submit(socket_path, history, submit == 2);
}

void draw_mismatch_dialog(cui_ctx *ui, dashboard_state *dashboard)
{
    history_state *history = &dashboard->history;
    const site_mismatch *m = &history->mismatch;
    char seen[256], now[256];

    if (!history->mismatch_dialog || m->site[0] == '\0')
        return;
    if (m->seen_where[0])
        (void)snprintf(seen, sizeof seen, text.mismatch_seen_format,
                       m->seen_ip, m->seen_where);
    else
        (void)snprintf(seen, sizeof seen, text.mismatch_seen_ip_format,
                       m->seen_ip);
    if (m->now_where[0])
        (void)snprintf(now, sizeof now, text.mismatch_now_format, m->now_ip,
                       m->now_where);
    else
        (void)snprintf(now, sizeof now, text.mismatch_now_ip_format,
                       m->now_ip);

    cui_dialog(ui, text.mismatch_title, &history->mismatch_dialog,
               .description = text.mismatch_description) {
        cui_heading(ui, m->site, 3);
        cui_secondary(ui, seen);
        cui_secondary(ui, now);
        cui_secondary(ui, text.mismatch_why);
        cui_secondary(ui, text.mismatch_hint);
        cui_dialog_footer(ui) {
            if (cui_button(ui, text.mismatch_close,
                           .variant = CUI_BUTTON_SECONDARY))
                history->mismatch_dialog = false;
        }
    }
}
