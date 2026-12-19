/* Windows application window (M12.1, extended in M12.3): shows whether the
 * service is reachable over the named pipe and exposes the system timezone
 * controls (current/original zone, set, restore). It talks to the service
 * (steadipie-win-svc) only; it never runs privileged itself. The full
 * framed application remains Linux-only until the remaining Windows
 * backends land. */
#include <cui/cui_app.h>
#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/tz.h>
#include <mw/version.h>
#include <stdio.h>
#include <string.h>

typedef struct win_state {
    int need_refresh;
    int reachable;
    int tz_ok;
    int changed;
    int readable;
    char version[32];
    char original[MW_TZ_ID_MAX];
    char applied[MW_TZ_ID_MAX];
    char current[MW_TZ_ID_MAX];
    char zone[MW_TZ_ID_MAX + 32];
    const char *notice;
    int notice_bad;
} win_state;

/* One short IPC request/response. Returns 1 when the service answered ok,
 * -1 when it refused (ok 0), 0 when it could not be reached or understood. */
static int call_service(const char *path, const char *request, uint64_t id,
                        mw_json_obj *out)
{
    mw_ipc_conn *conn = NULL;
    const void *body = NULL;
    size_t len = 0;
    uint64_t got_id = 0, ok = 0;
    mw_err parse_rc = MW_ERR_IO;
    mw_err rc;

    if (mw_ipc_client_connect(path, &conn) != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, strlen(request));
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK && body)
        parse_rc = mw_json_parse(body, len, out);
    mw_ipc_conn_close(conn); /* mw_json_parse copied keys/strings into out */
    if (parse_rc != MW_OK)
        return 0;
    if (!mw_json_uint(out, "id", &got_id) || got_id != id)
        return 0;
    if (!mw_json_uint(out, "ok", &ok))
        return 0;
    return ok == 1 ? 1 : -1;
}

static void copy_str(char *dst, size_t cap, const mw_json_obj *obj,
                     const char *key)
{
    const char *v = mw_json_str(obj, key);

    if (!v)
        v = "";
    (void)snprintf(dst, cap, "%s", v);
}

static void refresh(win_state *s, const char *path)
{
    mw_json_obj parsed;
    uint64_t readable, changed;
    int rc = call_service(path, "{\"id\":1,\"cmd\":\"status\"}", 1, &parsed);

    s->reachable = rc == 1;
    s->tz_ok = 0;
    s->changed = 0;
    s->readable = 0;
    if (rc == 1)
        copy_str(s->version, sizeof s->version, &parsed, "version");
    if (rc != 1)
        return;
    rc = call_service(path, "{\"id\":22,\"cmd\":\"tz-status\"}", 22, &parsed);
    if (rc != 1 ||
        !mw_json_uint(&parsed, "readable", &readable) || readable > 1 ||
        !mw_json_uint(&parsed, "changed", &changed) || changed > 1)
        return;
    s->tz_ok = 1;
    s->readable = (int)readable;
    s->changed = (int)changed;
    copy_str(s->original, sizeof s->original, &parsed, "original");
    copy_str(s->applied, sizeof s->applied, &parsed, "applied");
    copy_str(s->current, sizeof s->current, &parsed, "current");
}

