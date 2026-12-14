#include <mw/killswitch.h>
#include <mw/netmon.h>
#include <stdio.h>
#include <string.h>

#include "daemon_client.h"
#include "ui.h"

void draw_settings(cui_ctx *ui, const char *socket_path,
                   dashboard_state *dashboard)
{
    settings_state *settings = &dashboard->settings;
    kill_switch_settings_state *kill_switch = &dashboard->kill_switch;
    dns_settings_state *dns = &dashboard->dns;
    geo_settings_state *geo = &dashboard->geo;
    char lines[MW_JSON_STR_MAX];
    char *line;
    int i;

    (void)snprintf(lines, sizeof lines, "%s", settings->interfaces);
    line = lines;

    cui_scroll(ui, .id = "settings", .height = CUI_PX(480),
               .width = CUI_FILL) {
        cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
            cui_heading(ui, text.settings, 2);
            cui_secondary(ui, text.settings_description);

            if (!settings->ok) {
                cui_alert(ui, text.settings_unavailable,
                          .tone = CUI_TONE_DANGER);
            } else {
                cui_number(ui, "interval", &settings->interval,
                           MW_POLL_MIN_S, MW_POLL_MAX_S,
                           .label = text.settings_interval, .step = 1,
                           .suffix = "s");
                cui_secondary(ui, text.settings_interval_hint);
                cui_label(ui, text.settings_endpoints);
                for (i = 0; i < MW_ENDPOINT_MAX; i++) {
                    char label[32];
                    char id[16];

                    (void)snprintf(label, sizeof label,
                                   text.settings_endpoint_format, i + 1);
                    (void)snprintf(id, sizeof id, "endpoint%d", i);
                    cui_input(ui, id, settings->endpoints[i],
                              sizeof settings->endpoints[i], .label = label,
                              .placeholder = i == 0 ? "https://" : NULL);
                }
                cui_secondary(ui, text.settings_endpoints_hint);
                if (cui_button(ui, text.settings_endpoint_defaults,
                               .variant = CUI_BUTTON_OUTLINE)) {
                    static const char *const defaults[] = {
                        "https://api.ipify.org", "https://ifconfig.me/ip",
                        "https://icanhazip.com"};
                    size_t j;

                    for (j = 0; j < sizeof defaults / sizeof *defaults &&
                                j < MW_ENDPOINT_MAX;
                         j++)
                        (void)snprintf(settings->endpoints[j],
                                       sizeof settings->endpoints[j], "%s",
                                       defaults[j]);
                    settings->notice = text.settings_endpoint_filled;
                    settings->notice_tone = CUI_TONE_INFO;
                }
                if (cui_button(ui, text.settings_save,
                               .variant = CUI_BUTTON_PRIMARY)) {
                    int rc = save_settings(socket_path, settings);

                    settings->notice = rc == 1 ? text.settings_saved :
                                       rc < 0 ? text.settings_invalid :
                                                text.settings_unavailable;
                    settings->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                      CUI_TONE_DANGER;
                    if (rc == 1)
                        (void)read_settings(socket_path, settings, 1);
                }
                if (settings->notice)
                    cui_alert(ui, settings->notice,
                              .tone = settings->notice_tone);
            }

            cui_label(ui, text.settings_interfaces);
            if (!line[0]) {
                cui_secondary(ui, text.settings_no_interfaces);
            } else {
                while (line && *line) {
                    char *nl = strchr(line, '\n');
                    char *space;

                    if (nl)
                        *nl = '\0';
                    space = strrchr(line, ' ');
                    if (space) {
                        int kind = space[1] - '0';

                        *space = '\0';
                        cui_row(ui, .gap = 8) {
                            cui_label(ui, line);
                            if (kind == MW_IFACE_TUNNEL)
                                cui_badge(ui, text.iface_tunnel,
                                          .tone = CUI_TONE_SUCCESS);
                            else if (kind == MW_IFACE_PHYSICAL)
                                cui_badge(ui, text.iface_physical,
                                          .tone = CUI_TONE_INFO);
                            else
                                cui_badge(ui, text.iface_other,
                                          .tone = CUI_TONE_NEUTRAL);
                        }
                    } else {
                        cui_secondary(ui, line);
                    }
                    if (!nl)
                        break;
                    line = nl + 1;
                }
            }
            cui_secondary(ui, text.settings_interfaces_hint);

            cui_card(ui, .id = "kill-switch-settings", .pad = 12, .gap = 8,
                     .width = CUI_FILL) {
                cui_heading(ui, text.ks_settings, 3);
                cui_secondary(ui, text.ks_settings_description);
                if (!kill_switch->ok) {
                    cui_alert(ui, text.ks_unavailable, .tone = CUI_TONE_DANGER);
                } else {
                    bool arm = kill_switch->enabled != 0;
                    if (cui_switch(ui, text.ks_arm, &arm,
                                   .description = text.ks_settings_description))
                        kill_switch->enabled = arm ? 1 : 0;
                    if (kill_switch->enabled) {
                        cui_input(ui, "kill-switch-expected",
                                  kill_switch->expected,
                                  sizeof kill_switch->expected,
                                  .label = text.ks_expected,
                                  .placeholder = "203.0.113.7");
                    }
                    bool allow_lan = kill_switch->allow_lan != 0;
                    (void)cui_switch(ui, text.ks_allow_lan, &allow_lan,
                                     .description = NULL);
                    kill_switch->allow_lan = allow_lan ? 1 : 0;
                    bool allow_ipv6 = kill_switch->allow_ipv6_tunnel != 0;
                    (void)cui_switch(ui, text.ks_allow_ipv6, &allow_ipv6,
                                     .description = NULL);
                    kill_switch->allow_ipv6_tunnel = allow_ipv6 ? 1 : 0;
                    cui_label(ui, text.ks_ifaces);
                    {
                        char iflines[MW_JSON_STR_MAX];
                        char *iface;

                        (void)snprintf(iflines, sizeof iflines, "%s",
                                       settings->interfaces);
                        iface = iflines;
                        if (!iface[0])
                            cui_secondary(ui, text.settings_no_interfaces);
                        while (iface && *iface) {
                            char *nl = strchr(iface, '\n');
                            char *space;

                            if (nl)
                                *nl = '\0';
                            space = strrchr(iface, ' ');
                            if (space) {
                                char label[64];
                                char name[MW_NFT_IFNAME_MAX];
                                int len;
                                bool protect;

                                *space = '\0';
                                len = snprintf(name, sizeof name, "%s", iface);
                                if (len > 0 && (size_t)len < sizeof name) {
                                    protect = !exempted(kill_switch, name);
                                    (void)snprintf(label, sizeof label,
                                                   text.ks_iface_format, name);
                                    if (cui_switch(ui, label, &protect,
                                                   .description = NULL))
                                        set_exempt(kill_switch, name,
                                                   !protect);
                                }
                            }
                            if (!nl)
                                break;
                            iface = nl + 1;
                        }
                    }
                    cui_secondary(ui, text.ks_ifaces_hint);
                    cui_number(ui, "kill-switch-auto-resume",
                               &kill_switch->auto_resume, 0,
                               MW_KS_AUTO_RESUME_MAX, .label = text.ks_auto_resume,
                               .step = 1, .suffix = "s");
                    cui_label(ui, text.ks_pins);
                    for (i = 0; i < MW_NFT_MAX_PINS; i++) {
                        char label[32];
                        char id[32];

                        (void)snprintf(label, sizeof label,
                                       text.ks_pin_format, i + 1);
                        (void)snprintf(id, sizeof id, "kill-switch-pin%d", i);
                        cui_input(ui, id, kill_switch->pins[i],
                                  sizeof kill_switch->pins[i], .label = label,
                                  .placeholder = "198.51.100.1:51820");
                        if (kill_switch->pins[i][0] &&
                            i >= (int)kill_switch->pin_count)
                            kill_switch->pin_count = i + 1;
                    }
                    if (cui_button(ui, text.ks_save,
                                   .variant = CUI_BUTTON_PRIMARY)) {
                        size_t count;

                        count = 0;
                        for (i = MW_NFT_MAX_PINS - 1; i >= 0; i--) {
                            if (kill_switch->pins[i][0]) {
                                count = (size_t)i + 1;
                                break;
                            }
                        }
                        kill_switch->pin_count = count;
                        int rc = write_kill_switch_settings(socket_path,
                                                            kill_switch);
                        kill_switch->notice = rc == 1 ? text.ks_saved :
                                              rc < 0 ? text.ks_invalid :
                                                       text.ks_unavailable;
                        kill_switch->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                             CUI_TONE_DANGER;
                        if (rc == 1)
                            (void)read_kill_switch_settings(socket_path,
                                                            kill_switch, 1);
                    }
                    if (kill_switch->notice)
                        cui_alert(ui, kill_switch->notice,
                                  .tone = kill_switch->notice_tone);
                }
            }

            cui_card(ui, .id = "dns-settings", .pad = 12, .gap = 8,
                     .width = CUI_FILL) {
                static const char *const modes[] = { "Plain", "DoH", "DoT" };
                cui_heading(ui, text.dns_settings, 3);
                cui_secondary(ui, text.dns_description);
                if (!dns->ok) {
                    cui_alert(ui, text.dns_unavailable, .tone = CUI_TONE_DANGER);
                } else {
                    bool on = dns->enabled != 0;
                    bool take = dns->takeover != 0;
                    int mode = dns->mode;

                    if (cui_switch(ui, text.dns_enable, &on,
                                   .description = NULL))
                        dns->enabled = on ? 1 : 0;
                    if (dns->enabled) {
                        (void)cui_segmented(ui, "dns-mode", modes, 3, &mode,
                                            .full_width = true);
                        dns->mode = mode;
                        cui_input(ui, "dns-listen", dns->listen,
                                  sizeof dns->listen, .label = text.dns_listen,
                                  .placeholder = "127.0.0.53:53");
                        if (dns->mode == 0)
                            cui_input(ui, "dns-upstream", dns->upstream,
                                      sizeof dns->upstream,
                                      .label = text.dns_upstream,
                                      .placeholder = "9.9.9.9:53");
                        else if (dns->mode == 1)
                            cui_input(ui, "dns-doh", dns->doh, sizeof dns->doh,
                                      .label = text.dns_doh,
                                      .placeholder = "https://");
                        else
                            cui_input(ui, "dns-dot", dns->dot, sizeof dns->dot,
                                      .label = text.dns_dot,
                                      .placeholder = "9.9.9.9:853");
                        if (cui_switch(ui, text.dns_takeover, &take,
                                       .description = NULL))
                            dns->takeover = take ? 1 : 0;
                    }
                    if (cui_button(ui, text.dns_save,
                                   .variant = CUI_BUTTON_PRIMARY)) {
                        int rc = write_dns_settings(socket_path, dns);

                        dns->notice = rc == 1 ? text.dns_saved :
                                      rc < 0 ? text.dns_invalid :
                                               text.dns_unavailable;
                        dns->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                     CUI_TONE_DANGER;
                        if (rc == 1)
                            (void)read_dns_settings(socket_path, dns, 1);
                    }
                    if (dns->notice)
                        cui_alert(ui, dns->notice, .tone = dns->notice_tone);
                }
            }

            cui_card(ui, .id = "geo-settings", .pad = 12, .gap = 8,
                     .width = CUI_FILL) {
                static const char *const modes[] = { "Off", "Online",
                                                     "Offline" };
                cui_heading(ui, text.geo_settings, 3);
                cui_secondary(ui, text.geo_description);
                if (!geo->ok) {
                    cui_alert(ui, text.geo_unavailable, .tone = CUI_TONE_DANGER);
                } else {
                    int mode = geo->mode;

                    (void)cui_segmented(ui, "geo-mode", modes, 3, &mode,
                                        .full_width = true);
                    geo->mode = mode;
                    if (geo->mode == 1)
                        cui_input(ui, "geo-url", geo->url, sizeof geo->url,
                                  .label = text.geo_url,
                                  .placeholder = "https://ipwho.is/{ip}");
                    else if (geo->mode == 2)
                        cui_input(ui, "geo-path", geo->path, sizeof geo->path,
                                  .label = text.geo_path,
                                  .placeholder = "/path/GeoLite2-City.mmdb");
                    if (cui_button(ui, text.geo_save,
                                   .variant = CUI_BUTTON_PRIMARY)) {
                        int rc = write_geo_settings(socket_path, geo);

                        geo->notice = rc == 1 ? text.geo_saved :
                                      rc < 0 ? text.geo_invalid :
                                               text.geo_unavailable;
                        geo->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                     CUI_TONE_DANGER;
                        if (rc == 1)
                            (void)read_geo_settings(socket_path, geo, 1);
                    }
                    if (geo->notice)
                        cui_alert(ui, geo->notice, .tone = geo->notice_tone);
                }
            }
        }
    }
}
