/* Daemon: waits for stop signals, watches network changes, refreshes the
 * public IP, and serves IPC requests. Single-threaded: an IP check blocks the
 * loop for up to its timeouts, which is acceptable until checks are moved off
 * the main loop. */
#define _GNU_SOURCE

#include <mw/branding.h>
#include <mw/eventlog.h>
#include <mw/geo.h>
#include <mw/geodb.h>
#include <mw/ipcheck.h>
#include <mw/ipmon.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/log.h>
#include <mw/netmon.h>
#include <mw/version.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <time.h>
#include <unistd.h>

#define MW_MAX_ENDPOINTS     4
#define MW_MAX_SUBS          8
#define MW_CHECK_INTERVAL_MS 5000
#define MW_INTERVAL_MIN_S    1
#define MW_INTERVAL_MAX_S    3600
#define MW_EVENT_DELAY_MS    1000

struct daemon {
    const char *endpoints[MW_MAX_ENDPOINTS];
    size_t endpoint_count;
    mw_ipc_server *server;
    mw_netmon *netmon;
    mw_eventlog *events;
    mw_ip_state state;
    const char *geo_url;
    const char *geodb_path;
    mw_geodb *geodb;
    mw_geo geo;
    int geo_valid;
    /* shortcut: dead subscribers are reaped on the next broadcast, not before */
    mw_ipc_conn *subs[MW_MAX_SUBS];
    int64_t next_check;       /* monotonic ms; ignored without endpoints */
    int64_t check_interval_ms; /* fallback poll when no netlink event */
};

static void usage(void)
{
    fprintf(stderr,
            "usage: %s-daemon [--socket PATH] [--log PATH] "
            "[--endpoint URL]... [--interval SECONDS] [--geo-url URL] "
            "[--geo-db PATH]\n"
            "  --endpoint may be repeated (max %d); no endpoint is contacted "
            "by default.\n"
            "  --interval is the fallback poll, %d-%d seconds (default %d); "
            "network events trigger a check after 1s.\n"
            "  --geo-url is an https:// URL containing {ip}; --geo-db is a "
            "MaxMind DB file.\n"
            "  Use one geo source at most; neither is on by default.\n",
            MW_PRODUCT_SLUG, MW_MAX_ENDPOINTS, MW_INTERVAL_MIN_S,
            MW_INTERVAL_MAX_S, MW_CHECK_INTERVAL_MS / 1000);
}

