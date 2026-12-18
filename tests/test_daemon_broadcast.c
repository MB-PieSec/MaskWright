/* Live ip-changed subscriber pressure regression (Batch C rework 6,
 * BUG-018): a local HTTPS endpoint answers with changing IPs while a
 * subscriber never reads. The daemon must fill the bounded output, log a busy
 * drop for a later event, keep serving other clients, and close the
 * unreading subscriber at its output deadline. All files are in the test
 * scratch directory and the test sandbox supplies a private /run and netns. */

#define _GNU_SOURCE
#define _DEFAULT_SOURCE

#include "mw_test.h"
#include "test_sandbox.h"
#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef MW_DAEMON_PATH
#error MW_DAEMON_PATH must name the daemon executable
#endif
#ifndef MW_TEST_TMP_DIR
#error MW_TEST_TMP_DIR must name a writable test directory
#endif

static void wait_ms(long ms)
{
    struct timespec delay;

    delay.tv_sec = ms / 1000;
    delay.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR)
        ;
}

static int wait_listen(const char *socket_path)
{
    int i;

    for (i = 0; i < 200; i++) {
        mw_ipc_conn *probe = NULL;

        if (mw_ipc_client_connect(socket_path, &probe) == MW_OK) {
            mw_ipc_conn_close(probe);
            return 1;
        }
        wait_ms(10);
    }
    return 0;
}

static int send_json(const char *socket_path, const char *request,
                     uint64_t expected_id, mw_json_obj *reply)
{
    mw_ipc_conn *conn = NULL;
    const void *body = NULL;
    size_t len = 0;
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

static long read_file(const char *path, char *buf, size_t cap)
{
    FILE *fp = fopen(path, "r");
    size_t len;

    if (!fp)
        return -1;
    len = fread(buf, 1, cap - 1, fp);
    (void)fclose(fp);
    buf[len] = '\0';
    return (long)len;
}

static int file_contains(const char *path, const char *needle)
{
    char buf[32768];
    long len = read_file(path, buf, sizeof buf);

    return len >= 0 && strstr(buf, needle) != NULL;
}

static int write_text_file(const char *path, const char *text, mode_t mode)
{
    FILE *fp = fopen(path, "w");

    if (!fp)
        return 0;
    if (fputs(text, fp) < 0) {
        (void)fclose(fp);
        return 0;
    }
    if (fclose(fp) != 0)
        return 0;
    return chmod(path, mode) == 0;
}

static int path_at(char *out, size_t cap, const char *dir, const char *name)
{
    int n = snprintf(out, cap, "%s/%s", dir, name);

    return n > 0 && (size_t)n < cap;
}

static int run_openssl(char *const argv[])
{
    pid_t pid = fork();
    int status = 0;

    if (pid == 0) {
        execvp(argv[0], argv);
        _exit(127);
    }
    if (pid < 0)
        return 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return 0;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static int free_tcp_port(void)
{
    struct sockaddr_in sa;
    socklen_t len = sizeof sa;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    unsigned port = 0;

    if (fd < 0)
        return 0;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = 0;
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) == 0 &&
        getsockname(fd, (struct sockaddr *)&sa, &len) == 0)
        port = ntohs(sa.sin_port);
    (void)close(fd);
    return (int)port;
}

static int tcp_port_open(int port)
{
    struct sockaddr_in sa;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    int ok;

    if (fd < 0)
        return 0;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sa.sin_port = htons((uint16_t)port);
    ok = connect(fd, (struct sockaddr *)&sa, sizeof sa) == 0;
    (void)close(fd);
    return ok;
}

