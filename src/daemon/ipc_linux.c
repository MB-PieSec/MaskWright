/* Linux Unix-domain-socket IPC. Uses SO_PEERCRED and accept4, so ask for the
 * GNU interfaces explicitly; our build is otherwise strict C99. */
#define _GNU_SOURCE

#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/mem.h>
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <time.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#define MW_IPC_HEADER   6u
#define MW_IPC_BACKLOG  16
#define MW_IPC_TIMEOUT_SEC 2
#define MW_IPC_SUN_MAX  (sizeof(((struct sockaddr_un *)0)->sun_path))

struct mw_ipc_server {
    int fd;
    char path[MW_IPC_SUN_MAX];
};

struct mw_ipc_conn {
    int fd;
    mw_ipc_peer peer;
    uint8_t *buf;
    size_t cap;
    uint8_t *out;
    size_t out_len;
    size_t out_off;
    uint8_t header[MW_IPC_HEADER];
    size_t header_used;
    uint32_t body_len;
    size_t body_used;
};

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t get_u32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static int64_t mono_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Arms the socket timeouts to what remains of the whole-message deadline,
 * so a peer trickling bytes cannot reset the clock per chunk (BUG-018).
 * Returns 0 when the deadline has already passed. */
static int arm_deadline(int fd, int64_t deadline_ms)
{
    int64_t remain = deadline_ms - mono_ms();
    struct timeval tv;

    if (remain <= 0)
        return 0;
    tv.tv_sec = (time_t)(remain / 1000);
    tv.tv_usec = (suseconds_t)((remain % 1000) * 1000);
    (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    return 1;
}

static mw_err send_all(int fd, const void *buf, size_t len, int64_t deadline_ms)
{
    const uint8_t *p = (const uint8_t *)buf;

    while (len > 0) {
        ssize_t n;

        if (!arm_deadline(fd, deadline_ms))
            return MW_ERR_TIMEOUT;
        n = send(fd, p, len, MSG_NOSIGNAL);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return MW_ERR_TIMEOUT;
            return MW_ERR_IO;
        }
        if (n == 0)
            return MW_ERR_IO;
        p += (size_t)n;
        len -= (size_t)n;
    }
    return MW_OK;
}

static mw_err recv_all(int fd, void *buf, size_t len, int64_t deadline_ms)
{
    uint8_t *p = (uint8_t *)buf;

    while (len > 0) {
        ssize_t n;

        if (!arm_deadline(fd, deadline_ms))
            return MW_ERR_TIMEOUT;
        n = recv(fd, p, len, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return MW_ERR_TIMEOUT;
            return MW_ERR_IO;
        }
        if (n == 0)
            return MW_ERR_IO; /* peer closed */
        p += (size_t)n;
        len -= (size_t)n;
    }
    return MW_OK;
}

static void read_peer(int fd, mw_ipc_peer *peer)
{
    struct ucred cred;
    socklen_t cred_len = sizeof cred;

    peer->pid = (pid_t)-1;
    peer->uid = (uid_t)-1;
    peer->gid = (gid_t)-1;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) == 0) {
        peer->pid = cred.pid;
        peer->uid = cred.uid;
        peer->gid = cred.gid;
    }
}

static mw_err conn_new(int fd, mw_ipc_conn **out)
{
    mw_ipc_conn *conn = mw_calloc(1, sizeof *conn);

    if (!conn)
        return MW_ERR_NOMEM;
    conn->fd = fd;
    read_peer(fd, &conn->peer);
    *out = conn;
    return MW_OK;
}

static void make_addr(const char *path, size_t path_len,
                      struct sockaddr_un *addr, socklen_t *addr_len)
{
    memset(addr, 0, sizeof *addr);
    addr->sun_family = AF_UNIX;
    memcpy(addr->sun_path, path, path_len + 1);
    *addr_len = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + path_len + 1);
}

mw_err mw_ipc_default_path(char *buf, size_t len)
{
    int n;

    if (!buf)
        return MW_ERR_INVALID;
    n = snprintf(buf, len, "/run/%s/daemon.sock", MW_PRODUCT_SLUG);
    if (n < 0 || (size_t)n >= len)
        return MW_ERR_RANGE;
    return MW_OK;
}

