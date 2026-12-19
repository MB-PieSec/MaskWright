/* UI client readers against the largest declared IPC reply shapes (BUG-007):
 * full 20-field status, 29-member kill-switch settings (4 pins + 16
 * exemptions) and a >4 KiB rules list. Uses a loopback IPC fake daemon only. */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define main ui_main_unused
#include "../src/ui/daemon_client.c"
#undef main

#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/rules.h>
#include <mw/nft_rules.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef MW_TEST_TMP_DIR
#error MW_TEST_TMP_DIR must name a writable test directory
#endif

static int failed;

#define CHECK(cond) do { \
    if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        failed++; } \
} while (0)

static void wait_ms(long ms)
{
    struct timespec ts = { ms / 1000, (ms % 1000) * 1000000L };

    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
}

static void fake_daemon(const char *path)
{
    mw_ipc_server *server = NULL;
    static char reply[MW_RULE_TEXT_MAX * 2 + 1024];
    static char rules_blob[MW_RULE_TEXT_MAX];
    size_t rules_len = 0;

    if (mw_ipc_server_open(path, &server) != MW_OK)
        _exit(1);
    for (;;) {
        mw_ipc_conn *conn = NULL;
        const void *body = NULL;
        size_t len = 0, pos;
        mw_json_obj req;
        uint64_t id = 0;
        const char *cmd;
        int n, i;

        if (mw_ipc_server_accept(server, &conn) != MW_OK)
            _exit(1);
        if (mw_ipc_conn_recv(conn, &body, &len) != MW_OK ||
            mw_json_parse(body, len, &req) != MW_OK ||
            !mw_json_uint(&req, "id", &id)) {
            mw_ipc_conn_close(conn);
            continue;
        }
        cmd = mw_json_str(&req, "cmd");
        if (cmd && strcmp(cmd, "status") == 0) {
            n = snprintf(reply, sizeof reply,
                         "{\"id\":%llu,\"ok\":1,\"pid\":123,"
                         "\"version\":\"0.1.0\",\"status\":\"running\","
                         "\"ip\":\"203.0.113.7\",\"family\":4,\"tunnel\":0,"
                         "\"since\":1765700000,\"country\":\"DE\","
                         "\"region\":\"Berlin\",\"city\":\"Berlin\","
                         "\"timezone\":\"Europe/Berlin\","
                         "\"loc\":\"52.520000,13.405000\","
                         "\"killswitch\":\"paused-by-user\","
                         "\"expected\":\"203.0.113.7\",\"pause_seconds\":300,"
                         "\"panic\":1,\"reputation\":\"flagged\","
                         "\"reputation_detail\":\"listed\"}",
                         (unsigned long long)id);
        } else if (cmd && strcmp(cmd, "kill-switch-settings") == 0) {
            pos = (size_t)snprintf(
                reply, sizeof reply,
                "{\"id\":%llu,\"ok\":1,\"enabled\":1,\"auto_resume\":30,"
                "\"expected\":\"198.51.100.7\",\"allow_lan\":0,"
                "\"allow_ipv6_tunnel\":0,\"pin_count\":%d,"
                "\"exempt_count\":%d",
                (unsigned long long)id, MW_NFT_MAX_PINS, MW_NFT_MAX_EXEMPT);
            for (i = 0; i < MW_NFT_MAX_PINS; i++)
                pos += (size_t)snprintf(reply + pos, sizeof reply - pos,
                                        ",\"pin%d\":\"198.51.100.%d:51820\"",
                                        i, 10 + i);
            for (i = 0; i < MW_NFT_MAX_EXEMPT; i++)
                pos += (size_t)snprintf(reply + pos, sizeof reply - pos,
                                        ",\"exempt%d\":\"ex%d\"", i, i);
            pos += (size_t)snprintf(reply + pos, sizeof reply - pos, "}");
            n = (int)pos;
        } else if (cmd && strcmp(cmd, "rules") == 0) {
            if (rules_len == 0) {
                for (i = 0; i < MW_RULE_MAX; i++) {
                    int k;

                    memcpy(rules_blob + rules_len, "cgroup|", 7);
                    rules_len += 7;
                    for (k = 0; k < MW_RULE_PATTERN_MAX - 1; k++)
                        rules_blob[rules_len++] = 'a';
                    memcpy(rules_blob + rules_len, "|block|\n", 8);
                    rules_len += 8;
                }
            }
            pos = (size_t)snprintf(
                reply, sizeof reply,
                "{\"id\":%llu,\"ok\":1,\"count\":%d,\"rules\":\"",
                (unsigned long long)id, MW_RULE_MAX);
            for (i = 0; i < (int)rules_len; i++) {
                if (rules_blob[i] == '\n') {
                    reply[pos++] = '\\';
                    reply[pos++] = 'n';
                    continue;
                }
                reply[pos++] = rules_blob[i];
            }
            reply[pos++] = '"';
            reply[pos++] = '}';
            reply[pos] = '\0';
            n = (int)pos;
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

static void stop_child(pid_t *pid)
{
    int status = 0;
    int i;

    if (*pid <= 0)
        return;
    (void)kill(*pid, SIGTERM);
    for (i = 0; i < 200; i++) {
        pid_t r = waitpid(*pid, &status, WNOHANG);

        if (r == *pid) {
            *pid = 0;
            return;
        }
        if (r < 0 && errno != EINTR)
            break;
        wait_ms(10);
    }
    (void)kill(*pid, SIGKILL);
    while (waitpid(*pid, &status, 0) < 0 && errno == EINTR)
        ;
    *pid = 0;
}

int main(void)
{
    char path[512];
    pid_t child;
    mw_json_obj status;
    kill_switch_settings_state ks;
    rules_state rules;
    uint64_t value = 0;

    (void)snprintf(path, sizeof path, "%s/client-limits-%ld.sock",
                   MW_TEST_TMP_DIR, (long)getpid());
    (void)unlink(path);
    child = fork();
    if (child == 0)
        fake_daemon(path);
    if (child < 0) {
        printf("FAIL %s:%d: fork failed\n", __FILE__, __LINE__);
        failed++;
        return 1;
    }
    if (!wait_socket(path)) {
        stop_child(&child);
        (void)unlink(path);
        printf("FAIL %s:%d: fake daemon socket not ready\n", __FILE__, __LINE__);
        failed++;
        return 1;
    }

    memset(&status, 0, sizeof status);
    CHECK(read_status(path, &status) == 1);
    CHECK(status.count == 20);
    CHECK(mw_json_uint(&status, "pause_seconds", &value) && value == 300);
    CHECK(mw_json_uint(&status, "panic", &value) && value == 1);
    CHECK(mw_json_str(&status, "reputation_detail") != NULL &&
          strcmp(mw_json_str(&status, "reputation_detail"), "listed") == 0);

    memset(&ks, 0, sizeof ks);
    CHECK(read_kill_switch_settings(path, &ks, 1) == 1);
    CHECK(ks.ok == 1 && ks.enabled == 1 && ks.pin_count == MW_NFT_MAX_PINS &&
          ks.exempt_count == MW_NFT_MAX_EXEMPT);
    CHECK(strcmp(ks.pins[3], "198.51.100.13:51820") == 0);
    CHECK(strcmp(ks.exempt[15], "ex15") == 0);

    memset(&rules, 0, sizeof rules);
    CHECK(read_rules(path, &rules) == 1);
    CHECK(rules.set.count == MW_RULE_MAX);
    CHECK(strlen(rules.set.items[0].pattern) == MW_RULE_PATTERN_MAX - 1);
    CHECK(rules.set.items[MW_RULE_MAX - 1].action == MW_RULE_BLOCK);

    stop_child(&child);
    (void)unlink(path);
    if (failed) {
        printf("client limits: %d check(s) failed\n", failed);
        return 1;
    }
    printf("client limits: all checks passed\n");
    return 0;
}