static void frame(cui_ctx *ui, void *user)
{
    win_state *s = (win_state *)user;
    char path[128];
    char line[256];
    int apply_zone = 0;
    int revert = 0;
    int do_refresh = 0;

    (void)mw_ipc_default_path(path, sizeof path);
    if (s->need_refresh) {
        refresh(s, path);
        s->need_refresh = 0;
    }

    cui_column(ui, .pad = 24, .gap = 12, .width = CUI_FILL) {
        cui_heading(ui, MW_PRODUCT_NAME, 1);
        cui_secondary(ui, "Windows service and timezone (M12.3).");
        if (!s->reachable) {
            cui_alert(ui, "Service unreachable", .tone = CUI_TONE_DANGER);
            (void)snprintf(line, sizeof line,
                           "Start the service from an elevated prompt: "
                           "%s-win-svc install, then %s-win-svc start.",
                           MW_PRODUCT_SLUG, MW_PRODUCT_SLUG);
            cui_secondary(ui, line);
        } else {
            (void)snprintf(line, sizeof line, "Service running (version %s).",
                           s->version[0] ? s->version : mw_version());
            cui_secondary(ui, line);

            cui_card(ui, .id = "win-timezone", .pad = 16, .gap = 12,
                     .width = CUI_FILL) {
                cui_heading(ui, "System timezone", 3);
                cui_secondary(ui,
                              "Changes the reported zone only; the clock "
                              "and NTP are never touched.");
                if (!s->tz_ok) {
                    cui_alert(ui, "Timezone unreadable",
                              .tone = CUI_TONE_WARNING);
                } else {
                    (void)snprintf(line, sizeof line, "Original: %s",
                                   s->original[0] ? s->original : "-");
                    cui_secondary(ui, line);
                    (void)snprintf(line, sizeof line, "Current: %s",
                                   s->current[0] ? s->current : "-");
                    cui_secondary(ui, line);
                    if (s->changed) {
                        (void)snprintf(line, sizeof line, "Applied: %s",
                                       s->applied);
                        cui_text(ui, line,
                                 .color = cui_color_of(ui,
                                                       CUI_COLOR_WARNING));
                    } else {
                        cui_secondary(ui, "Unchanged by this app.");
                    }
                }
                if (cui_input(ui, "win-tz-zone", s->zone, sizeof s->zone,
                              .label = "Windows time zone key name",
                              .hint = "For example: Central Standard Time") &
                    CUI_SUBMITTED)
                    apply_zone = 1;
                cui_row(ui, .width = CUI_FILL, .gap = 8,
                        .align = CUI_ALIGN_CENTER) {
                    if (cui_button(ui, "Set zone",
                                   .variant = CUI_BUTTON_PRIMARY,
                                   .disabled = mw_tz_validate(s->zone) !=
                                               MW_OK))
                        apply_zone = 1;
                    if (cui_button(ui, "Restore original",
                                   .variant = CUI_BUTTON_SECONDARY,
                                   .disabled = !s->changed))
                        revert = 1;
                    if (cui_button(ui, "Refresh",
                                   .variant = CUI_BUTTON_SECONDARY))
                        do_refresh = 1;
                }
                if (s->notice)
                    cui_alert(ui, s->notice,
                              .tone = s->notice_bad ? CUI_TONE_DANGER
                                                    : CUI_TONE_SUCCESS);
            }
        }
        if (cui_button(ui, "Close", .variant = CUI_BUTTON_SECONDARY))
            cui_app_quit(NULL);
    }

    if (apply_zone) {
        char request[192];
        int rc = 0;

        if (mw_tz_validate(s->zone) == MW_OK &&
            snprintf(request, sizeof request,
                     "{\"id\":23,\"cmd\":\"tz-set\",\"zone\":\"%s\"}",
                     s->zone) < (int)sizeof request)
            rc = call_service(path, request, 23, &(mw_json_obj){0});
        s->notice = rc == 1 ? "Timezone set."
                            : "Could not set the timezone.";
        s->notice_bad = rc != 1;
        refresh(s, path);
    } else if (revert) {
        int rc = call_service(path, "{\"id\":24,\"cmd\":\"tz-restore\"}", 24,
                              &(mw_json_obj){0});

        s->notice = rc == 1 ? "Original timezone restored."
                            : "Could not restore the timezone.";
        s->notice_bad = rc != 1;
        refresh(s, path);
    } else if (do_refresh) {
        s->notice = NULL;
        refresh(s, path);
    }
}

int main(void)
{
    win_state state;

    memset(&state, 0, sizeof state);
    state.need_refresh = 1;
    return cui_app_run(&(cui_app_desc){ .title = MW_PRODUCT_NAME,
                                        .width = 900,
                                        .height = 600 },
                       frame, &state);
}