mw_err mw_ipc_server_open(const char *path, mw_ipc_server **out)
{
    struct sockaddr_un addr;
    socklen_t addr_len;
    mw_ipc_server *server;
    struct stat st;
    size_t path_len;
    int fd;
    int bound = 0;
    mode_t old_umask;

    if (!path || !out)
        return MW_ERR_INVALID;
    *out = NULL;
    path_len = strlen(path);
    if (path_len == 0 || path_len >= MW_IPC_SUN_MAX)
        return MW_ERR_RANGE;

    server = mw_calloc(1, sizeof *server);
    if (!server)
        return MW_ERR_NOMEM;
    server->fd = -1;

    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        fprintf(stderr, "%s-ipc: socket: %s\n",
                MW_PRODUCT_SLUG, strerror(errno));
        goto fail;
    }
    make_addr(path, path_len, &addr, &addr_len);

    /* Remove a stale socket from a previous run, but never delete a regular
     * file or anything else that happens to sit at the path. */
    if (lstat(path, &st) == 0) {
        if (!S_ISSOCK(st.st_mode)) {
            fprintf(stderr, "%s-ipc: %s exists and is not a socket\n",
                    MW_PRODUCT_SLUG, path);
            goto fail;
        }
        if (unlink(path) != 0) {
            fprintf(stderr, "%s-ipc: unlink stale %s: %s\n",
                    MW_PRODUCT_SLUG, path, strerror(errno));
            goto fail;
        }
    } else if (errno != ENOENT) {
        fprintf(stderr, "%s-ipc: stat %s: %s\n",
                MW_PRODUCT_SLUG, path, strerror(errno));
        goto fail;
    }
    /* Bind under a restrictive umask so the socket is never visible with
     * wider permissions than 0660, then set the mode on the fd itself
     * (never by path: a swapped symlink must not redirect a root chmod).
     * Any failure after bind removes the path again. The lstat/unlink
     * above still races a hostile replacement in a shared directory,
     * bounded by the runtime directory not being group-writable. */
    old_umask = umask(0117);
    if (bind(fd, (struct sockaddr *)&addr, addr_len) != 0) {
        fprintf(stderr, "%s-ipc: bind %s: %s\n",
                MW_PRODUCT_SLUG, path, strerror(errno));
        (void)umask(old_umask);
        goto fail;
    }
    (void)umask(old_umask);
    bound = 1;
    if (fchmod(fd, 0660) != 0) {
        fprintf(stderr, "%s-ipc: fchmod %s: %s\n",
                MW_PRODUCT_SLUG, path, strerror(errno));
        goto fail;
    }
    if (listen(fd, MW_IPC_BACKLOG) != 0) {
        fprintf(stderr, "%s-ipc: listen %s: %s\n",
                MW_PRODUCT_SLUG, path, strerror(errno));
        goto fail;
    }

    server->fd = fd;
    memcpy(server->path, path, path_len + 1);
    *out = server;
    return MW_OK;

fail:
    if (bound)
        (void)unlink(path);
    if (fd >= 0)
        close(fd);
    free(server);
    return MW_ERR_IO;
}

int mw_ipc_server_fd(const mw_ipc_server *server)
{
    return server ? server->fd : -1;
}

mw_err mw_ipc_server_accept_timeout(mw_ipc_server *server, int timeout_ms,
                                    mw_ipc_conn **out)
{
    struct pollfd pfd;
    int ready;
    int fd;
    mw_err rc;

    if (!server || !out)
        return MW_ERR_INVALID;
    *out = NULL;

    pfd.fd = server->fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    do {
        ready = poll(&pfd, 1, timeout_ms);
    } while (ready < 0 && errno == EINTR);
    if (ready == 0)
        return MW_ERR_TIMEOUT;
    if (ready < 0 || !(pfd.revents & POLLIN))
        return MW_ERR_IO;

    do {
        fd = accept4(server->fd, NULL, NULL, SOCK_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0)
        return MW_ERR_IO;

    /* The daemon already queues at most one frame per client in userspace;
     * keep the kernel send queue small too so POLLOUT backpressure applies
     * promptly instead of buffering replies for a slow reader. The kernel
     * may round/double/min-clamp the request, so this is an approximate cap;
     * the userspace one-frame queue remains the exact bound. */
    {
        int sndbuf = 4096;

        if (setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, sizeof sndbuf) !=
            0) {
            close(fd);
            return MW_ERR_IO;
        }
    }

    rc = conn_new(fd, out);
    if (rc != MW_OK)
        close(fd);
    return rc;
}

