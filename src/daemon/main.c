/* Daemon: waits for stop signals and serves IPC requests. Signals are blocked
 * process-wide and read through a signalfd, so the poll loop has no async
 * handlers and no check-then-pause race. */
#define _GNU_SOURCE

#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/log.h>
#include <mw/version.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <unistd.h>

static void reply_error(mw_ipc_conn *conn, uint64_t id, const char *message)
{
    char buf[128];
    int n;

    /* message is always an internal literal, so no JSON escaping is needed. */
    n = snprintf(buf, sizeof buf, "{\"id\":%llu,\"ok\":0,\"error\":\"%s\"}",
                 (unsigned long long)id, message);
    if (n > 0 && (size_t)n < sizeof buf)
        (void)mw_ipc_conn_send(conn, buf, (size_t)n);
}

static void handle_conn(mw_ipc_conn *conn)
{
    const void *body = NULL;
    size_t len = 0;
    mw_json_obj req;
    mw_err rc;
    uint64_t id = 0;
    const char *cmd;
    char buf[192];
    int n;
    long peer = (long)mw_ipc_conn_peer(conn)->pid;

    rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc != MW_OK) {
        mw_log(MW_LOG_WARN, "ipc: request from pid %ld failed: %s", peer,
               mw_strerror(rc));
        return;
    }

    rc = mw_json_parse(body, len, &req);
    if (rc != MW_OK) {
        mw_log(MW_LOG_WARN, "ipc: malformed request from pid %ld", peer);
        reply_error(conn, 0, "bad request");
        return;
    }

    (void)mw_json_uint(&req, "id", &id);
    cmd = mw_json_str(&req, "cmd");
    if (!cmd) {
        reply_error(conn, id, "missing cmd");
        return;
    }
    if (strcmp(cmd, "status") != 0) {
        mw_log(MW_LOG_WARN, "ipc: unknown command from pid %ld", peer);
        reply_error(conn, id, "unknown command");
        return;
    }

    n = snprintf(buf, sizeof buf,
                 "{\"id\":%llu,\"ok\":1,\"pid\":%ld,\"version\":\"%s\","
                 "\"status\":\"running\"}",
                 (unsigned long long)id, (long)getpid(), mw_version());
    if (n <= 0 || (size_t)n >= sizeof buf) {
        mw_log(MW_LOG_ERROR, "ipc: reply buffer too small");
        return;
    }
    rc = mw_ipc_conn_send(conn, buf, (size_t)n);
    if (rc != MW_OK)
        mw_log(MW_LOG_WARN, "ipc: reply to pid %ld failed: %s", peer,
               mw_strerror(rc));
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    char default_path[128];
    mw_ipc_server *server = NULL;
    sigset_t stop_set;
    int signal_fd;
    int exit_code = EXIT_SUCCESS;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            path = argv[++i];
        } else {
            mw_log(MW_LOG_ERROR, "usage: %s-daemon [--socket PATH]",
                   MW_PRODUCT_SLUG);
            return EXIT_FAILURE;
        }
    }
    if (!path) {
        if (mw_ipc_default_path(default_path, sizeof default_path) != MW_OK) {
            mw_log(MW_LOG_ERROR, "socket path too long");
            return EXIT_FAILURE;
        }
        path = default_path;
    }

    sigemptyset(&stop_set);
    sigaddset(&stop_set, SIGINT);
    sigaddset(&stop_set, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &stop_set, NULL) != 0) {
        mw_log(MW_LOG_ERROR, "failed to block stop signals");
        return EXIT_FAILURE;
    }
    signal_fd = signalfd(-1, &stop_set, SFD_CLOEXEC);
    if (signal_fd < 0) {
        mw_log(MW_LOG_ERROR, "failed to create signal fd");
        return EXIT_FAILURE;
    }

    if (mw_ipc_server_open(path, &server) != MW_OK) {
        mw_log(MW_LOG_ERROR, "cannot open socket %s", path);
        close(signal_fd);
        return EXIT_FAILURE;
    }

    mw_log(MW_LOG_INFO, "%s daemon %s starting (pid %ld, socket %s)",
           MW_PRODUCT_NAME, mw_version(), (long)getpid(), path);

    for (;;) {
        struct pollfd fds[2];
        int rc;

        fds[0].fd = signal_fd;
        fds[0].events = POLLIN;
        fds[0].revents = 0;
        fds[1].fd = mw_ipc_server_fd(server);
        fds[1].events = POLLIN;
        fds[1].revents = 0;

        rc = poll(fds, 2, -1);
        if (rc < 0) {
            if (errno == EINTR)
                continue;
            mw_log(MW_LOG_ERROR, "poll failed");
            exit_code = EXIT_FAILURE;
            break;
        }

        if (fds[0].revents & POLLIN) {
            struct signalfd_siginfo si;
            ssize_t got = read(signal_fd, &si, sizeof si);

            if (got == (ssize_t)sizeof si) {
                mw_log(MW_LOG_INFO, "received signal %u, stopping",
                       (unsigned)si.ssi_signo);
                break;
            }
        }

        if (fds[1].revents & POLLIN) {
            mw_ipc_conn *conn = NULL;

            if (mw_ipc_server_accept(server, &conn) == MW_OK) {
                handle_conn(conn);
                mw_ipc_conn_close(conn);
            } else {
                mw_log(MW_LOG_WARN, "ipc: accept failed");
            }
        }
        if (fds[1].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            mw_log(MW_LOG_ERROR, "ipc: listening socket failed");
            exit_code = EXIT_FAILURE;
            break;
        }
    }

    close(signal_fd);
    mw_ipc_server_close(server);
    mw_log(MW_LOG_INFO, "stopped");
    return exit_code;
}
