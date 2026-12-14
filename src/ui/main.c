/* The frame loop: window, the one-second refresh, and the shell. Navigation
 * and the page registry live in shell.c. */
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipc.h>
#include <stdio.h>
#include <stdlib.h>

#include "daemon_client.h"
#include "shell.h"
#include "ui.h"

/* Applied once per change, not per frame: following the system theme asks the
 * desktop for its setting, which is not free. */
static void apply_appearance(cui_app *app, cui_ctx *ui,
                             const appearance_settings_state *look, int *theme,
                             int *accent, int *motion)
{
    if (!look->ok)
        return;
    if (look->theme != *theme) {
        *theme = look->theme;
        if (look->theme == 2) {
            cui_app_follow_system_theme(app, true);
        } else {
            cui_app_follow_system_theme(app, false);
            cui_set_theme(ui, look->theme == 0 ? CUI_THEME_LIGHT
                                              : CUI_THEME_DARK);
        }
    }
    if (look->accent != *accent) {
        *accent = look->accent;
        cui_set_accent(ui, (cui_accent)look->accent);
    }
    if (look->reduce_motion != *motion) {
        *motion = look->reduce_motion;
        cui_set_reduced_motion(ui, look->reduce_motion != 0);
    }
}

int main(void)
{
    cui_app *app;
    dashboard_state dashboard = {0};
    char socket_path[128];
    double refresh_at = 0.0;
    int last_tab = 0;
    const char *demo = getenv("MW_UI_DEMO_STATE");
    page pages[MW_PAGE_COUNT];
    int page_count = shell_pages(pages, MW_PAGE_COUNT);
    int applied_theme, applied_accent, applied_motion;

    if (mw_ipc_default_path(socket_path, sizeof socket_path) != MW_OK)
        return 1;
    if (demo && !demo_apply(&dashboard, demo)) {
        fprintf(stderr, "unknown MW_UI_DEMO_STATE: %s\n", demo);
        return 1;
    }
    if (demo)
        last_tab = dashboard.tab;
    /* Dark until the daemon says otherwise, so an unreachable daemon does not
     * change how the window looks. */
    if (!demo) {
        dashboard.appearance.theme = 1;
        (void)read_appearance_settings(socket_path, &dashboard.appearance, 1);
    }
    app = cui_app_create(&(cui_app_desc){
        .title = MW_PRODUCT_NAME, .width = 1100, .height = 720,
        .min_width = 900, .min_height = 600,
        .theme = dashboard.appearance.theme == 0 ? CUI_THEME_LIGHT
                                                 : CUI_THEME_DARK,
        .accent = (cui_accent)dashboard.appearance.accent,
        .follow_system_theme = dashboard.appearance.theme == 2 });
    if (!app)
        return 1;
    cui_set_reduced_motion(cui_app_ui(app),
                           dashboard.appearance.reduce_motion != 0);
    applied_theme = dashboard.appearance.theme;
    applied_accent = dashboard.appearance.accent;
    applied_motion = dashboard.appearance.reduce_motion;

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
                /* Read on every tab: the look is not owned by the page. */
                dashboard.appearance.ok = read_appearance_settings(
                    socket_path, &dashboard.appearance,
                    !dashboard.appearance.loaded);
                if (dashboard.appearance.ok)
                    dashboard.appearance.loaded = 1;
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
                    dashboard.appearance.loaded = 0;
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

        apply_appearance(app, ui, &dashboard.appearance, &applied_theme,
                         &applied_accent, &applied_motion);
        draw_content(ui, pages, page_count, socket_path, &dashboard);
        cui_request_wakeup(ui, 1.0f);
    }
    cui_app_destroy(app);
    return 0;
}
