/* UI DNS settings parser: verifies requested vs active listener, component
 * states, rollback state, active_config, and last_error, plus form-preserving
 * status refreshes. Uses a loopback IPC fake daemon only. */

#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define main ui_main_unused
#include "../src/ui/strings.c"
#include "../src/ui/daemon_client.c"
#undef main

#include <cui/cui_render.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failed++; } \
} while (0)

typedef struct dns_seen {
    int count;
    unsigned long long enabled;
    unsigned long long mode;
    unsigned long long takeover;
    char listen[64];
    char upstream[256];
    char doh[256];
    char dot[256];
} dns_seen;

static void copy_seen(char *dst, size_t cap, const char *src)
{
    (void)snprintf(dst, cap, "%s", src ? src : "");
}

static void wait_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
}

static void fake_daemon(const char *path, dns_seen *seen)
{
    mw_ipc_server *server = NULL;

    if (mw_ipc_server_open(path, &server) != MW_OK)
        _exit(1);
    for (;;) {
        mw_ipc_conn *conn = NULL;
        const void *body = NULL;
        size_t len = 0;
        mw_json_obj req;
        uint64_t id = 0;
        const char *cmd;
        char reply[2048];
        int n;

        if (mw_ipc_server_accept(server, &conn) != MW_OK)
            _exit(1);
        if (mw_ipc_conn_recv(conn, &body, &len) != MW_OK ||
            mw_json_parse(body, len, &req) != MW_OK ||
            !mw_json_uint(&req, "id", &id)) {
            mw_ipc_conn_close(conn);
            continue;
        }
        cmd = mw_json_str(&req, "cmd");
        if (cmd && strcmp(cmd, "set-dns") == 0) {
            uint64_t enabled, mode, takeover;
            const char *listen = mw_json_str(&req, "listen");
            const char *upstream = mw_json_str(&req, "upstream");
            const char *doh = mw_json_str(&req, "doh");
            const char *dot = mw_json_str(&req, "dot");
            int ok = mw_json_uint(&req, "enabled", &enabled) &&
                     mw_json_uint(&req, "mode", &mode) &&
                     mw_json_uint(&req, "takeover", &takeover) &&
                     enabled <= 1 && mode <= 2 && takeover <= 1 &&
                     listen && upstream && doh && dot;

            if (ok) {
                seen->count++;
                seen->enabled = (unsigned long long)enabled;
                seen->mode = (unsigned long long)mode;
                seen->takeover = (unsigned long long)takeover;
                copy_seen(seen->listen, sizeof seen->listen, listen);
                copy_seen(seen->upstream, sizeof seen->upstream, upstream);
                copy_seen(seen->doh, sizeof seen->doh, doh);
                copy_seen(seen->dot, sizeof seen->dot, dot);
            }
            n = snprintf(reply, sizeof reply, "{\"id\":%llu,\"ok\":%d}",
                         (unsigned long long)id, ok ? 1 : 0);
        } else if (cmd && strcmp(cmd, "dns-settings") == 0) {
            n = snprintf(reply, sizeof reply,
                         "{\"id\":%llu,\"ok\":1,\"enabled\":1,\"mode\":1,"
                         "\"listening\":1,\"takeover\":0,"
                         "\"listen\":\"127.0.0.1:53\","
                         "\"upstream\":\"\","
                         "\"doh\":\"https://resolver.test/dns\","
                         "\"dot\":\"\",\"requested_takeover\":1,"
                         "\"resolvconf_state\":2,\"nm_state\":3,"
                         "\"resolved_state\":2,\"takeover_active\":1,"
                         "\"takeover_state\":\"rollback_failed\","
                         "\"active_config\":\"0\\n127.0.0.1:53\\n"
                         "10.0.0.2:53\\n\\n\","
                         "\"last_error\":\"rollback failed\"}",
                         (unsigned long long)id);
        } else {
            n = snprintf(reply, sizeof reply, "{\"id\":%llu,\"ok\":0}",
                         (unsigned long long)id);
        }
        if (n > 0 && (size_t)n < sizeof reply)
            (void)mw_ipc_conn_send(conn, reply, (size_t)n);
        mw_ipc_conn_close(conn);
    }
}

static int wait_socket(const char *path)
{
    int i;

    for (i = 0; i < 200; i++) {
        if (access(path, F_OK) == 0)
            return 1;
        wait_ms(10);
    }
    return 0;
}

