#include <mw/branding.h>
#include <string.h>

#include "daemon_client.h"
#include "ui.h"

void draw_dashboard(cui_ctx *ui, const char *socket_path,
                    dashboard_state *dashboard)
{
    static const char pause_request[] =
        "{\"id\":2,\"cmd\":\"pause\",\"seconds\":300}";
    static const char resume_request[] = "{\"id\":2,\"cmd\":\"resume\"}";
    static const char panic_request[] = "{\"id\":2,\"cmd\":\"panic\"}";
    const mw_json_obj *status = &dashboard->status;
    const char *ip, *country, *region, *city, *killswitch;
    uint64_t tunnel, pause_seconds, panic;
    int can_resume;

    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, MW_PRODUCT_NAME, 1);
        cui_label(ui, text.dashboard);
        if (!dashboard->connected) {
            cui_alert(ui, text.daemon_unreachable,
                      .description = text.daemon_unreachable_description,
                      .tone = CUI_TONE_DANGER);
        } else {
            cui_alert(ui, text.daemon_connected,
                      .description = text.daemon_status_description,
                      .tone = CUI_TONE_INFO);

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

            killswitch = mw_json_str(status, "killswitch");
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
                if (strcmp(killswitch, "paused-by-user") == 0) {
                    cui_alert(ui, text.paused_alert,
                              .description = text.paused_description,
                              .tone = CUI_TONE_WARNING);
                    if (mw_json_uint(status, "pause_seconds", &pause_seconds))
                        cui_textf(ui, text.pause_remaining_format,
                                  (unsigned long long)pause_seconds);
                }

                can_resume = strncmp(killswitch, "blocked-", 8) == 0 ||
                             strcmp(killswitch, "paused-by-user") == 0;
                cui_row(ui, .gap = 8, .wrap = true) {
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