int main(int argc, char **argv)
{
    char dir[] = MW_TEST_TMP_DIR "/daemon-broadcast-XXXXXX";
    char socket_path[256], log_path[256], profiles_path[256];
    char rules_path[256], apps_path[256], history_path[256];
    char config_path[256], cert_path[256], key_path[256], answer_path[256];
    char server_log[256], endpoint[256], req[768];
    char addr[64];
    mw_json_obj reply;
    pid_t daemon_pid, server_pid;
    mw_ipc_conn *subscriber = NULL;
    const void *body = NULL;
    size_t body_len = 0;
    uint64_t id = 0, subscribed = 0;
    int port;
    int status = 0;
    int i;

    mw_test_sandbox_enter(argc, argv);

    if (!mkdtemp(dir))
        return 1;
    if (!path_at(socket_path, sizeof socket_path, dir, "daemon.sock") ||
        !path_at(log_path, sizeof log_path, dir, "events.log") ||
        !path_at(profiles_path, sizeof profiles_path, dir, "profiles.conf") ||
        !path_at(rules_path, sizeof rules_path, dir, "rules.conf") ||
        !path_at(apps_path, sizeof apps_path, dir, "apps.conf") ||
        !path_at(history_path, sizeof history_path, dir, "history.bin") ||
        !path_at(config_path, sizeof config_path, dir, "settings.conf") ||
        !path_at(cert_path, sizeof cert_path, dir, "cert.pem") ||
        !path_at(key_path, sizeof key_path, dir, "key.pem") ||
        !path_at(answer_path, sizeof answer_path, dir, "ip") ||
        !path_at(server_log, sizeof server_log, dir, "server.log"))
        return 1;

    {
        char *req_argv[] = {
            "openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
            "-keyout", key_path, "-out", cert_path, "-days", "2", "-subj",
            "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1", NULL
        };

        MW_CHECK(run_openssl(req_argv));
    }
    if (access(cert_path, F_OK) != 0 || access(key_path, F_OK) != 0)
        return 1;
    if (chmod(cert_path, 0600) != 0)
        return 1;
    port = free_tcp_port();
    MW_CHECK(port > 0);
    if (port <= 0)
        return 1;
    if (!write_text_file(answer_path, "203.0.113.10\n", 0644))
        return 1;
    {
        int n = snprintf(endpoint, sizeof endpoint,
                         "https://127.0.0.1:%d/ip", port);

        if (n < 0 || (size_t)n >= sizeof endpoint)
            return 1;
    }
    (void)snprintf(addr, sizeof addr, "127.0.0.1:%d", port);

    server_pid = fork();
    if (server_pid == 0) {
        int fd;

        if (chdir(dir) != 0)
            _exit(2);
        fd = open(server_log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            (void)dup2(fd, STDOUT_FILENO);
            (void)dup2(fd, STDERR_FILENO);
            (void)close(fd);
        }
        execlp("openssl", "openssl", "s_server", "-quiet", "-accept", addr,
               "-cert", cert_path, "-key", key_path, "-WWW", (char *)NULL);
        _exit(127);
    }
    MW_CHECK(server_pid > 0);
    if (server_pid <= 0)
        return 1;
    for (i = 0; i < 100 && !tcp_port_open(port); i++)
        wait_ms(20);
    MW_CHECK(tcp_port_open(port));

    if (setenv("SSL_CERT_FILE", cert_path, 1) != 0)
        return 1;
    daemon_pid = fork();
    if (daemon_pid == 0) {
        execl(MW_DAEMON_PATH, MW_DAEMON_PATH, "--socket", socket_path,
              "--log", log_path, "--profiles", profiles_path, "--rules",
              rules_path, "--apps", apps_path, "--history", history_path,
              "--config", config_path, "--kill-switch", "--expect-ip",
              "198.51.100.7", "--auto-resume", "30", "--fw-backend", "mock",
              "--endpoint", endpoint, "--interval", "1", (char *)NULL);
        _exit(127);
    }
    MW_CHECK(daemon_pid > 0);
    if (daemon_pid <= 0) {
        (void)kill(server_pid, SIGTERM);
        (void)waitpid(server_pid, &status, 0);
        return 1;
    }
    MW_CHECK(wait_listen(socket_path));

    MW_CHECK(mw_ipc_client_connect(socket_path, &subscriber) == MW_OK);
    if (subscriber) {
        MW_CHECK(mw_ipc_conn_send(subscriber, "{\"id\":50,\"cmd\":\"subscribe\"}",
                                  strlen("{\"id\":50,\"cmd\":\"subscribe\"}")) ==
                 MW_OK);
        MW_CHECK(mw_ipc_conn_recv(subscriber, &body, &body_len) == MW_OK);
        if (body && mw_json_parse(body, body_len, &reply) == MW_OK) {
            MW_CHECK(mw_json_uint(&reply, "id", &id) && id == 50);
            MW_CHECK(mw_json_uint(&reply, "subscribed", &subscribed) &&
                     subscribed == 1);
        } else {
            MW_CHECK(0);
        }
    }

    /* Trigger checks rapidly by rewriting the endpoint answer and sending
     * set-settings (which makes the daemon check immediately). The subscriber
     * never reads, so its bounded kernel/send queue fills, then a later event
     * is logged as dropped (busy). */
    for (i = 0; i < 40; i++) {
        char ip[32];
        int n;

        (void)snprintf(ip, sizeof ip, "203.0.113.%d\n", 20 + i);
        if (!write_text_file(answer_path, ip, 0644))
            break;
        n = snprintf(req, sizeof req,
                     "{\"id\":40,\"cmd\":\"set-settings\",\"interval\":1,"
                     "\"endpoint_count\":1,\"endpoint0\":\"%s\"}", endpoint);
        MW_CHECK(n > 0 && (size_t)n < sizeof req);
        if (n <= 0 || (size_t)n >= sizeof req)
            break;
        (void)send_json(socket_path, req, 40, &reply);
        wait_ms(30);
        if (file_contains(log_path, "subscriber event dropped: busy"))
            break;
    }
    for (i = 0;
         i < 100 && !file_contains(log_path, "subscriber event dropped: busy");
         i++)
        wait_ms(20);
    MW_CHECK(file_contains(log_path, "subscriber event dropped: busy"));
    /* The daemon still serves other clients while the subscriber is stuck. */
    MW_CHECK(send_json(socket_path, "{\"id\":1,\"cmd\":\"status\"}", 1,
                       &reply) == 1);

    /* Output deadline (2 s from when the queued frame blocked) closes it. */
    wait_ms(2500);
    MW_CHECK(file_contains(log_path,
                           "dropping unreading subscriber (deadline)"));
    MW_CHECK(send_json(socket_path, "{\"id\":1,\"cmd\":\"status\"}", 1,
                       &reply) == 1);

    if (subscriber)
        mw_ipc_conn_close(subscriber);
    (void)kill(daemon_pid, SIGTERM);
    for (i = 0; i < 200; i++) {
        pid_t r = waitpid(daemon_pid, &status, WNOHANG);

        if (r == daemon_pid)
            break;
        if (r < 0 && errno != EINTR)
            break;
        wait_ms(10);
    }
    if (i == 200) {
        MW_CHECK(0);
        (void)kill(daemon_pid, SIGKILL);
        (void)waitpid(daemon_pid, &status, 0);
    } else {
        MW_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);
    }
    (void)kill(server_pid, SIGTERM);
    (void)waitpid(server_pid, &status, 0);
    return mw_test_failures ? 1 : 0;
}
