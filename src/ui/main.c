#include <cui/cui.h>
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <stdint.h>
#include <string.h>

typedef struct ui_strings {
    const char *dashboard;
    const char *daemon_connected;
    const char *daemon_status_description;
    const char *daemon_unreachable;
    const char *daemon_unreachable_description;
    const char *current_ip;
    const char *ip_unknown;
    const char *location;
    const char *tunnel;
    const char *tunnel_yes;
    const char *tunnel_no;
    const char *kill_switch;
    const char *kill_switch_not_armed;
} ui_strings;

static const ui_strings text = {
    "Dashboard",
    "Daemon connected",
    "Protection state is shown below; daemon connectivity alone is not protection.",
    "DAEMON UNREACHABLE",
    "Protection status is unavailable. Check that the daemon is running.",
    "Current public IP",
    "Unknown — no endpoint configured or no answer yet",
    "Approximate location",
    "Tunnel",
    "Yes",
    "No",
    "Kill switch",
    "Not armed"
};

static int read_status(const char *socket_path, mw_json_obj *status)
{
    static const char request[] = "{\"id\":1,\"cmd\":\"status\"}";
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    mw_json_obj parsed;
    uint64_t id, ok, pid;
    const char *state, *version;
    mw_err rc;

    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, sizeof request - 1);
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, &parsed);
    mw_ipc_conn_close(conn);
    if (rc != MW_OK || !mw_json_uint(&parsed, "id", &id) || id != 1 ||
        !mw_json_uint(&parsed, "ok", &ok) || ok != 1 ||
        !mw_json_uint(&parsed, "pid", &pid) || pid == 0)
        return 0;

    state = mw_json_str(&parsed, "status");
    version = mw_json_str(&parsed, "version");
    if (!state || strcmp(state, "running") != 0 || !version || !version[0])
        return 0;
    *status = parsed;
    return 1;
}

static void draw_dashboard(cui_ctx *ui, int connected,
                           const mw_json_obj *status)
{
    const char *ip;
    const char *country;
    const char *region;
    const char *city;
    const char *killswitch;
    uint64_t tunnel;

    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, MW_PRODUCT_NAME, 1);
        cui_label(ui, text.dashboard);
        if (!connected) {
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

            cui_label(ui, text.kill_switch);
            killswitch = mw_json_str(status, "killswitch");
            if (killswitch && killswitch[0])
                cui_badge(ui, killswitch,
                          .tone = strcmp(killswitch, "armed-ok") == 0
                                      ? CUI_TONE_SUCCESS
                                      : CUI_TONE_DANGER,
                          .dot = true);
            else
                cui_badge(ui, text.kill_switch_not_armed,
                          .tone = CUI_TONE_DANGER, .dot = true);
        }
    }
}

int main(void)
{
    cui_app *app;
    mw_json_obj status = {0};
    char socket_path[128];
    int connected = 0;
    double refresh_at = 0.0;

    if (mw_ipc_default_path(socket_path, sizeof socket_path) != MW_OK)
        return 1;
    app = cui_app_create(&(cui_app_desc){
        .title = MW_PRODUCT_NAME, .width = 480, .height = 420 });
    if (!app)
        return 1;

    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        double now = cui_time(ui);

        if (now >= refresh_at) {
            connected = read_status(socket_path, &status);
            refresh_at = now + 1.0;
        }
        draw_dashboard(ui, connected, &status);
        cui_request_wakeup(ui, 1.0f);
    }
    cui_app_destroy(app);
    return 0;
}
