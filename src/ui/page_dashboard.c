#include <mw/branding.h>
#include <stdio.h>
#include <string.h>
#include <cui/cui.h>

#include "daemon_client.h"
#include "palette.h"
#include "ui.h"

/* The five states of DESIGN.md §5.1, taken only from the status reply. */
enum hero_state {
    HERO_UNREACHABLE,
    HERO_INACTIVE,
    HERO_PROTECTED,
    HERO_PAUSED,
    HERO_BLOCKED_IP,
    HERO_BLOCKED_NET
};

typedef struct hero_look {
    mw_ui_role fill;   /* fill, glow and icon */
    mw_ui_role edge;   /* border */
    const char *icon;
    const char *word;
    int gradient;      /* 0 keeps the two still states flat and desaturated */
} hero_look;

static enum hero_state hero_state_of(int connected, const char *killswitch)
{
    if (!connected)
        return HERO_UNREACHABLE;
    if (!killswitch || !killswitch[0] || strcmp(killswitch, "init") == 0)
        return HERO_INACTIVE;
    if (strcmp(killswitch, "armed-ok") == 0)
        return HERO_PROTECTED;
    if (strcmp(killswitch, "paused-by-user") == 0)
        return HERO_PAUSED;
    if (strcmp(killswitch, "blocked-ip-changed") == 0)
        return HERO_BLOCKED_IP;
    if (strcmp(killswitch, "blocked-no-connection") == 0)
        return HERO_BLOCKED_NET;
    return HERO_INACTIVE;
}

/* The hero's surface: fill, glow and border from the palette, drawn under the
 * box that holds the content (its rectangle comes from the previous frame). */
static void paint_hero(cui_ctx *ui, const char *id, const hero_look *look,
                       int light)
{
    cui_rect r = cui_get_rect(ui, cui_make_id(ui, id));
    mw_ui_glow fill = mw_ui_glow_of(look->fill, light);
    mw_ui_glow edge = mw_ui_glow_of(look->edge, light);
    float radius = cui_theme_get(ui)->radius_surface;

    if (r.w <= 0 || r.h <= 0)
        return;
    cui_draw_shadow(ui, r, CUI_CORNERS(radius), 24, 1, (cui_vec2){ 0, 5 },
                    fill.glow);
    cui_draw_rect_gradient(ui, r, CUI_CORNERS(radius), fill.top, fill.bottom);
    cui_draw_rect_border(ui, r, CUI_CORNERS(radius), (cui_color){ 0 },
                         edge.edge, 1.0f);
}

static void explain(char *out, size_t size, enum hero_state state,
                    uint64_t pause_seconds, int have_pause)
{
    switch (state) {
    case HERO_UNREACHABLE:
        (void)snprintf(out, size, text.hero_start_format,
                       text.daemon_unreachable_description,
                       MW_PRODUCT_SLUG);
        break;
    case HERO_INACTIVE:
        (void)snprintf(out, size, "%s", text.hero_inactive_description);
        break;
    case HERO_PROTECTED:
        (void)snprintf(out, size, "%s", text.hero_protected_description);
        break;
    case HERO_PAUSED:
        if (have_pause) {
            char left[64];

            (void)snprintf(left, sizeof left, text.pause_remaining_format,
                           (unsigned long long)pause_seconds);
            (void)snprintf(out, size, "%s %s", text.paused_description, left);
        } else {
            (void)snprintf(out, size, "%s", text.paused_description);
        }
        break;
    case HERO_BLOCKED_IP:
        (void)snprintf(out, size, "%s", text.hero_blocked_ip_description);
        break;
    case HERO_BLOCKED_NET:
        (void)snprintf(out, size, "%s", text.hero_blocked_net_description);
        break;
    }
}