mw_err mw_ipc_server_accept(mw_ipc_server *server, mw_ipc_conn **out)
{
    return mw_ipc_server_accept_timeout(server, -1, out);
}

void mw_ipc_server_close(mw_ipc_server *server)
{
    if (!server)
        return;
    if (server->fd >= 0)
        close(server->fd);
    if (server->path[0] != '\0')
        unlink(server->path);
    free(server);
}

mw_err mw_ipc_client_connect(const char *path, mw_ipc_conn **out)
{
    struct sockaddr_un addr;
    socklen_t addr_len;
    size_t path_len;
    int fd;
    int rc;
    mw_err err;

    if (!path || !out)
        return MW_ERR_INVALID;
    *out = NULL;
    path_len = strlen(path);
    if (path_len == 0 || path_len >= MW_IPC_SUN_MAX)
        return MW_ERR_RANGE;

    fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return MW_ERR_IO;
    make_addr(path, path_len, &addr, &addr_len);

    do {
        rc = connect(fd, (struct sockaddr *)&addr, addr_len);
    } while (rc != 0 && errno == EINTR);
    if (rc != 0) {
        int saved = errno;

        close(fd);
        /* ENOENT means no daemon ever created the socket; let callers say so
         * instead of reporting a generic I/O failure. */
        return saved == ENOENT ? MW_ERR_NOTFOUND : MW_ERR_IO;
    }

    err = conn_new(fd, out);
    if (err != MW_OK)
        close(fd);
    return err;
}

int mw_ipc_conn_fd(const mw_ipc_conn *conn)
{
    return conn ? conn->fd : -1;
}

mw_err mw_ipc_conn_set_nonblocking(mw_ipc_conn *conn)
{
    int flags;

    if (!conn)
        return MW_ERR_INVALID;
    flags = fcntl(conn->fd, F_GETFL, 0);
    if (flags < 0 || fcntl(conn->fd, F_SETFL, flags | O_NONBLOCK) < 0)
        return MW_ERR_IO;
    return MW_OK;
}

int mw_ipc_conn_has_pending_output(const mw_ipc_conn *conn)
{
    return conn && conn->out_off < conn->out_len;
}

