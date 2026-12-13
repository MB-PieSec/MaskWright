#include <cui/cui.h>
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/geo.h>
#include <mw/ipcheck.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/netmon.h>
#include <mw/nft_rules.h>
#include <mw/killswitch.h>
#include <mw/profile.h>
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
    const char *settings_endpoint_defaults;
    const char *settings_endpoint_filled;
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
    const char *ks_settings;
    const char *ks_settings_description;
    const char *ks_arm;
    const char *ks_expected;
    const char *ks_allow_lan;
    const char *ks_allow_ipv6;
    const char *ks_ifaces;
    const char *ks_iface_format;
    const char *ks_ifaces_hint;
    const char *ks_auto_resume;
    const char *ks_pins;
    const char *ks_pin_format;
    const char *ks_save;
    const char *ks_saved;
    const char *ks_invalid;
    const char *ks_unavailable;
    const char *profiles;
    const char *profiles_description;
    const char *profiles_empty;
    const char *profiles_add;
    const char *profiles_remove;
    const char *profiles_save;
    const char *profiles_saved;
    const char *profiles_invalid;
    const char *profiles_unavailable;
    const char *profile_name;
    const char *profile_expect_ip;
    const char *profile_country;
    const char *profile_tz_mode;
    const char *profile_tz;
    const char *profile_locale;
    const char *tz_follow_ip;
    const char *tz_system;
    const char *tz_custom;
    const char *dns_settings;
    const char *dns_description;
    const char *dns_unavailable;
    const char *dns_enable;
    const char *dns_takeover;
    const char *dns_listen;
    const char *dns_upstream;
    const char *dns_doh;
    const char *dns_dot;
    const char *dns_mode_plain;
    const char *dns_mode_doh;
    const char *dns_mode_dot;
    const char *dns_save;
    const char *dns_saved;
    const char *dns_invalid;
    const char *geo_settings;
    const char *geo_description;
    const char *geo_unavailable;
    const char *geo_mode_off;
    const char *geo_mode_online;
    const char *geo_mode_offline;
    const char *geo_url;
    const char *geo_path;
    const char *geo_save;
    const char *geo_saved;
    const char *geo_invalid;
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
    "Fill with suggested endpoints",
    "Suggested endpoints filled in. Apply to start using them.",
    "Apply",
    "Settings applied. They reset when the daemon restarts.",
    "Each endpoint must be an https:// URL without spaces or quotes.",
    "Could not read settings from the daemon.",
    "Interfaces",
    "Protection is switched per interface in the kill switch card below.",
    "No interfaces reported.",
    "Tunnel",
    "Physical",
    "Other",
    "Kill switch settings",
    "Arming installs a blocked or fail-closed state until the expected IP is confirmed.",
    "Arm kill switch",
    "Expected IP",
    "Allow LAN traffic",
    "Allow IPv6 through tunnel names",
    "Interfaces the kill switch protects",
    "Protect %s",
    "Unchecking an interface exempts it from the kill switch while it blocks. Only do that when you know what leaves through it: exempt traffic can leak your real IP.",
    "Auto-resume seconds (0 disables)",
    "Pinned VPN endpoints",
    "Pinned endpoint %d",
    "Apply kill-switch settings",
    "Kill-switch settings applied.",
    "Check the expected IP, pinned IP:port values, and the 0-86400 auto-resume range.",
    "Could not read or change kill-switch settings.",
    "Profiles",
    "What you want to look like per set of sites: an expected IP and region, a timezone and a locale. Stored now, enforced once the timezone and browser tasks land.",
    "No profiles yet. Add one to get started.",
    "Add profile",
    "Delete",
    "Apply",
    "Profiles saved. They are stored but not enforced yet.",
    "Check the fields: names must be unique, country is two letters like DE, and a custom timezone needs an IANA id.",
    "Could not read profiles from the daemon.",
    "Name",
    "Expected IP (empty follows the current IP)",
    "Country (empty for any)",
    "Timezone",
    "IANA timezone id",
    "Locale",
    "Follow the current IP",
    "Keep the system timezone",
    "Custom timezone",
    "DNS settings",
    "Run the local resolver that DNS leak rules and the block ruleset expect, and optionally point the system at it. The takeover needs root and a listener on port 53.",
    "Could not read or change DNS settings.",
    "Enable the local DNS forwarder",
    "Point the system DNS at the forwarder",
    "Listen address (ADDR:PORT; port 53 for the takeover)",
    "Upstream DNS server (ADDR:PORT)",
    "DNS over HTTPS URL",
    "DNS over TLS server (HOST:PORT)",
    "Plain",
    "DoH",
    "DoT",
    "Apply DNS settings",
    "DNS settings applied.",
    "Check the listen address, the upstream, and that DoH is an https:// URL.",
    "Location source",
    "Where the app learns the region, city and timezone for the current IP. Off contacts nothing; online calls your HTTPS template; the offline database is a GeoLite2 file you supply and is never bundled.",
    "Could not read or change the location source.",
    "Off",
    "Online",
    "Offline database",
    "Online URL template (https://, with {ip})",
    "Offline database path (GeoLite2-City .mmdb)",
    "Apply location source",
    "Location source applied.",
    "Check the fields: the online URL must be https:// and contain {ip}, and the database path must exist."
};

