/* Strict C99 build: expose POSIX file-type macros (S_ISSOCK). */
#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/err.h>
#include <mw/ipc.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef MW_TEST_TMP_DIR
#error "MW_TEST_TMP_DIR must be defined by CMake"
#endif

int main(void)
{
    const char *path = MW_TEST_TMP_DIR "/test_ipc.sock";
    char default_path[128];
    mw_ipc_server *server = NULL;
    mw_ipc_conn *conn = NULL;
    const void *body = NULL;
    size_t len = 0;
    pid_t child;
    int status = 0;

    MW_CHECK(mw_ipc_default_path(default_path, sizeof default_path) == MW_OK);
    MW_CHECK(strstr(default_path, "/daemon.sock") != NULL);

    /* A missing socket is distinguishable from other I/O failures. */
    MW_CHECK(mw_ipc_client_connect(MW_TEST_TMP_DIR "/no-such.sock", &conn) ==
             MW_ERR_NOTFOUND);
    MW_CHECK(conn == NULL);

    /* A non-socket at the path must be refused, not deleted. */
    {
        FILE *f = fopen(path, "w");
        mw_ipc_server *refused = NULL;
        struct stat st;

        MW_CHECK(f != NULL);
        if (f)
            fclose(f);
        MW_CHECK(mw_ipc_server_open(path, &refused) == MW_ERR_IO);
        MW_CHECK(refused == NULL);
        MW_CHECK(stat(path, &st) == 0 && S_ISREG(st.st_mode));
        unlink(path);
    }

    MW_CHECK(mw_ipc_server_open(path, &server) == MW_OK);
    MW_CHECK(server != NULL);
    {
        struct stat st;

        MW_CHECK(stat(path, &st) == 0);
        MW_CHECK(S_ISSOCK(st.st_mode));
        MW_CHECK((st.st_mode & 0777) == 0660);
    }

    child = fork();
    if (child == 0) {
        /* Server side: one good exchange, then a bad-version frame. */
        mw_ipc_conn *peer = NULL;

        if (mw_ipc_server_accept(server, &peer) != MW_OK)
            _exit(2);
        if (mw_ipc_conn_recv(peer, &body, &len) != MW_OK)
            _exit(3);
        if (len != 5 || memcmp(body, "hello", 5) != 0)
            _exit(4);
        if (mw_ipc_conn_peer(peer)->uid != getuid())
            _exit(5);
        if (mw_ipc_conn_send(peer, "world", 5) != MW_OK)
            _exit(6);
        if (mw_ipc_conn_recv(peer, &body, &len) != MW_ERR_PARSE)
            _exit(7);
        mw_ipc_conn_close(peer);
        mw_ipc_server_close(server);
        _exit(0);
    }
    if (child < 0) {
        mw_ipc_server_close(server);
        return 1;
    }

    MW_CHECK(mw_ipc_client_connect(path, &conn) == MW_OK);
    MW_CHECK(conn != NULL);
    MW_CHECK(mw_ipc_conn_send(conn, "hello", 5) == MW_OK);
    MW_CHECK(mw_ipc_conn_recv(conn, &body, &len) == MW_OK);
    MW_CHECK(len == 5 && body != NULL && memcmp(body, "world", 5) == 0);

    {
        /* version 2 instead of MW_IPC_VERSION: the server must reject it. */
        uint8_t bad[6] = { 0x00, 0x02, 0x00, 0x00, 0x00, 0x00 };

        MW_CHECK(write(mw_ipc_conn_fd(conn), bad, sizeof bad) ==
                 (ssize_t)sizeof bad);
    }

    mw_ipc_conn_close(conn);

    MW_CHECK(waitpid(child, &status, 0) == child);
    MW_CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0);

    mw_ipc_server_close(server);
    return mw_test_failures ? 1 : 0;
}