static int64_t mono_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void log_line(struct daemon *d, mw_log_level level, const char *fmt, ...)
{
    char msg[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    mw_log(level, "%s", msg);
    if (d->events)
        (void)mw_eventlog_write(d->events, level, "%s", msg);
}

static int tunnel_present(void)
{
    mw_iface *list = NULL;
    size_t count = 0;
    size_t i;
    int found = 0;

    if (mw_iface_list(&list, &count) != MW_OK)
        return 0;
    for (i = 0; i < count; i++) {
        if (list[i].kind == MW_IFACE_TUNNEL) {
            found = 1;
            break;
        }
    }
    mw_iface_list_free(list);
    return found;
}

static void reply_error(struct daemon *d, mw_ipc_conn *conn, uint64_t id,
                        const char *message)
{
    char buf[128];
    int n;

    n = snprintf(buf, sizeof buf, "{\"id\":%llu,\"ok\":0,\"error\":\"%s\"}",
                 (unsigned long long)id, message);
    if (n > 0 && (size_t)n < sizeof buf)
        (void)mw_ipc_conn_send(conn, buf, (size_t)n);
    else
        log_line(d, MW_LOG_ERROR, "ipc: error reply buffer too small");
}

static void reply_status(struct daemon *d, mw_ipc_conn *conn, uint64_t id)
{
    char buf[768];
    char loc[MW_GEO_LOC_MAX];
    const mw_geo *geo = d->geo_valid ? &d->geo : NULL;
    size_t used;
    int n;

    if ((d->state.flags & MW_IPSTATE_VALID) != 0) {
        n = snprintf(buf, sizeof buf,
                     "{\"id\":%llu,\"ok\":1,\"pid\":%ld,\"version\":\"%s\","
                     "\"status\":\"running\",\"ip\":\"%s\",\"family\":%d,"
                     "\"tunnel\":%d,\"since\":%llu",
                     (unsigned long long)id, (long)getpid(), mw_version(),
                     d->state.ip.address, (int)d->state.ip.family,
                     d->state.tunnel,
                     (unsigned long long)d->state.changed_at);
    } else {
        n = snprintf(buf, sizeof buf,
                     "{\"id\":%llu,\"ok\":1,\"pid\":%ld,\"version\":\"%s\","
                     "\"status\":\"running\",\"ip\":\"\",\"family\":0,"
                     "\"tunnel\":0,\"since\":0",
                     (unsigned long long)id, (long)getpid(), mw_version());
    }
    if (n < 0 || (size_t)n >= sizeof buf) {
        log_line(d, MW_LOG_ERROR, "ipc: status reply buffer too small");
        return;
    }
    used = (size_t)n;

    if (geo && mw_geo_has_data(geo)) {
        if (geo->has_coords) {
            if (snprintf(loc, sizeof loc, "%.6f,%.6f", geo->lat, geo->lon) < 0)
                loc[0] = '\0';
        } else {
            loc[0] = '\0';
        }
        n = snprintf(buf + used, sizeof buf - used,
                     ",\"country\":\"%s\",\"region\":\"%s\",\"city\":\"%s\","
                     "\"timezone\":\"%s\",\"loc\":\"%s\"",
                     geo->country, geo->region, geo->city, geo->timezone, loc);
        if (n < 0 || (size_t)n >= sizeof buf - used) {
            log_line(d, MW_LOG_ERROR, "ipc: status reply buffer too small");
            return;
        }
        used += (size_t)n;
    }

    n = snprintf(buf + used, sizeof buf - used, "}");
    if (n < 0 || (size_t)n >= sizeof buf - used) {
        log_line(d, MW_LOG_ERROR, "ipc: status reply buffer too small");
        return;
    }
    (void)mw_ipc_conn_send(conn, buf, used + (size_t)n);
}

/* Returns 1 when the connection must stay open (a subscriber). */
static int handle_conn(struct daemon *d, mw_ipc_conn *conn)
{
    const void *body = NULL;
    size_t len = 0;
    mw_json_obj req;
    mw_err rc;
    uint64_t id = 0;
    const char *cmd;
    char buf[128];
    int n;
    long peer = (long)mw_ipc_conn_peer(conn)->pid;

    rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc != MW_OK) {
        log_line(d, MW_LOG_WARN, "ipc: request from pid %ld failed: %s",
                 peer, mw_strerror(rc));
        return 0;
    }

    rc = mw_json_parse(body, len, &req);
    if (rc != MW_OK) {
        log_line(d, MW_LOG_WARN, "ipc: malformed request from pid %ld", peer);
        reply_error(d, conn, 0, "bad request");
        return 0;
    }

    (void)mw_json_uint(&req, "id", &id);
    cmd = mw_json_str(&req, "cmd");
    if (!cmd) {
        reply_error(d, conn, id, "missing cmd");
        return 0;
    }
    if (strcmp(cmd, "status") == 0) {
        reply_status(d, conn, id);
        return 0;
    }
    if (strcmp(cmd, "subscribe") == 0) {
        size_t i;

        for (i = 0; i < MW_MAX_SUBS; i++) {
            if (!d->subs[i])
                break;
        }
        if (i == MW_MAX_SUBS) {
            reply_error(d, conn, id, "too many subscribers");
            return 0;
        }
        n = snprintf(buf, sizeof buf, "{\"id\":%llu,\"ok\":1,\"subscribed\":1}",
                     (unsigned long long)id);
        if (n <= 0 || (size_t)n >= sizeof buf)
            return 0;
        if (mw_ipc_conn_send(conn, buf, (size_t)n) != MW_OK)
            return 0;
        d->subs[i] = conn;
        log_line(d, MW_LOG_INFO, "ipc: subscriber pid %ld", peer);
        return 1;
    }

    log_line(d, MW_LOG_WARN, "ipc: unknown command from pid %ld", peer);
    reply_error(d, conn, id, "unknown command");
    return 0;
}