/* Sends one request over a fresh connection and parses the reply. Returns 1
 * when the daemon said ok, -1 when it rejected the command, and 0 when it could
 * not be reached or the reply was malformed. */
static int call_daemon(const char *socket_path, const char *request,
                       uint64_t expected_id, mw_json_obj *reply)
{
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    uint64_t id, ok;
    mw_err rc;

    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, strlen(request));
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, reply);
    mw_ipc_conn_close(conn);
    if (rc != MW_OK || !mw_json_uint(reply, "id", &id) || id != expected_id ||
        !mw_json_uint(reply, "ok", &ok))
        return 0;
    return ok == 1 ? 1 : -1;
}

static int read_status(const char *socket_path, mw_json_obj *status)
{
    static const char request[] = "{\"id\":1,\"cmd\":\"status\"}";
    uint64_t pid;
    const char *state, *version;

    if (call_daemon(socket_path, request, 1, status) != 1 ||
        !mw_json_uint(status, "pid", &pid) || pid == 0)
        return 0;

    state = mw_json_str(status, "status");
    version = mw_json_str(status, "version");
    if (!state || strcmp(state, "running") != 0 || !version || !version[0])
        return 0;
    return 1;
}

static int read_events(const char *socket_path, char *events, size_t capacity)
{
    static const char request[] = "{\"id\":3,\"cmd\":\"events\"}";
    mw_json_obj parsed;
    const char *value;

    if (!events || capacity == 0)
        return 0;
    events[0] = '\0';
    if (call_daemon(socket_path, request, 3, &parsed) != 1)
        return 0;
    value = mw_json_str(&parsed, "events");
    if (!value)
        return 0;
    return snprintf(events, capacity, "%s", value) >= 0;
}

/* Returns 1 when the daemon accepted the command, -1 when it rejected it, and
 * 0 when the daemon could not be reached or the reply was malformed. */
