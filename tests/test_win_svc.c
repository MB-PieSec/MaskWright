/* Windows named-pipe IPC and timezone (M12.3): the same framing round-trip
 * as the Linux test_ipc, over a pipe with its protected ACL (the client side
 * only connects if the DACL admits this user), plus timezone validation
 * against the registry and a no-net-change apply/restore of the current
 * zone. Runnable under Wine. */
#include "mw_test.h"
#include <mw/ipc.h>
#include <mw/tz.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define MW_IPC_PREFIX "\\\\.\\pipe\\"

typedef struct server_job {
    mw_ipc_server *server;
    mw_err rc;
    long peer_pid;
} server_job;

typedef struct trickle_job {
    mw_ipc_server *server;
    mw_err rc;
    int accepted;
    ULONGLONG elapsed_ms;
} trickle_job;

static DWORD WINAPI trickle_server_thread(void *arg)
{
    trickle_job *job = (trickle_job *)arg;
    mw_ipc_conn *peer = NULL;
    const void *body = NULL;
    size_t len = 0;
    ULONGLONG start;

    job->rc = mw_ipc_server_accept_timeout(job->server, 5000, &peer);
    if (job->rc != MW_OK)
        return 1;
    job->accepted = 1;
    start = GetTickCount64();
    job->rc = mw_ipc_conn_recv(peer, &body, &len);
    job->elapsed_ms = GetTickCount64() - start;
    mw_ipc_conn_close(peer);
    return job->rc == MW_ERR_TIMEOUT ? 0 : 1;
}

static DWORD WINAPI server_thread(void *arg)
{
    server_job *job = (server_job *)arg;
    mw_ipc_conn *peer = NULL;
    const void *body = NULL;
    size_t len = 0;

    job->rc = mw_ipc_server_accept_timeout(job->server, 5000, &peer);
    if (job->rc != MW_OK)
        return 1;
    job->peer_pid = (long)mw_ipc_conn_peer(peer)->pid;
    if (mw_ipc_conn_recv(peer, &body, &len) != MW_OK || len != 5 ||
        memcmp(body, "hello", 5) != 0)
        job->rc = MW_ERR_PARSE;
    else if (mw_ipc_conn_send(peer, "world", 5) != MW_OK)
        job->rc = MW_ERR_IO;
    else if (mw_ipc_conn_recv(peer, &body, &len) != MW_OK || len != 5 ||
             memcmp(body, "again", 5) != 0)
        job->rc = MW_ERR_PARSE;
    else if (mw_ipc_conn_send(peer, "ok2!!", 5) != MW_OK)
        job->rc = MW_ERR_IO;
    else {
        /* Wait for the client to close before disconnecting, or the last reply
         * can be discarded with the pipe. */
        const void *ignored = NULL;
        size_t ignored_len = 0;

        if (mw_ipc_conn_recv(peer, &ignored, &ignored_len) == MW_OK)
            job->rc = MW_ERR_PARSE;
    }
    mw_ipc_conn_close(peer);
    return job->rc == MW_OK ? 0 : 1;
}