static void broadcast(struct daemon *d)
{
    char body[512];
    const mw_geo *geo = d->geo_valid ? &d->geo : NULL;
    mw_err rc;
    size_t i;

    rc = mw_ip_event_json(&d->state, geo, body, sizeof body);
    if (rc != MW_OK) {
        log_line(d, MW_LOG_ERROR, "cannot format ip event: %s",
                 mw_strerror(rc));
        return;
    }
    for (i = 0; i < MW_MAX_SUBS; i++) {
        if (!d->subs[i])
            continue;
        rc = mw_ipc_conn_send(d->subs[i], body, strlen(body));
        if (rc != MW_OK) {
            log_line(d, MW_LOG_WARN, "ipc: dropping subscriber: %s",
                     mw_strerror(rc));
            mw_ipc_conn_close(d->subs[i]);
            d->subs[i] = NULL;
        }
    }
}

/* Only called when the IP changed, so a third-party geo service sees at most
 * one request per change. */
static void fetch_geo(struct daemon *d)
{
    mw_geo geo;
    mw_err rc;

    if ((d->state.flags & MW_IPSTATE_VALID) == 0)
        return;

    if (d->geodb)
        rc = mw_geodb_lookup(d->geodb, d->state.ip.address, &geo);
    else if (d->geo_url)
        rc = mw_geo_fetch(d->geo_url, d->state.ip.address, &geo);
    else
        return;
    if (rc != MW_OK) {
        memset(&d->geo, 0, sizeof d->geo);
        d->geo_valid = 0;
        log_line(d, MW_LOG_WARN, "geo lookup failed: %s", mw_strerror(rc));
        return;
    }
    d->geo = geo;
    d->geo_valid = 1;
    log_line(d, MW_LOG_INFO, "geo %s / %s / %s", geo.country, geo.city,
             geo.timezone);
}

static void check_ip(struct daemon *d, const char *reason)
{
    mw_public_ip ip;
    mw_err rc;
    time_t now;

    if (d->endpoint_count == 0)
        return;

    rc = mw_ipcheck_fetch(d->endpoints, d->endpoint_count, &ip);
    if (rc != MW_OK) {
        log_line(d, MW_LOG_WARN, "ip check failed (%s): %s", reason,
                 mw_strerror(rc));
        return;
    }

    d->state.tunnel = tunnel_present();
    now = time(NULL);
    if (mw_ip_state_update(&d->state, &ip,
                           now < 0 ? 0 : (uint64_t)now)) {
        log_line(d, MW_LOG_INFO, "public IP %s (v%d, tunnel %s, %s)",
                 ip.address, (int)ip.family,
                 d->state.tunnel ? "yes" : "no", reason);
        fetch_geo(d);
        broadcast(d);
    }
}