static int send_control(const char *socket_path, const char *request,
                        uint64_t expected_id)
{
    mw_json_obj reply;

    return call_daemon(socket_path, request, expected_id, &reply);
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
    mw_json_obj parsed;
    uint64_t interval = 0, count = 0, i;
    const char *value;

    if (!settings)
        return 0;
    if (call_daemon(socket_path, request, 4, &parsed) != 1)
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

typedef struct kill_switch_settings_state {
    int ok;
    int loaded;
    int enabled;
    char expected[64];
    char pins[MW_NFT_MAX_PINS][64];
    size_t pin_count;
    int allow_lan;
    int allow_ipv6_tunnel;
    char exempt[MW_NFT_MAX_EXEMPT][MW_NFT_IFNAME_MAX];
    size_t exempt_count;
    double auto_resume;
    cui_tone notice_tone;
    const char *notice;
} kill_switch_settings_state;

static int exempted(const kill_switch_settings_state *settings,
                    const char *name)
{
    size_t i;

    for (i = 0; i < settings->exempt_count; i++) {
        if (strcmp(settings->exempt[i], name) == 0)
            return 1;
    }
    return 0;
}

static void set_exempt(kill_switch_settings_state *settings, const char *name,
                       int exempt)
{
    size_t i;

    for (i = 0; i < settings->exempt_count; i++) {
        if (strcmp(settings->exempt[i], name) != 0)
            continue;
        if (!exempt) {
            settings->exempt_count--;
            memcpy(settings->exempt[i], settings->exempt[settings->exempt_count],
                   MW_NFT_IFNAME_MAX);
            settings->exempt[settings->exempt_count][0] = '\0';
        }
        return;
    }
    if (exempt && settings->exempt_count < MW_NFT_MAX_EXEMPT) {
        (void)snprintf(settings->exempt[settings->exempt_count],
                       MW_NFT_IFNAME_MAX, "%s", name);
        settings->exempt_count++;
    }
}

static int read_kill_switch_settings(const char *socket_path,
                                     kill_switch_settings_state *settings,
                                     int load_form)
{
    static const char request[] =
        "{\"id\":6,\"cmd\":\"kill-switch-settings\"}";
    mw_json_obj parsed;
    uint64_t enabled, allow_lan, allow_ipv6, count, auto_resume, i;
    uint64_t exempt_count;
    const char *value;

    if (!settings)
        return 0;
    if (call_daemon(socket_path, request, 6, &parsed) != 1)
        return 0;
    if (!mw_json_uint(&parsed, "enabled", &enabled) || enabled > 1 ||
        !mw_json_uint(&parsed, "allow_lan", &allow_lan) || allow_lan > 1 ||
        !mw_json_uint(&parsed, "allow_ipv6_tunnel", &allow_ipv6) ||
        allow_ipv6 > 1 || !mw_json_uint(&parsed, "pin_count", &count) ||
        count > MW_NFT_MAX_PINS ||
        !mw_json_uint(&parsed, "exempt_count", &exempt_count) ||
        exempt_count > MW_NFT_MAX_EXEMPT ||
        !mw_json_uint(&parsed, "auto_resume", &auto_resume) ||
        auto_resume > MW_KS_AUTO_RESUME_MAX)
        return 0;
    settings->ok = 1;
    if (!load_form)
        return 1;
    settings->enabled = (int)enabled;
    settings->allow_lan = (int)allow_lan;
    settings->allow_ipv6_tunnel = (int)allow_ipv6;
    settings->pin_count = (size_t)count;
    settings->auto_resume = (double)auto_resume;
    value = mw_json_str(&parsed, "expected");
    if (!value)
        return 0;
    if (snprintf(settings->expected, sizeof settings->expected, "%s", value) < 0)
        return 0;
    for (i = 0; i < MW_NFT_MAX_PINS; i++) {
        char key[16];

        settings->pins[i][0] = '\0';
        if (i < count) {
            (void)snprintf(key, sizeof key, "pin%llu", (unsigned long long)i);
            value = mw_json_str(&parsed, key);
            if (!value)
                return 0;
            if (snprintf(settings->pins[i], sizeof settings->pins[i], "%s", value) < 0)
                return 0;
        }
    }
    settings->exempt_count = (size_t)exempt_count;
    for (i = 0; i < MW_NFT_MAX_EXEMPT; i++) {
        char key[16];

        settings->exempt[i][0] = '\0';
        if (i < exempt_count) {
            (void)snprintf(key, sizeof key, "exempt%llu",
                           (unsigned long long)i);
            value = mw_json_str(&parsed, key);
            if (!value || !mw_nft_ifname_valid(value))
                return 0;
            if (snprintf(settings->exempt[i], sizeof settings->exempt[i],
                         "%s", value) < 0)
                return 0;
        }
    }
    return 1;
}

static int write_kill_switch_settings(const char *socket_path,
                                      const kill_switch_settings_state *settings)
{
    char request[1024];
    size_t used;
    size_t i;
    int n;

    if (settings->enabled) {
        mw_public_ip ip;
        if (mw_ip_parse(settings->expected, strlen(settings->expected), &ip) != MW_OK)
            return -1;
    }
    for (i = 0; i < settings->pin_count; i++) {
        mw_nft_pin pin;
        if (mw_nft_pin_parse(settings->pins[i], &pin) != MW_OK)
            return -1;
    }
    for (i = 0; i < settings->exempt_count; i++) {
        if (!mw_nft_ifname_valid(settings->exempt[i]))
            return -1;
    }

    n = snprintf(request, sizeof request,
                 "{\"id\":6,\"cmd\":\"set-kill-switch\","
                 "\"enabled\":%d,\"expected\":\"%s\","
                 "\"allow_lan\":%d,\"allow_ipv6_tunnel\":%d,"
                 "\"pin_count\":%zu,\"exempt_count\":%zu,\"auto_resume\":%d",
                 settings->enabled, settings->enabled ? settings->expected : "",
                 settings->allow_lan, settings->allow_ipv6_tunnel,
                 settings->pin_count, settings->exempt_count,
                 (int)settings->auto_resume);
    if (n < 0 || (size_t)n >= sizeof request)
        return 0;
    used = (size_t)n;
    for (i = 0; i < settings->pin_count; i++) {
        n = snprintf(request + used, sizeof request - used,
                     ",\"pin%zu\":\"%s\"", i, settings->pins[i]);
        if (n < 0 || (size_t)n >= sizeof request - used)
            return 0;
        used += (size_t)n;
    }
    for (i = 0; i < settings->exempt_count; i++) {
        n = snprintf(request + used, sizeof request - used,
                     ",\"exempt%zu\":\"%s\"", i, settings->exempt[i]);
        if (n < 0 || (size_t)n >= sizeof request - used)
            return 0;
        used += (size_t)n;
    }
    if (used + 2 > sizeof request)
        return 0;
    request[used++] = '}';
    request[used] = '\0';
    return send_control(socket_path, request, 6);
}

typedef struct dns_settings_state {
    int ok;
    int loaded;
    int enabled;
    int mode;     /* 0 plain, 1 DoH, 2 DoT */
    int takeover;
    char listen[64];
    char upstream[256];
    char doh[MW_ENDPOINT_URL_MAX];
    char dot[256];
    cui_tone notice_tone;
    const char *notice;
} dns_settings_state;

static int read_dns_settings(const char *socket_path, dns_settings_state *s,
                             int load_form)
{
    static const char request[] = "{\"id\":7,\"cmd\":\"dns-settings\"}";
    mw_json_obj parsed;
    uint64_t enabled, mode, listening, takeover;
    const char *value;

    if (!s)
        return 0;
    if (call_daemon(socket_path, request, 7, &parsed) != 1)
        return 0;
    if (!mw_json_uint(&parsed, "enabled", &enabled) || enabled > 1 ||
        !mw_json_uint(&parsed, "mode", &mode) || mode > 2 ||
        !mw_json_uint(&parsed, "listening", &listening) || listening > 1 ||
        !mw_json_uint(&parsed, "takeover", &takeover) || takeover > 1)
        return 0;
    s->ok = 1;
    if (!load_form)
        return 1;
    s->enabled = (int)enabled;
    s->mode = (int)mode;
    s->takeover = (int)takeover;
    value = mw_json_str(&parsed, "listen");
    if (!value || snprintf(s->listen, sizeof s->listen, "%s", value) < 0)
        return 0;
    value = mw_json_str(&parsed, "upstream");
    if (!value || snprintf(s->upstream, sizeof s->upstream, "%s", value) < 0)
        return 0;
    value = mw_json_str(&parsed, "doh");
    if (!value || snprintf(s->doh, sizeof s->doh, "%s", value) < 0)
        return 0;
    value = mw_json_str(&parsed, "dot");
    if (!value || snprintf(s->dot, sizeof s->dot, "%s", value) < 0)
        return 0;
    return 1;
}

static int write_dns_settings(const char *socket_path,
                              const dns_settings_state *s)
{
    char request[1200];
    int n;

    /* The daemon validates too; this only keeps JSON metacharacters out. */
    if (strchr(s->listen, '"') || strchr(s->upstream, '"') ||
        strchr(s->doh, '"') || strchr(s->dot, '"'))
        return -1;
    n = snprintf(request, sizeof request,
                 "{\"id\":7,\"cmd\":\"set-dns\",\"enabled\":%d,\"mode\":%d,"
                 "\"takeover\":%d,\"listen\":\"%s\",\"upstream\":\"%s\","
                 "\"doh\":\"%s\",\"dot\":\"%s\"}",
                 s->enabled, s->mode, s->takeover, s->listen, s->upstream,
                 s->doh, s->dot);
    if (n < 0 || (size_t)n >= sizeof request)
        return 0;
    return send_control(socket_path, request, 7);
}

typedef struct geo_settings_state {
    int ok;
    int loaded;
    int mode; /* 0 off, 1 online, 2 offline */
    char url[MW_GEO_URL_MAX];
    char path[MW_GEO_PATH_MAX];
    cui_tone notice_tone;
    const char *notice;
} geo_settings_state;

static int read_geo_settings(const char *socket_path, geo_settings_state *s,
                             int load_form)
{
    static const char request[] = "{\"id\":8,\"cmd\":\"geo-settings\"}";
    mw_json_obj parsed;
    uint64_t mode;
    const char *value;

    if (!s)
        return 0;
    if (call_daemon(socket_path, request, 8, &parsed) != 1)
        return 0;
    if (!mw_json_uint(&parsed, "mode", &mode) || mode > 2)
        return 0;
    s->ok = 1;
    if (!load_form)
        return 1;
    s->mode = (int)mode;
    value = mw_json_str(&parsed, "url");
    if (!value || snprintf(s->url, sizeof s->url, "%s", value) < 0)
        return 0;
    value = mw_json_str(&parsed, "path");
    if (!value || snprintf(s->path, sizeof s->path, "%s", value) < 0)
        return 0;
    return 1;
}

static int write_geo_settings(const char *socket_path,
                              const geo_settings_state *s)
{
    char request[1400];
    int n;

    /* The daemon validates too; this only keeps JSON metacharacters out. */
    if (strchr(s->url, '"') || strchr(s->path, '"') ||
        strchr(s->url, '\\') || strchr(s->path, '\\'))
        return -1;
    n = snprintf(request, sizeof request,
                 "{\"id\":8,\"cmd\":\"set-geo\",\"mode\":%d,"
                 "\"url\":\"%s\",\"path\":\"%s\"}",
                 s->mode, s->url, s->path);
    if (n < 0 || (size_t)n >= sizeof request)
        return 0;
    return send_control(socket_path, request, 8);
}

typedef struct profiles_state {
    mw_profile_set set;
    int ok;
    int loaded; /* the form was filled from this daemon instance */
    cui_tone notice_tone;
    const char *notice;
} profiles_state;

static int read_profiles(const char *socket_path, profiles_state *profiles)
{
    static const char request[] = "{\"id\":5,\"cmd\":\"profiles\"}";
    mw_json_obj parsed;
    const char *value;

    if (!profiles)
        return 0;
    if (call_daemon(socket_path, request, 5, &parsed) != 1)
        return 0;
    value = mw_json_str(&parsed, "profiles");
    if (!value)
        return 0;
    return mw_profiles_parse(&profiles->set, value, strlen(value)) == MW_OK;
}

/* Sends the whole set. Returns -1 when a field is invalid locally, 0 when the
 * daemon could not be reached, and 1 when it accepted the set. */
static int write_profiles(const char *socket_path, const mw_profile_set *set)
{
    char blob[MW_PROFILE_TEXT_MAX];
    char escaped[MW_PROFILE_TEXT_MAX * 2];
    char request[MW_PROFILE_TEXT_MAX * 2 + 64];
    size_t used = 0;
    size_t i, j = 0;
    int n;

    if (mw_profiles_format(set, blob, sizeof blob, &used) != MW_OK)
        return -1;
    /* Fields cannot contain JSON metacharacters (the format rejects them), so
     * only the line breaks of the text itself need escaping. */
    for (i = 0; i < used; i++) {
        if (blob[i] == '\n') {
            escaped[j++] = '\\';
            escaped[j++] = 'n';
        } else {
            escaped[j++] = blob[i];
        }
    }
    escaped[j] = '\0';

    n = snprintf(request, sizeof request,
                 "{\"id\":5,\"cmd\":\"set-profiles\",\"profiles\":\"%s\"}",
                 escaped);
    if (n < 0 || (size_t)n >= sizeof request)
        return 0;
    return send_control(socket_path, request, 5);
}

typedef struct dashboard_state {
    mw_json_obj status;
    char events[MW_JSON_STR_MAX];
    settings_state settings;
    kill_switch_settings_state kill_switch;
    dns_settings_state dns;
    geo_settings_state geo;
    profiles_state profiles;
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
                          settings_state *settings,
                          kill_switch_settings_state *kill_switch,
                          dns_settings_state *dns, geo_settings_state *geo)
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

static void profiles_add(profiles_state *profiles)
{
    mw_profile *p;
    unsigned n = 1;
    int i;

    if (profiles->set.count >= MW_PROFILE_MAX)
        return;
    p = &profiles->set.items[profiles->set.count];
    memset(p, 0, sizeof *p);
    /* A fresh row gets a unique name so it stays valid without editing. */
    for (;;) {
        (void)snprintf(p->name, sizeof p->name, "profile%u", n);
        for (i = 0; i < (int)profiles->set.count; i++) {
            if (strcmp(profiles->set.items[i].name, p->name) == 0)
                break;
        }
        if (i == (int)profiles->set.count)
            break;
        n++;
    }
    p->tz_mode = MW_TZ_FOLLOW_IP;
    profiles->set.count++;
}

static void profiles_remove(profiles_state *profiles, size_t index)
{
    size_t i;

    if (index >= profiles->set.count)
        return;
    for (i = index; i + 1 < profiles->set.count; i++)
        profiles->set.items[i] = profiles->set.items[i + 1];
    profiles->set.count--;
}

static void draw_profiles(cui_ctx *ui, const char *socket_path,
                          profiles_state *profiles)
{
    const char *tz_items[] = { text.tz_follow_ip, text.tz_system,
                               text.tz_custom };
    size_t delete_at = SIZE_MAX; /* SIZE_MAX means "none" */
    size_t i;

    cui_scroll(ui, .id = "profiles", .height = CUI_PX(480),
               .width = CUI_FILL) {
        cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
            cui_heading(ui, text.profiles, 2);
            cui_secondary(ui, text.profiles_description);

            if (!profiles->ok) {
                cui_alert(ui, text.profiles_unavailable,
                          .tone = CUI_TONE_DANGER);
            } else {
                /* The actions sit at the top: a long list pushes a trailing
                 * button out of the scroll view. */
                bool can_add = profiles->set.count < MW_PROFILE_MAX;

                cui_row(ui, .gap = 8, .width = CUI_FILL) {
                    if (cui_button(ui, text.profiles_save,
                                   .variant = CUI_BUTTON_PRIMARY)) {
                        int rc = write_profiles(socket_path, &profiles->set);

                        profiles->notice = rc == 1 ? text.profiles_saved :
                                           rc < 0 ? text.profiles_invalid :
                                                    text.profiles_unavailable;
                        profiles->notice_tone = rc == 1 ? CUI_TONE_INFO :
                                                          CUI_TONE_DANGER;
                        if (rc == 1)
                            (void)read_profiles(socket_path, profiles);
                    }
                    if (can_add &&
                        cui_button(ui, text.profiles_add,
                                   .variant = CUI_BUTTON_SECONDARY))
                        profiles_add(profiles);
                }
                if (profiles->notice)
                    cui_alert(ui, profiles->notice,
                              .tone = profiles->notice_tone);

                if (profiles->set.count == 0)
                    cui_secondary(ui, text.profiles_empty);

                for (i = 0; i < profiles->set.count; i++) {
                    mw_profile *p = &profiles->set.items[i];
                    char card[16];
                    char id[32];
                    int mode = (int)p->tz_mode;

                    (void)snprintf(card, sizeof card, "p%u", (unsigned)i);
                    cui_card(ui, .id = card, .pad = 12, .gap = 8,
                             .width = CUI_FILL) {
                        (void)snprintf(id, sizeof id, "p%u_name", (unsigned)i);
                        cui_input(ui, id, p->name, sizeof p->name,
                                  .label = text.profile_name);
                        (void)snprintf(id, sizeof id, "p%u_ip", (unsigned)i);
                        cui_input(ui, id, p->expect_ip, sizeof p->expect_ip,
                                  .label = text.profile_expect_ip,
                                  .placeholder = "203.0.113.7");
                        (void)snprintf(id, sizeof id, "p%u_cc", (unsigned)i);
                        cui_input(ui, id, p->country, sizeof p->country,
                                  .label = text.profile_country,
                                  .placeholder = "DE");
                        (void)snprintf(id, sizeof id, "p%u_mode", (unsigned)i);
                        if (cui_select(ui, id, tz_items, 3, &mode,
                                       .label = text.profile_tz_mode))
                            p->tz_mode = (mw_tz_mode)mode;
                        if (p->tz_mode == MW_TZ_CUSTOM) {
                            (void)snprintf(id, sizeof id, "p%u_tz",
                                           (unsigned)i);
                            cui_input(ui, id, p->tz, sizeof p->tz,
                                      .label = text.profile_tz,
                                      .placeholder = "Europe/Berlin");
                        }
                        (void)snprintf(id, sizeof id, "p%u_locale",
                                       (unsigned)i);
                        cui_input(ui, id, p->locale, sizeof p->locale,
                                  .label = text.profile_locale,
                                  .placeholder = "en_US.UTF-8");
                        (void)snprintf(id, sizeof id, "%s###p%u",
                                       text.profiles_remove, (unsigned)i);
                        if (cui_button(ui, id,
                                       .variant = CUI_BUTTON_SECONDARY))
                            delete_at = i;
                    }
                }
            }
        }
    }

    /* Outside the CUI blocks: removing mid-frame would shift the widget ids. */
    if (delete_at != SIZE_MAX)
        profiles_remove(profiles, delete_at);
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
                dashboard.kill_switch.ok =
                    read_kill_switch_settings(socket_path, &dashboard.kill_switch,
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
                dashboard.settings.loaded = 0; /* reload the form next visit */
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
            dashboard.refresh_now = 0;
            refresh_at = now + 1.0;
        }

        static const char *tabs[] = { text.dashboard, text.event_log,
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