int main(void)
{
    char path[256];
    char missing[256];
    mw_ipc_server *server = NULL;
    mw_ipc_conn *conn = NULL;
    server_job job;
    HANDLE thread;
    const void *body = NULL;
    size_t len = 0;
    char current[MW_TZ_ID_MAX];
    mw_tz_state tz;
    mw_err rc;

    /* Pipe defaults and a missing pipe are distinguishable. */
    MW_CHECK(mw_ipc_default_path(path, sizeof path) == MW_OK);
    MW_CHECK(strncmp(path, MW_IPC_PREFIX, strlen(MW_IPC_PREFIX)) == 0);
    (void)snprintf(missing, sizeof missing, "%s-missing-%lu", path,
                   (unsigned long)GetCurrentProcessId());
    MW_CHECK(mw_ipc_client_connect(missing, &conn) == MW_ERR_NOTFOUND);
    MW_CHECK(conn == NULL);
    (void)snprintf(path, sizeof path, "%s-test-%lu", path,
                   (unsigned long)GetCurrentProcessId());

    MW_CHECK(mw_ipc_server_open(path, &server) == MW_OK);
    MW_CHECK(server != NULL);
    MW_CHECK(mw_ipc_server_fd(server) == -1);

    /* Nobody connected yet: a short wait reports a timeout, not an error. */
    MW_CHECK(mw_ipc_server_accept_timeout(server, 150, &conn) ==
             MW_ERR_TIMEOUT);
    MW_CHECK(conn == NULL);

    memset(&job, 0, sizeof job);
    job.server = server;
    thread = CreateThread(NULL, 0, server_thread, &job, 0, NULL);
    MW_CHECK(thread != NULL);
    if (!thread) {
        mw_ipc_server_close(server);
        return 1;
    }

    MW_CHECK(mw_ipc_client_connect(path, &conn) == MW_OK);
    MW_CHECK(conn != NULL);
    /* Oversize bodies are refused before anything is written. */
    MW_CHECK(mw_ipc_conn_send(conn, "x", (size_t)MW_IPC_MAX_BODY + 1) ==
             MW_ERR_RANGE);
    MW_CHECK(mw_ipc_conn_send(conn, "hello", 5) == MW_OK);
    MW_CHECK(mw_ipc_conn_recv(conn, &body, &len) == MW_OK);
    MW_CHECK(len == 5 && body != NULL && memcmp(body, "world", 5) == 0);
    MW_CHECK(mw_ipc_conn_send(conn, "again", 5) == MW_OK);
    MW_CHECK(mw_ipc_conn_recv(conn, &body, &len) == MW_OK);
    MW_CHECK(len == 5 && memcmp(body, "ok2!!", 5) == 0);
    mw_ipc_conn_close(conn);

    MW_CHECK(WaitForSingleObject(thread, 10000) == WAIT_OBJECT_0);
    CloseHandle(thread);
    MW_CHECK(job.rc == MW_OK);
    MW_CHECK(job.peer_pid == (long)GetCurrentProcessId());
    mw_ipc_server_close(server);

    /* BUG-085: repeated start/stop cycles with a pending connect exercise
     * cancel-and-wait before the server/OVERLAPPED is freed. */
    {
        char idle_path[256];
        int i;

        (void)snprintf(idle_path, sizeof idle_path, "%s-idle-%lu", path,
                       (unsigned long)GetCurrentProcessId());
        for (i = 0; i < 20; i++) {
            mw_ipc_server *idle = NULL;
            mw_ipc_conn *idle_conn = NULL;

            MW_CHECK(mw_ipc_server_open(idle_path, &idle) == MW_OK);
            if (!idle)
                break;
            MW_CHECK(mw_ipc_server_accept_timeout(idle, 0, &idle_conn) ==
                     MW_ERR_TIMEOUT);
            MW_CHECK(idle_conn == NULL);
            mw_ipc_server_close(idle);
        }
    }

    /* BUG-083: a client trickling bytes every 500 ms must hit one
     * whole-message deadline instead of resetting it per read chunk. */
    {
        char trickle_path[256];
        mw_ipc_server *tserver = NULL;
        trickle_job tjob;
        HANDLE tthread;
        HANDLE pipe;
        static const unsigned char frame[11] = {
            0, 1, 0, 0, 0, 5, 'h', 'e', 'l', 'l', 'o'
        };
        size_t i;

        (void)snprintf(trickle_path, sizeof trickle_path, "%s-trickle-%lu",
                       path, (unsigned long)GetCurrentProcessId());
        MW_CHECK(mw_ipc_server_open(trickle_path, &tserver) == MW_OK);
        memset(&tjob, 0, sizeof tjob);
        tjob.server = tserver;
        tthread = CreateThread(NULL, 0, trickle_server_thread, &tjob, 0,
                               NULL);
        MW_CHECK(tthread != NULL);
        if (tthread && tserver) {
            pipe = CreateFileA(trickle_path, GENERIC_READ | GENERIC_WRITE, 0,
                               NULL, OPEN_EXISTING, 0, NULL);
            MW_CHECK(pipe != INVALID_HANDLE_VALUE);
            for (i = 0; pipe != INVALID_HANDLE_VALUE && i < sizeof frame;
                 i++) {
                DWORD wrote = 0;

                if (!WriteFile(pipe, frame + i, 1, &wrote, NULL) ||
                    wrote != 1)
                    break;
                if (i + 1 < sizeof frame)
                    Sleep(500);
            }
            if (pipe != INVALID_HANDLE_VALUE)
                CloseHandle(pipe);
            MW_CHECK(WaitForSingleObject(tthread, 15000) == WAIT_OBJECT_0);
            MW_CHECK(tjob.accepted == 1);
            MW_CHECK(tjob.rc == MW_ERR_TIMEOUT);
            MW_CHECK(tjob.elapsed_ms < 4000);
        }
        if (tthread)
            CloseHandle(tthread);
        if (tserver)
            mw_ipc_server_close(tserver);
    }

    /* Timezone: shape first, then existence in the registry. */
    MW_CHECK(mw_tz_validate("UTC") == MW_OK);
    MW_CHECK(mw_tz_validate("Central Standard Time") == MW_OK);
    MW_CHECK(mw_tz_validate("") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate(NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Bad\\Zone") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Bad\"Zone") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Bad\nZone") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("No Such Zone XYZ") == MW_ERR_NOTFOUND);

    /* The current zone reads back as a valid id, and applying it (a
     * no-net-change set) then restoring leaves the system as found. A
     * token without SeTimeZonePrivilege reports MW_ERR_IO instead. */
    rc = mw_tz_backend_win32.get(current, sizeof current);
    if (rc == MW_OK) {
        MW_CHECK(mw_tz_validate(current) == MW_OK);
        mw_tz_state_init(&tz, &mw_tz_backend_win32);
        rc = mw_tz_apply(&tz, current);
        MW_CHECK(rc == MW_OK || rc == MW_ERR_IO);
        if (rc == MW_OK) {
            MW_CHECK(mw_tz_changed(&tz));
            MW_CHECK(mw_tz_restore(&tz) == MW_OK);
            MW_CHECK(!mw_tz_changed(&tz));
        }
    } else {
        MW_CHECK(rc == MW_ERR_NOTFOUND || rc == MW_ERR_IO);
    }

    return mw_test_failures ? 1 : 0;
}
