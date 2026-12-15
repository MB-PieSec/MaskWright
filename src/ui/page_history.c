/* Site history (M7.1, M7.3, M7.4): the lock state of the encrypted site
 * memory, the unlock/create flow, the browsable list with per-site forget,
 * export and wipe, and the dialog explaining a site the resolver refused
 * because it was remembered with another IP, with its three actions. */
#include <stdio.h>
#include <string.h>

#include <mw/branding.h>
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

/* Reports one action's outcome and re-reads the store; the site list is
 * invalidated so the next poll reloads it. */
static void action_done(const char *socket_path, history_state *history,
                        int rc, const char *ok, int ok_tone, const char *fail)
{
    history->notice = rc == 1 ? ok : fail;
    history->notice_tone = rc == 1 ? ok_tone : CUI_TONE_DANGER;
    (void)read_history(socket_path, history);
    history->sites_loaded = 0;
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
        history->sites_loaded = 0;
    } else if (rc < 0) {
        history->notice = create ? text.history_create_failed
                                 : text.history_wrong_passphrase;
        history->notice_tone = CUI_TONE_DANGER;
    } else {
        history->notice = text.history_unavailable;
        history->notice_tone = CUI_TONE_DANGER;
    }
}

/* One row of the site list. Returns 1 when its Forget button was clicked. */
static int site_row(cui_ctx *ui, const mw_history_site *site)
{
    char id[MW_HISTORY_HOST_MAX + 32];
    int clicked = 0;

    (void)snprintf(id, sizeof id, "%s###forget-%s", text.history_forget,
                   site->host);
    /* The height matches the virtual list's row height, or the rows drift. */
    cui_row(ui, .width = CUI_FILL, .height = CUI_PX(48),
            .align = CUI_ALIGN_CENTER) {
        cui_column(ui, .width = CUI_FILL) {
            cui_label(ui, site->host);
            if (site->ip[0])
                cui_secondary(ui, site->ip);
        }
        if (cui_button(ui, id, .variant = CUI_BUTTON_OUTLINE))
            clicked = 1;
    }
    return clicked;
}