int main(void)
{
    char path[128];
    pid_t child;
    dns_settings_state s;
    dns_seen *seen;

    seen = mmap(NULL, sizeof *seen, PROT_READ | PROT_WRITE,
                MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    CHECK(seen != MAP_FAILED);
    if (seen == MAP_FAILED)
        return 1;
    memset(seen, 0, sizeof *seen);

    (void)snprintf(path, sizeof path, "/tmp/mw-dnstest-%ld.sock",
                   (long)getpid());
    (void)unlink(path);
    child = fork();
    if (child == 0)
        fake_daemon(path, seen);
    CHECK(child > 0);
    CHECK(wait_socket(path));

    memset(&s, 0, sizeof s);
    CHECK(read_dns_settings(path, &s, 1) == 1);
    CHECK(s.ok == 1 && s.enabled == 1 && s.listening == 1);
    CHECK(s.mode == 1 && s.takeover == 0 && s.requested_takeover == 1);
    CHECK(s.resolvconf_state == 2 && s.nm_state == 3 &&
          s.resolved_state == 2 && s.takeover_active == 1);
    CHECK(strcmp(s.takeover_state, "rollback_failed") == 0);
    CHECK(strstr(s.active_config, "10.0.0.2:53") != NULL);
    CHECK(strcmp(s.last_error, "rollback failed") == 0);

    /* Status-only refresh must not overwrite the user's form edits. */
    (void)snprintf(s.listen, sizeof s.listen, "%s", "edited");
    (void)snprintf(s.takeover_state, sizeof s.takeover_state, "%s", "changed");
    s.requested_takeover = 0;
    CHECK(read_dns_settings(path, &s, 0) == 1);
    CHECK(strcmp(s.listen, "edited") == 0);
    CHECK(s.requested_takeover == 0);
    CHECK(s.resolvconf_state == 2 && s.nm_state == 3);
    CHECK(strcmp(s.takeover_state, "rollback_failed") == 0);

    /* Saving sends requested_takeover, not the legacy active takeover. */
    memset(&s, 0, sizeof s);
    s.enabled = 1;
    s.mode = 2;
    s.takeover = 0;
    s.requested_takeover = 1;
    (void)snprintf(s.listen, sizeof s.listen, "%s", "127.0.0.1:5353");
    (void)snprintf(s.upstream, sizeof s.upstream, "%s", "9.9.9.9:53");
    (void)snprintf(s.dot, sizeof s.dot, "%s", "dns.quad9.net:853");
    CHECK(write_dns_settings(path, &s) == 1);
    CHECK(seen->count == 1);
    CHECK(seen->enabled == 1 && seen->mode == 2 && seen->takeover == 1);
    CHECK(strcmp(seen->listen, "127.0.0.1:5353") == 0);
    CHECK(strcmp(seen->upstream, "9.9.9.9:53") == 0);
    CHECK(strcmp(seen->doh, "") == 0);
    CHECK(strcmp(seen->dot, "dns.quad9.net:853") == 0);

    s.mode = 1;
    s.takeover = 1;
    s.requested_takeover = 0;
    (void)snprintf(s.listen, sizeof s.listen, "%s", "127.0.0.1:5354");
    (void)snprintf(s.upstream, sizeof s.upstream, "%s", "");
    (void)snprintf(s.doh, sizeof s.doh, "%s",
                   "https://resolver.test/dns-query");
    (void)snprintf(s.dot, sizeof s.dot, "%s", "");
    CHECK(write_dns_settings(path, &s) == 1);
    CHECK(seen->count == 2);
    CHECK(seen->enabled == 1 && seen->mode == 1 && seen->takeover == 0);
    CHECK(strcmp(seen->listen, "127.0.0.1:5354") == 0);
    CHECK(strcmp(seen->upstream, "") == 0);
    CHECK(strcmp(seen->doh, "https://resolver.test/dns-query") == 0);
    CHECK(strcmp(seen->dot, "") == 0);

    /* JSON metacharacters are rejected before sending anything. */
    (void)snprintf(s.listen, sizeof s.listen, "%s", "127.0.0.1:53\\bad");
    CHECK(write_dns_settings(path, &s) == -1);
    CHECK(seen->count == 2);
    (void)snprintf(s.listen, sizeof s.listen, "%s", "127.0.0.1:5354");
    (void)snprintf(s.doh, sizeof s.doh, "%s", "https://x/\"bad");
    CHECK(write_dns_settings(path, &s) == -1);
    CHECK(seen->count == 2);
    (void)snprintf(s.doh, sizeof s.doh, "%s", "https://resolver.test/dns");
    (void)snprintf(s.dot, sizeof s.dot, "%s", "dns.quad9.net\n853");
    CHECK(write_dns_settings(path, &s) == -1);
    CHECK(seen->count == 2);
    (void)snprintf(s.dot, sizeof s.dot, "%s", "bad\001host");
    CHECK(write_dns_settings(path, &s) == -1);
    CHECK(seen->count == 2);

    (void)kill(child, SIGTERM);
    (void)waitpid(child, NULL, 0);
    (void)unlink(path);
    (void)munmap(seen, sizeof *seen);
    if (failed) {
        printf("dns UI: %d check(s) failed\n", failed);
        return 1;
    }
    printf("dns UI: all checks passed\n");
    return 0;
}
