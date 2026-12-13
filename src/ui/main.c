#include <cui/cui.h>
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipcheck.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/netmon.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MW_UI_MAX_EVENT_LINES 24
#define MW_UI_SETTINGS_REQUEST_MAX 2048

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
    const char *settings;
    const char *settings_description;
    const char *settings_interval;
    const char *settings_interval_hint;
    const char *settings_endpoints;
    const char *settings_endpoint_format;
    const char *settings_endpoints_hint;
    const char *settings_save;
    const char *settings_saved;
    const char *settings_invalid;
    const char *settings_unavailable;
    const char *settings_interfaces;
    const char *settings_interfaces_hint;
    const char *settings_no_interfaces;
    const char *iface_tunnel;
    const char *iface_physical;
    const char *iface_other;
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
    "Could not read the event log from the daemon.",
    "Settings",
    "Changes apply to the running daemon and are lost when it restarts.",
    "Check interval",
    "Seconds between fallback checks; network changes trigger a check sooner.",
    "IP check endpoints",
    "Endpoint %d",
    "No endpoint is contacted unless you list an https:// URL here. Empty rows are ignored.",
    "Apply",
    "Settings applied. They reset when the daemon restarts.",
    "Each endpoint must be an https:// URL without spaces or quotes.",
    "Could not read settings from the daemon.",
    "Interfaces",
    "The kill switch currently covers all interfaces; selecting individual ones is not implemented yet.",
    "No interfaces reported.",
    "Tunnel",
    "Physical",
    "Other"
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

/* Returns 1 when the daemon accepted the command, -1 when it rejected it, and
 * 0 when the daemon could not be reached or the reply was malformed. */
static int send_control(const char *socket_path, const char *request,
                        uint64_t expected_id)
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
    if (rc != MW_OK || !mw_json_uint(&reply, "id", &id) || id != expected_id ||
        !mw_json_uint(&reply, "ok", &ok))
        return 0;
    return ok == 1 ? 1 : -1;
}

typedef struct settings_state {
    char endpoints[MW_ENDPOINT_MAX][MW_ENDPOINT_URL_MAX];
    double interval;
    char interfaces[MW_JSON_STR_MAX];
    int ok;
    int loaded; /* the form was filled from this daemon instance */
    cui_tone notice_tone;
    const char *notice;
} settings_state;

/* load_form copies the editable settings; without it only the interface list
 * is refreshed, so typing in the form is not overwritten every second. */
static int read_settings(const char *socket_path, settings_state *settings,
                         int load_form)
{
    static const char request[] = "{\"id\":4,\"cmd\":\"settings\"}";
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    mw_json_obj parsed;
    uint64_t id, ok, interval = 0, count = 0, i;
    const char *value;
    mw_err rc;

    if (!settings)
        return 0;
    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, sizeof request - 1);
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, &parsed);
    mw_ipc_conn_close(conn);
    if (rc != MW_OK || !mw_json_uint(&parsed, "id", &id) || id != 4 ||
        !mw_json_uint(&parsed, "ok", &ok) || ok != 1)
        return 0;

    value = mw_json_str(&parsed, "interfaces");
    if (!value || snprintf(settings->interfaces, sizeof settings->interfaces,
                           "%s", value) < 0)
        return 0;

    if (!load_form)
        return 1;
    if (!mw_json_uint(&parsed, "interval", &interval) ||
        interval < MW_POLL_MIN_S || interval > MW_POLL_MAX_S ||
        !mw_json_uint(&parsed, "endpoint_count", &count) ||
        count > MW_ENDPOINT_MAX)
        return 0;
    settings->interval = (double)interval;
    for (i = 0; i < MW_ENDPOINT_MAX; i++) {
        const char *url = NULL;

        if (i < count) {
            char key[24];

            (void)snprintf(key, sizeof key, "endpoint%u", (unsigned)i);
            url = mw_json_str(&parsed, key);
            if (!url || strlen(url) >= MW_ENDPOINT_URL_MAX)
                return 0;
        }
        if (snprintf(settings->endpoints[i], sizeof settings->endpoints[i],
                     "%s", url ? url : "") < 0)
            return 0;
    }
    return 1;
}

static int save_settings(const char *socket_path,
                         const settings_state *settings)
{
    char request[MW_UI_SETTINGS_REQUEST_MAX];
    const char *urls[MW_ENDPOINT_MAX];
    size_t count = 0, used, i, j;
    int n;

    for (i = 0; i < MW_ENDPOINT_MAX; i++) {
        const char *url = settings->endpoints[i];
        size_t len = strlen(url);

        if (len == 0)
            continue;
        if (strncmp(url, "https://", 8) != 0 || len >= MW_ENDPOINT_URL_MAX)
            return -1;
        for (j = 0; j < len; j++) {
            unsigned char ch = (unsigned char)url[j];

            if (ch <= 0x20 || ch >= 0x7f || ch == '"' || ch == '\\')
                return -1;
        }
        urls[count++] = url;
    }

    n = snprintf(request, sizeof request,
                 "{\"id\":4,\"cmd\":\"set-settings\",\"interval\":%d,"
                 "\"endpoint_count\":%zu",
                 (int)settings->interval, count);
    if (n < 0 || (size_t)n >= sizeof request)
        return 0;
    used = (size_t)n;
    for (i = 0; i < count; i++) {
        n = snprintf(request + used, sizeof request - used,
                     ",\"endpoint%zu\":\"%s\"", i, urls[i]);
        if (n < 0 || (size_t)n >= sizeof request - used)
            return 0;
        used += (size_t)n;
    }
    if (used + 2 > sizeof request)
        return 0;
    request[used++] = '}';
    request[used] = '\0';
    return send_control(socket_path, request, 4);
}

typedef struct dashboard_state {
    mw_json_obj status;
    char events[MW_JSON_STR_MAX];
    settings_state settings;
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

static void draw_settings(cui_ctx *ui, const char *socket_path,
                          settings_state *settings)
{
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
        }
    }
}

int main(void)
{
    cui_app *app;
    dashboard_state dashboard = {0};
    char socket_path[128];
    double refresh_at = 0.0;
    int last_tab = 0;

    if (mw_ipc_default_path(socket_path, sizeof socket_path) != MW_OK)
        return 1;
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
            dashboard.connected = read_status(socket_path, &dashboard.status);
            dashboard.events_ok = read_events(socket_path, dashboard.events,
                                              sizeof dashboard.events);
            if (dashboard.tab == 2) {
                dashboard.settings.ok =
                    read_settings(socket_path, &dashboard.settings,
                                  !dashboard.settings.loaded);
                if (dashboard.settings.ok)
                    dashboard.settings.loaded = 1;
            } else {
                dashboard.settings.loaded = 0; /* reload the form next visit */
            }
            dashboard.refresh_now = 0;
            refresh_at = now + 1.0;
        }

        static const char *tabs[] = { text.dashboard, text.event_log,
                                      text.settings };

        cui_tabs(ui, "main", tabs, 3, &dashboard.tab,
                 .variant = CUI_TABS_PILL);
        if (dashboard.tab == 0)
            draw_dashboard(ui, socket_path, &dashboard);
        else if (dashboard.tab == 1)
            draw_event_log(ui, &dashboard);
        else
            draw_settings(ui, socket_path, &dashboard.settings);
        cui_request_wakeup(ui, 1.0f);
    }
    cui_app_destroy(app);
    return 0;
}