void draw_history(cui_ctx *ui, const char *socket_path,
                  dashboard_state *dashboard)
{
    history_state *history = &dashboard->history;
    size_t len = strlen(history->passphrase);
    int submit = 0; /* 0 none, 1 unlock, 2 create */
    int lock = 0;
    int wipe_confirm = 0;
    int forget_at = -1;
    static bool wipe_open;
    static bool export_open;
    static char export_dest[1024];
    static int export_failed;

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
            char default_name[128];

            (void)snprintf(count_line, sizeof count_line,
                           text.history_sites_format, history->count);
            cui_alert(ui, count_line, .tone = CUI_TONE_SUCCESS);
            cui_row(ui, .width = CUI_FILL, .gap = MW_UI_SPACE_2,
                    .align = CUI_ALIGN_CENTER) {
                if (cui_button(ui, text.export_button,
                               .variant = CUI_BUTTON_SECONDARY,
                               .icon = CUI_ICON_DOWNLOAD,
                               .disabled = !history->sites_loaded)) {
                    export_failed = 0;
                    export_open = true;
                }
                if (cui_button(ui, text.history_wipe,
                               .variant = CUI_BUTTON_OUTLINE))
                    wipe_open = true;
                cui_spacer(ui);
                if (cui_button(ui, text.history_lock,
                               .variant = CUI_BUTTON_OUTLINE))
                    lock = 1;
            }
            if (export_failed)
                cui_alert(ui, text.history_export_failed,
                          .tone = CUI_TONE_DANGER);
            (void)snprintf(default_name, sizeof default_name,
                           text.history_export_name_format, MW_PRODUCT_SLUG);
            if (cui_file_picker(ui, "history-export", &export_open,
                                export_dest, sizeof export_dest, .save = true,
                                .title = text.export_title,
                                .name = default_name, .filter = "*.txt",
                                .filter_label = text.history)) {
                if (export_sites(history, export_dest)) {
                    cui_toast(ui, text.history_export_saved,
                              .tone = CUI_TONE_SUCCESS);
                    export_failed = 0;
                } else {
                    export_failed = 1;
                }
            }
            cui_secondary(ui, text.history_export_hint);

            cui_label(ui, text.history_sites_heading);
            if (!history->sites_loaded) {
                cui_secondary(ui, text.history_sites_loading);
            } else if (history->sites_count == 0) {
                cui_secondary(ui, text.history_sites_empty);
            } else {
                int first, last, i;

                cui_virtual_list_begin(ui, "history-sites",
                                       (int)history->sites_count, 48,
                                       CUI_PX(300), &first, &last);
                for (i = first; i < last; i++)
                    if (site_row(ui, &history->sites[i]))
                        forget_at = i;
                cui_virtual_list_end(ui);
            }
        }

        if (history->notice)
            cui_alert(ui, history->notice, .tone = history->notice_tone);
    }

    /* Wiping the list is not undoable, so it asks first (F10). */
    cui_dialog(ui, text.history_wipe_title, &wipe_open,
               .description = text.history_wipe_description) {
        cui_dialog_footer(ui) {
            if (cui_button(ui, text.cancel, .variant = CUI_BUTTON_SECONDARY))
                wipe_open = false;
            if (cui_button(ui, text.history_wipe_confirm,
                           .variant = CUI_BUTTON_DANGER))
                wipe_confirm = 1;
        }
    }
    if (wipe_confirm) {
        wipe_open = false;
        action_done(socket_path, history, wipe_history(socket_path),
                    text.history_wiped_toast, CUI_TONE_SUCCESS,
                    text.action_failed);
    }
    if (lock) {
        action_done(socket_path, history, history_lock(socket_path),
                    text.history_locked_toast, CUI_TONE_WARNING,
                    text.history_unavailable);
        passphrase_wipe(history);
    }
    if (forget_at >= 0) {
        action_done(socket_path, history,
                    forget_site(socket_path, history->sites[forget_at].host),
                    text.history_forgot_toast, CUI_TONE_SUCCESS,
                    text.action_failed);
    }
    if (submit)
        history_submit(socket_path, history, submit == 2);
}

void draw_mismatch_dialog(cui_ctx *ui, const char *socket_path,
                          dashboard_state *dashboard)
{
    history_state *history = &dashboard->history;
    const site_mismatch *m = &history->mismatch;
    char seen[256], now[256];
    int action = -1;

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

    /* Wide enough for the four actions side by side. */
    cui_dialog(ui, text.mismatch_title, &history->mismatch_dialog,
               .description = text.mismatch_description, .width = 520) {
        cui_heading(ui, m->site, 3);
        cui_secondary(ui, seen);
        cui_secondary(ui, now);
        cui_secondary(ui, text.mismatch_why);
        cui_secondary(ui, text.mismatch_hint);
        cui_dialog_footer(ui) {
            if (cui_button(ui, text.mismatch_close,
                           .variant = CUI_BUTTON_SECONDARY))
                history->mismatch_dialog = false;
            if (cui_button(ui, text.mismatch_allow_once,
                           .variant = CUI_BUTTON_SECONDARY))
                action = 0;
            if (cui_button(ui, text.mismatch_remember,
                           .variant = CUI_BUTTON_PRIMARY))
                action = 1;
            if (cui_button(ui, text.mismatch_block,
                           .variant = CUI_BUTTON_DANGER))
                action = 2;
        }
    }
    if (action >= 0) {
        const char *toast;
        int tone;
        int rc = site_action(socket_path, m->site, action);

        if (action == 0) {
            toast = text.mismatch_allowed_toast;
            tone = CUI_TONE_SUCCESS;
        } else if (action == 1) {
            toast = text.mismatch_remembered_toast;
            tone = CUI_TONE_SUCCESS;
        } else {
            toast = text.mismatch_blocked_toast;
            tone = CUI_TONE_WARNING;
        }
        history->mismatch_dialog = false;
        action_done(socket_path, history, rc, toast, tone, text.action_failed);
    }
}