mw_err mw_ipc_conn_flush(mw_ipc_conn *conn)
{
    ssize_t n;

    if (!conn)
        return MW_ERR_INVALID;
    while (conn->out_off < conn->out_len) {
        n = send(conn->fd, conn->out + conn->out_off,
                 conn->out_len - conn->out_off, MSG_NOSIGNAL);
        if (n > 0) {
            conn->out_off += (size_t)n;
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return MW_ERR_TIMEOUT;
        return MW_ERR_IO;
    }
    free(conn->out);
    conn->out = NULL;
    conn->out_len = conn->out_off = 0;
    return MW_OK;
}

mw_err mw_ipc_conn_recv_nonblocking(mw_ipc_conn *conn, const void **body,
                                    size_t *len)
{
    ssize_t n;

    if (!conn || !body || !len)
        return MW_ERR_INVALID;
    *body = NULL;
    *len = 0;
    while (conn->header_used < sizeof conn->header) {
        n = recv(conn->fd, conn->header + conn->header_used,
                 sizeof conn->header - conn->header_used, 0);
        if (n > 0) {
            conn->header_used += (size_t)n;
            continue;
        }
        if (n == 0)
            return MW_ERR_IO;
        if (errno == EINTR)
            continue;
        return errno == EAGAIN || errno == EWOULDBLOCK ? MW_ERR_TIMEOUT : MW_ERR_IO;
    }
    if (get_u16(conn->header) != MW_IPC_VERSION)
        return MW_ERR_PARSE;
    if (conn->body_len == 0)
        conn->body_len = get_u32(conn->header + 2);
    if (conn->body_len > MW_IPC_MAX_BODY)
        return MW_ERR_RANGE;
    if ((size_t)conn->body_len > conn->cap) {
        uint8_t *grown = mw_realloc_array(conn->buf, conn->body_len ?
                                          (size_t)conn->body_len : 1, 1);
        if (!grown)
            return MW_ERR_NOMEM;
        conn->buf = grown;
        conn->cap = conn->body_len ? (size_t)conn->body_len : 1;
    }
    while (conn->body_used < (size_t)conn->body_len) {
        n = recv(conn->fd, conn->buf + conn->body_used,
                 (size_t)conn->body_len - conn->body_used, 0);
        if (n > 0) {
            conn->body_used += (size_t)n;
            continue;
        }
        if (n == 0)
            return MW_ERR_IO;
        if (errno == EINTR)
            continue;
        return errno == EAGAIN || errno == EWOULDBLOCK ? MW_ERR_TIMEOUT : MW_ERR_IO;
    }
    *body = conn->buf;
    *len = conn->body_len;
    /* Reset framing for the next frame. The body pointer stays valid until
     * the next receive call or close because conn->buf is not freed here. */
    conn->header_used = 0;
    conn->body_len = 0;
    conn->body_used = 0;
    return MW_OK;
}

const mw_ipc_peer *mw_ipc_conn_peer(const mw_ipc_conn *conn)
{
    return conn ? &conn->peer : NULL;
}

mw_err mw_ipc_conn_send(mw_ipc_conn *conn, const void *body, size_t len)
{
    uint8_t header[MW_IPC_HEADER];
    uint8_t *queued;
    mw_err rc;

    if (!conn)
        return MW_ERR_INVALID;
    if (len > MW_IPC_MAX_BODY)
        return MW_ERR_RANGE;
    if (len > 0 && !body)
        return MW_ERR_INVALID;

    put_u16(header, MW_IPC_VERSION);
    put_u32(header + 2, (uint32_t)len);
    {
        int flags = fcntl(conn->fd, F_GETFL, 0);

        if (flags < 0)
            return MW_ERR_IO;
        if (flags & O_NONBLOCK) {
            /* The queue holds at most one frame: if it is still pending, this
             * frame is dropped and must be reported as such, not as "queued". */
            if (mw_ipc_conn_has_pending_output(conn))
                return MW_ERR_BUSY;
            if (len > SIZE_MAX - MW_IPC_HEADER)
                return MW_ERR_RANGE;
            queued = mw_calloc(MW_IPC_HEADER + len, 1);
            if (!queued)
                return MW_ERR_NOMEM;
            memcpy(queued, header, MW_IPC_HEADER);
            if (len > 0)
                memcpy(queued + MW_IPC_HEADER, body, len);
            conn->out = queued;
            conn->out_len = MW_IPC_HEADER + len;
            conn->out_off = 0;
            return mw_ipc_conn_flush(conn);
        }
        {
            int64_t deadline = mono_ms() + (int64_t)MW_IPC_TIMEOUT_SEC * 1000;

            rc = send_all(conn->fd, header, sizeof header, deadline);
            if (rc != MW_OK || len == 0)
                return rc;
            return send_all(conn->fd, body, len, deadline);
        }
    }
}

mw_err mw_ipc_conn_recv(mw_ipc_conn *conn, const void **body, size_t *len)
{
    uint8_t header[MW_IPC_HEADER];
    uint32_t size;
    mw_err rc;

    if (!conn || !body || !len)
        return MW_ERR_INVALID;
    *body = NULL;
    *len = 0;

    {
        int64_t deadline = mono_ms() + (int64_t)MW_IPC_TIMEOUT_SEC * 1000;

        rc = recv_all(conn->fd, header, sizeof header, deadline);
        if (rc != MW_OK)
            return rc;
        if (get_u16(header) != MW_IPC_VERSION)
            return MW_ERR_PARSE;

        size = get_u32(header + 2);
        if (size > MW_IPC_MAX_BODY)
            return MW_ERR_RANGE;

        if ((size_t)size > conn->cap) {
            size_t want = size ? (size_t)size : 1;
            uint8_t *grown = mw_realloc_array(conn->buf, want, 1);
            if (!grown)
                return MW_ERR_NOMEM;
            conn->buf = grown;
            conn->cap = want;
        }

        if (size > 0) {
            rc = recv_all(conn->fd, conn->buf, size, deadline);
            if (rc != MW_OK)
                return rc;
        }
    }

    *body = conn->buf;
    *len = (size_t)size;
    return MW_OK;
}

void mw_ipc_conn_close(mw_ipc_conn *conn)
{
    if (!conn)
        return;
    if (conn->fd >= 0)
        close(conn->fd);
    free(conn->buf);
    free(conn->out);
    mw_memzero(conn, sizeof *conn);
    free(conn);
}
