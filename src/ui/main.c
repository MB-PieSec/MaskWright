/* App shell: the CUI window, the tab bar, the one-second refresh and the
 * dispatch to the page modules. */
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipc.h>
#include <stdio.h>
#include <stdlib.h>

#include "daemon_client.h"
#include "ui.h"

int main(void)
{
    cui_app *app;
    dashboard_state dashboard = {0};
    char socket_path[128];
    double refresh_at = 0.0;
    int last_tab = 0;
    const char *demo = getenv("MW_UI_DEMO_STATE");

    if (mw_ipc_default_path(socket_path, sizeof socket_path) != MW_OK)
        return 1;
    if (demo && !demo_apply(&dashboard, demo)) {
        fprintf(stderr, "unknown MW_UI_DEMO_STATE: %s\n", demo);
        return 1;
    }
    if (demo)
        last_tab = dashboard.tab;
    app = cui_app_create(&(cui_app_desc){
        .title = MW_PRODUCT_NAME, .width = 480, .height = 560 });
    if (!app)
        return 1;

    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        double now = cui_time(ui);

        if (dashboard.tab != last_tab) {
            last_tab = dashboard.tab;
            dashboard.refresh_now = 1; /* load the new tab immediately */
        }

        if (dashboard.refresh_now || now >= refresh_at) {
            if (demo) {
                (void)demo_apply(&dashboard, demo);
            } else {
                dashboard.connected =
                    read_status(socket_path, &dashboard.status);
                dashboard.events_ok =
                    read_events(socket_path, dashboard.events,
                                sizeof dashboard.events);
                if (dashboard.tab == 2) {
                    dashboard.settings.ok =
                        read_settings(socket_path, &dashboard.settings,
                                      !dashboard.settings.loaded);
                    dashboard.kill_switch.ok = read_kill_switch_settings(
                        socket_path, &dashboard.kill_switch,
                        !dashboard.kill_switch.loaded);
                    dashboard.dns.ok =
                        read_dns_settings(socket_path, &dashboard.dns,
                                          !dashboard.dns.loaded);
                    dashboard.geo.ok =
                        read_geo_settings(socket_path, &dashboard.geo,
                                          !dashboard.geo.loaded);
                    if (dashboard.settings.ok)
                        dashboard.settings.loaded = 1;
                    if (dashboard.kill_switch.ok)
                        dashboard.kill_switch.loaded = 1;
                    if (dashboard.dns.ok)
                        dashboard.dns.loaded = 1;
                    if (dashboard.geo.ok)
                        dashboard.geo.loaded = 1;
                } else {
                    /* Reload the form next visit. */
                    dashboard.settings.loaded = 0;
                    dashboard.kill_switch.loaded = 0;
                    dashboard.dns.loaded = 0;
                    dashboard.geo.loaded = 0;
                }
                if (dashboard.tab == 3 && !dashboard.profiles.loaded) {
                    dashboard.profiles.ok =
                        read_profiles(socket_path, &dashboard.profiles);
                    dashboard.profiles.loaded = dashboard.profiles.ok;
                } else if (dashboard.tab != 3) {
                    dashboard.profiles.loaded = 0;
                }
            }
            dashboard.refresh_now = 0;
            refresh_at = now + 1.0;
        }

        const char *tabs[] = { text.dashboard, text.event_log,
                               text.settings, text.profiles };

        cui_tabs(ui, "main", tabs, 4, &dashboard.tab,
                 .variant = CUI_TABS_PILL);
        if (dashboard.tab == 0)
            draw_dashboard(ui, socket_path, &dashboard);
        else if (dashboard.tab == 1)
            draw_event_log(ui, &dashboard);
        else if (dashboard.tab == 2)
            draw_settings(ui, socket_path, &dashboard.settings,
                          &dashboard.kill_switch, &dashboard.dns,
                          &dashboard.geo);
        else
            draw_profiles(ui, socket_path, &dashboard.profiles);
        cui_request_wakeup(ui, 1.0f);
    }
    cui_app_destroy(app);
    return 0;
}
