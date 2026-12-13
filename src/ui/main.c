#include <cui/cui.h>
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MW_UI_MAX_EVENT_LINES 24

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
    const char *pause_button;
    const char *panic_button;
    const char *resume_button;
    const char *pause_title;
    const char *pause_description;
    const char *pause_confirm;
    const char *resume_title;
    const char *resume_description;
    const char *resume_confirm;
    const char *cancel;
    const char *paused_alert;
    const char *paused_description;
    const char *pause_remaining_format;
    const char *action_failed;
    const char *panic_alert;
    const char *panic_description;
    const char *resume_notice;
    const char *event_log;
    const char *event_log_description;
    const char *refresh;
    const char *no_events;
    const char *events_unavailable;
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
    "Not armed",
    "Pause for 5 minutes",
    "Panic: block traffic",
    "Resume protection",
    "Pause protection?",
    "Traffic will be allowed without kill-switch protection for five minutes.",
    "Pause 5 minutes",
    "Resume protection?",
    "Resuming may allow traffic on the current IP. Confirm you trust it.",
    "Resume",
    "Cancel",
    "Protection paused",
    "Traffic is not filtered during this user-requested pause.",
    "%llu seconds remain.",
    "The daemon rejected that action. Check its current status.",
    "Panic active — traffic is blocked.",
    "Panic is latched until you explicitly resume protection.",
    "Resume request accepted.",
    "Event log",
    "Newest daemon events from the local append-only log.",
    "Refresh",
    "No event entries available.",
    "Could not read the event log from the daemon."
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

static int read_events(const char *socket_path, char *events, size_t capacity)
{
    static const char request[] = "{\"id\":3,\"cmd\":\"events\"}";
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    mw_json_obj parsed;
    uint64_t id, ok;
    const char *text_value;
    mw_err rc;

    if (!events || capacity == 0)
        return 0;
    events[0] = '\0';
    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, sizeof request - 1);
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, &parsed);
    mw_ipc_conn_close(conn);
    if (rc != MW_OK || !mw_json_uint(&parsed, "id", &id) || id != 3 ||
        !mw_json_uint(&parsed, "ok", &ok) || ok != 1)
        return 0;
    text_value = mw_json_str(&parsed, "events");
    if (!text_value)
        return 0;
    if (snprintf(events, capacity, "%s", text_value) < 0)
        return 0;
    return 1;
}

static int send_control(const char *socket_path, const char *request)
{
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    mw_json_obj reply;
    uint64_t id, ok;
    mw_err rc;

    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, strlen(request));
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, &reply);
    mw_ipc_conn_close(conn);
    return rc == MW_OK && mw_json_uint(&reply, "id", &id) && id == 2 &&
           mw_json_uint(&reply, "ok", &ok) && ok == 1;
}

typedef struct dashboard_state {
    mw_json_obj status;
    char events[MW_JSON_STR_MAX];
    int connected;
    int events_ok;
    int tab;
    bool pause_dialog;
    bool resume_dialog;
    int refresh_now;
    cui_tone notice_tone;
    const char *notice;
} dashboard_state;

static void draw_dashboard(cui_ctx *ui, const char *socket_path,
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
                        int ok = send_control(socket_path, panic_request);

                        dashboard->notice = ok ? NULL : text.action_failed;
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
                int ok = send_control(socket_path, pause_request);

                dashboard->notice = ok ? NULL : text.action_failed;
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
                int ok = send_control(socket_path, resume_request);

                dashboard->notice = ok ? text.resume_notice :
                                         text.action_failed;
                dashboard->notice_tone = ok ? CUI_TONE_INFO :
                                              CUI_TONE_DANGER;
                dashboard->resume_dialog = 0;
                dashboard->refresh_now = 1;
            }
        }
    }
}

static void draw_event_log(cui_ctx *ui, dashboard_state *dashboard)
{
    char lines[MW_JSON_STR_MAX];
    char *line;
    size_t count = 0;

    (void)snprintf(lines, sizeof lines, "%s", dashboard->events);
    line = lines;

    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, text.event_log, 2);
        cui_secondary(ui, text.event_log_description);
        if (cui_button(ui, text.refresh, .variant = CUI_BUTTON_SECONDARY))
            dashboard->refresh_now = 1;

        if (!dashboard->events_ok) {
            cui_alert(ui, text.events_unavailable, .tone = CUI_TONE_DANGER);
        } else {
            cui_scroll(ui, .id = "events", .height = CUI_PX(360),
                       .width = CUI_FILL, .gap = 4, .fade_edges = true) {
                while (line && *line && count < MW_UI_MAX_EVENT_LINES) {
                    char *nl = strchr(line, '\n');

                    if (nl)
                        *nl = '\0';
                    if (line[0]) {
                        cui_secondary(ui, line);
                        count++;
                    }
                    if (!nl)
                        break;
                    line = nl + 1;
                }
                if (count == 0)
                    cui_secondary(ui, text.no_events);
            }
        }
    }
}

int main(void)
{
    cui_app *app;
    dashboard_state dashboard = {0};
    char socket_path[128];
    double refresh_at = 0.0;

    if (mw_ipc_default_path(socket_path, sizeof socket_path) != MW_OK)
        return 1;
    app = cui_app_create(&(cui_app_desc){
        .title = MW_PRODUCT_NAME, .width = 480, .height = 560 });
    if (!app)
        return 1;

    while (cui_app_frame(app)) {
        cui_ctx *ui = cui_app_ui(app);
        double now = cui_time(ui);

        if (dashboard.refresh_now || now >= refresh_at) {
            dashboard.connected = read_status(socket_path, &dashboard.status);
            dashboard.events_ok = read_events(socket_path, dashboard.events,
                                              sizeof dashboard.events);
            dashboard.refresh_now = 0;
            refresh_at = now + 1.0;
        }

        static const char *tabs[] = { text.dashboard, text.event_log };

        cui_tabs(ui, "main", tabs, 2, &dashboard.tab,
                 .variant = CUI_TABS_PILL);
        if (dashboard.tab == 0)
            draw_dashboard(ui, socket_path, &dashboard);
        else
            draw_event_log(ui, &dashboard);
        cui_request_wakeup(ui, 1.0f);
    }
    cui_app_destroy(app);
    return 0;
}