void draw_dashboard(cui_ctx *ui, const char *socket_path,
                    dashboard_state *dashboard)
{
    static const char pause_request[] =
        "{\"id\":2,\"cmd\":\"pause\",\"seconds\":300}";
    static const char resume_request[] = "{\"id\":2,\"cmd\":\"resume\"}";
    static const char panic_request[] = "{\"id\":2,\"cmd\":\"panic\"}";
    const mw_json_obj *status = &dashboard->status;
    const char *ip, *country, *region, *city, *killswitch;
    uint64_t tunnel, pause_seconds = 0, panic;
    int have_pause, can_resume;
    int light = cui_get_theme_mode(ui) == CUI_THEME_LIGHT;
    enum hero_state state;
    hero_look look;
    char why[256];

    killswitch = mw_json_str(status, "killswitch");
    state = hero_state_of(dashboard->connected, killswitch);
    have_pause = mw_json_uint(status, "pause_seconds", &pause_seconds) != 0;
    explain(why, sizeof why, state, pause_seconds, have_pause);

    look.fill = state == HERO_PROTECTED ? MW_UI_ACTIVE :
                state == HERO_PAUSED ? MW_UI_PAUSED :
                state == HERO_BLOCKED_IP || state == HERO_BLOCKED_NET
                    ? MW_UI_BLOCKED : MW_UI_INACTIVE;
    look.edge = state == HERO_UNREACHABLE ? MW_UI_BLOCKED : look.fill;
    look.icon = state == HERO_PROTECTED ? CUI_ICON_SHIELD :
                state == HERO_PAUSED ? CUI_ICON_PAUSE :
                state == HERO_BLOCKED_IP || state == HERO_BLOCKED_NET
                    ? CUI_ICON_TRIANGLE_ALERT :
                state == HERO_UNREACHABLE ? CUI_ICON_CIRCLE_ALERT
                                          : CUI_ICON_CIRCLE_DOT;
    look.word = state == HERO_PROTECTED ? text.hero_protected :
                state == HERO_PAUSED ? text.hero_paused :
                state == HERO_BLOCKED_IP || state == HERO_BLOCKED_NET
                    ? text.hero_blocked :
                state == HERO_UNREACHABLE ? text.daemon_unreachable
                                          : text.kill_switch_not_armed;
    look.gradient = state == HERO_PROTECTED || state == HERO_PAUSED ||
                    state == HERO_BLOCKED_IP || state == HERO_BLOCKED_NET;

    cui_column(ui, .pad = MW_UI_SPACE_5, .gap = MW_UI_SPACE_3,
               .width = CUI_FILL) {
        paint_hero(ui, "hero", &look, light);
        cui_box(ui, .id = "hero", .width = CUI_FILL, .pad = MW_UI_SPACE_5,
                .gap = MW_UI_SPACE_3) {
            cui_row(ui, .gap = MW_UI_SPACE_3, .align = CUI_ALIGN_CENTER) {
                cui_icon(ui, look.icon, 30, mw_ui_solid(look.fill, light));
                if (look.gradient) {
                    mw_ui_gradient g = mw_ui_gradient_of(look.fill, light);

                    cui_gradient_text(ui, look.word,
                                      .font = CUI_FONT_DISPLAY, .size = 34,
                                      .from = g.from, .to = g.to);
                } else {
                    cui_heading(ui, look.word, 1);
                }
            }
            cui_secondary(ui, why);

            if (dashboard->connected && killswitch && killswitch[0]) {
                can_resume = strncmp(killswitch, "blocked-", 8) == 0 ||
                             strcmp(killswitch, "paused-by-user") == 0;
                cui_row(ui, .gap = MW_UI_SPACE_2, .wrap = true) {
                    if (cui_button(ui, text.pause_button,
                                   .variant = CUI_BUTTON_DANGER,
                                   .disabled = strcmp(killswitch, "init") == 0))
                        dashboard->pause_dialog = 1;
                    if (cui_button(ui, text.panic_button,
                                   .variant = CUI_BUTTON_DANGER)) {
                        int ok = send_control(socket_path, panic_request, 2);

                        dashboard->notice = ok > 0 ? NULL : text.action_failed;
                        dashboard->notice_tone = CUI_TONE_DANGER;
                        dashboard->refresh_now = 1;
                    }
                    if (can_resume &&
                        cui_button(ui, text.resume_button,
                                   .variant = CUI_BUTTON_PRIMARY))
                        dashboard->resume_dialog = 1;
                }
            }
        }

        if (dashboard->connected) {
            ip = mw_json_str(status, "ip");
            cui_label(ui, text.current_ip);
            if (ip && ip[0])
                cui_heading(ui, ip, 2);
            else
                cui_secondary(ui, text.ip_unknown);

            country = mw_json_str(status, "country");
            region = mw_json_str(status, "region");
            city = mw_json_str(status, "city");
            if ((country && country[0]) || (region && region[0]) ||
                (city && city[0])) {
                cui_label(ui, text.location);
                if (city && city[0])
                    cui_secondary(ui, city);
                if (region && region[0])
                    cui_secondary(ui, region);
                if (country && country[0])
                    cui_secondary(ui, country);
            }

            cui_row(ui, .gap = 8) {
                cui_label(ui, text.tunnel);
                if (mw_json_uint(status, "tunnel", &tunnel))
                    cui_badge(ui, tunnel ? text.tunnel_yes : text.tunnel_no,
                              .tone = tunnel ? CUI_TONE_SUCCESS :
                                               CUI_TONE_NEUTRAL);
            }

            cui_label(ui, text.kill_switch);
            if (killswitch && killswitch[0]) {
                cui_badge(ui, killswitch,
                          .tone = strcmp(killswitch, "armed-ok") == 0
                                      ? CUI_TONE_SUCCESS
                                      : CUI_TONE_DANGER,
                          .dot = true);
                if (mw_json_uint(status, "panic", &panic) && panic)
                    cui_alert(ui, text.panic_alert,
                              .description = text.panic_description,
                              .tone = CUI_TONE_DANGER);
            } else {
                cui_badge(ui, text.kill_switch_not_armed,
                          .tone = CUI_TONE_DANGER, .dot = true);
            }
        }
        if (dashboard->notice)
            cui_alert(ui, dashboard->notice,
                      .tone = dashboard->notice_tone);
    }

    cui_dialog(ui, text.pause_title, &dashboard->pause_dialog,
               .description = text.pause_description) {
        cui_dialog_footer(ui) {
            if (cui_button(ui, text.cancel, .variant = CUI_BUTTON_SECONDARY))
                dashboard->pause_dialog = 0;
            if (cui_button(ui, text.pause_confirm,
                           .variant = CUI_BUTTON_DANGER)) {
                int ok = send_control(socket_path, pause_request, 2);

                dashboard->notice = ok > 0 ? NULL : text.action_failed;
                dashboard->notice_tone = ok ? CUI_TONE_WARNING :
                                              CUI_TONE_DANGER;
                dashboard->pause_dialog = 0;
                dashboard->refresh_now = 1;
            }
        }
    }

    cui_dialog(ui, text.resume_title, &dashboard->resume_dialog,
               .description = text.resume_description) {
        cui_dialog_footer(ui) {
            if (cui_button(ui, text.cancel, .variant = CUI_BUTTON_SECONDARY))
                dashboard->resume_dialog = 0;
            if (cui_button(ui, text.resume_confirm,
                           .variant = CUI_BUTTON_PRIMARY)) {
                int ok = send_control(socket_path, resume_request, 2);

                dashboard->notice = ok > 0 ? text.resume_notice :
                                             text.action_failed;
                dashboard->notice_tone = ok > 0 ? CUI_TONE_INFO :
                                                  CUI_TONE_DANGER;
                dashboard->resume_dialog = 0;
                dashboard->refresh_now = 1;
            }
        }
    }
}