int main(int argc, char **argv)
{
    struct daemon d;
    char default_socket[128];
    char default_log[128];
    const char *socket_path = NULL;
    const char *log_path = NULL;
    sigset_t stop_set;
    int signal_fd;
    int exit_code = EXIT_SUCCESS;
    int netmon_index = -1;
    int i;

    memset(&d, 0, sizeof d);
    d.check_interval_ms = MW_CHECK_INTERVAL_MS;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            socket_path = argv[++i];
        } else if (strcmp(argv[i], "--log") == 0 && i + 1 < argc) {
            log_path = argv[++i];
        } else if (strcmp(argv[i], "--endpoint") == 0 && i + 1 < argc) {
            if (d.endpoint_count >= MW_MAX_ENDPOINTS) {
                fprintf(stderr, "%s-daemon: too many --endpoint (max %d)\n",
                        MW_PRODUCT_SLUG, MW_MAX_ENDPOINTS);
                return EXIT_FAILURE;
            }
            d.endpoints[d.endpoint_count++] = argv[++i];
        } else if (strcmp(argv[i], "--interval") == 0 && i + 1 < argc) {
            char *end = NULL;
            long secs;

            errno = 0;
            secs = strtol(argv[++i], &end, 10);
            if (errno != 0 || end == argv[i] || *end != '\0' ||
                secs < MW_INTERVAL_MIN_S || secs > MW_INTERVAL_MAX_S) {
                fprintf(stderr, "%s-daemon: --interval must be %d-%d seconds\n",
                        MW_PRODUCT_SLUG, MW_INTERVAL_MIN_S,
                        MW_INTERVAL_MAX_S);
                return EXIT_FAILURE;
            }
            d.check_interval_ms = (int64_t)secs * 1000;
        } else if (strcmp(argv[i], "--geo-url") == 0 && i + 1 < argc) {
            const char *url = argv[++i];

            if (strncmp(url, "https://", 8) != 0 || !strstr(url, "{ip}")) {
                fprintf(stderr,
                        "%s-daemon: --geo-url must start with https:// and "
                        "contain {ip}\n", MW_PRODUCT_SLUG);
                return EXIT_FAILURE;
            }
            d.geo_url = url;
        } else if (strcmp(argv[i], "--geo-db") == 0 && i + 1 < argc) {
            d.geodb_path = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            usage();
            return EXIT_SUCCESS;
        } else {
            usage();
            return EXIT_FAILURE;
        }
    }

    if (d.geo_url && d.geodb_path) {
        fprintf(stderr, "%s-daemon: use --geo-url or --geo-db, not both\n",
                MW_PRODUCT_SLUG);
        return EXIT_FAILURE;
    }
    if (d.geodb_path && mw_geodb_open(d.geodb_path, &d.geodb) != MW_OK) {
        fprintf(stderr, "%s-daemon: cannot open geo database %s\n",
                MW_PRODUCT_SLUG, d.geodb_path);
        return EXIT_FAILURE;
    }

    if (!socket_path) {
        if (mw_ipc_default_path(default_socket, sizeof default_socket) !=
            MW_OK) {
            fprintf(stderr, "%s-daemon: socket path too long\n",
                    MW_PRODUCT_SLUG);
            return EXIT_FAILURE;
        }
        socket_path = default_socket;
    }
    if (!log_path) {
        if (snprintf(default_log, sizeof default_log, "/var/log/%s/events.log",
                     MW_PRODUCT_SLUG) < 0) {
            fprintf(stderr, "%s-daemon: log path too long\n", MW_PRODUCT_SLUG);
            return EXIT_FAILURE;
        }
        log_path = default_log;
    }
    if (mw_eventlog_open(log_path, &d.events) != MW_OK) {
        fprintf(stderr, "%s-daemon: cannot open log %s\n", MW_PRODUCT_SLUG,
                log_path);
        return EXIT_FAILURE;
    }

    sigemptyset(&stop_set);
    sigaddset(&stop_set, SIGINT);
    sigaddset(&stop_set, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &stop_set, NULL) != 0) {
        log_line(&d, MW_LOG_ERROR, "failed to block stop signals");
        mw_eventlog_close(d.events);
        return EXIT_FAILURE;
    }
    signal_fd = signalfd(-1, &stop_set, SFD_CLOEXEC);
    if (signal_fd < 0) {
        log_line(&d, MW_LOG_ERROR, "failed to create signal fd");
        mw_eventlog_close(d.events);
        return EXIT_FAILURE;
    }

    if (mw_ipc_server_open(socket_path, &d.server) != MW_OK) {
        log_line(&d, MW_LOG_ERROR, "cannot open socket %s", socket_path);
        close(signal_fd);
        mw_eventlog_close(d.events);
        return EXIT_FAILURE;
    }
    if (mw_netmon_open(&d.netmon) != MW_OK) {
        d.netmon = NULL; /* periodic checks still work */
        log_line(&d, MW_LOG_WARN, "netlink monitor unavailable");
    }

    log_line(&d, MW_LOG_INFO,
             "%s daemon %s starting (pid %ld, socket %s, endpoints %zu, "
             "checks %s, interval %lldms, geo %s)",
             MW_PRODUCT_NAME, mw_version(), (long)getpid(), socket_path,
             d.endpoint_count, d.endpoint_count ? "on" : "off",
             (long long)d.check_interval_ms,
             d.geodb_path ? "offline" : d.geo_url ? "online" : "off");

    if (d.endpoint_count > 0) {
        check_ip(&d, "startup");
        d.next_check = mono_ms() + d.check_interval_ms;
    }

    for (;;) {
        struct pollfd fds[3];
        nfds_t nfds = 0;
        int timeout = -1;
        int rc;

        fds[nfds].fd = signal_fd;
        fds[nfds].events = POLLIN;
        fds[nfds].revents = 0;
        nfds++;

        fds[nfds].fd = mw_ipc_server_fd(d.server);
        fds[nfds].events = POLLIN;
        fds[nfds].revents = 0;
        nfds++;

        if (d.netmon) {
            netmon_index = (int)nfds;
            fds[nfds].fd = mw_netmon_fd(d.netmon);
            fds[nfds].events = POLLIN;
            fds[nfds].revents = 0;
            nfds++;
        }

        if (d.endpoint_count > 0) {
            int64_t now = mono_ms();

            if (d.next_check <= now) {
                timeout = 0;
            } else if (d.next_check - now > INT_MAX) {
                timeout = INT_MAX;
            } else {
                timeout = (int)(d.next_check - now);
            }
        }

        rc = poll(fds, nfds, timeout);
        if (rc < 0) {
            if (errno == EINTR)
                continue;
            log_line(&d, MW_LOG_ERROR, "poll failed");
            exit_code = EXIT_FAILURE;
            break;
        }
        if (rc == 0) {
            check_ip(&d, "periodic");
            d.next_check = mono_ms() + d.check_interval_ms;
            continue;
        }

        if (fds[0].revents & POLLIN) {
            struct signalfd_siginfo si;
            ssize_t got = read(signal_fd, &si, sizeof si);

            if (got == (ssize_t)sizeof si) {
                log_line(&d, MW_LOG_INFO, "received signal %u, stopping",
                         (unsigned)si.ssi_signo);
                break;
            }
        }

        if (fds[1].revents & POLLIN) {
            mw_ipc_conn *conn = NULL;

            if (mw_ipc_server_accept(d.server, &conn) == MW_OK) {
                if (!handle_conn(&d, conn))
                    mw_ipc_conn_close(conn);
            } else {
                log_line(&d, MW_LOG_WARN, "ipc: accept failed");
            }
        }
        if (fds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            log_line(&d, MW_LOG_ERROR, "ipc: listening socket failed");
            exit_code = EXIT_FAILURE;
            break;
        }

        if (netmon_index >= 0 &&
            (fds[netmon_index].revents & POLLIN)) {
            unsigned events = 0;

            if (mw_netmon_poll(d.netmon, &events) != MW_OK)
                log_line(&d, MW_LOG_WARN, "netlink monitor failed");
            else if (events != 0 && d.endpoint_count > 0)
                d.next_check = mono_ms() + MW_EVENT_DELAY_MS;
        }
    }

    for (i = 0; i < MW_MAX_SUBS; i++) {
        if (d.subs[i])
            mw_ipc_conn_close(d.subs[i]);
    }
    if (d.netmon)
        mw_netmon_close(d.netmon);
    mw_ipc_server_close(d.server);
    mw_geodb_close(d.geodb);
    close(signal_fd);
    log_line(&d, MW_LOG_INFO, "stopped");
    mw_eventlog_close(d.events);
    return exit_code;
}
