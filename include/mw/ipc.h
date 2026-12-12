#ifndef MW_IPC_H
#define MW_IPC_H

#include <mw/err.h>
#include <stddef.h>
#include <sys/types.h>

/* Wire format per frame: version (2 bytes, big-endian) +
 * body length (4 bytes, big-endian) + body bytes. The body is opaque at this
 * layer; JSON parsing and validation live above it. */
#define MW_IPC_VERSION  1
#define MW_IPC_MAX_BODY (64u * 1024u)

typedef struct mw_ipc_server mw_ipc_server;
typedef struct mw_ipc_conn mw_ipc_conn;

/* Credentials of the process at the other end (SO_PEERCRED). */
typedef struct mw_ipc_peer {
    pid_t pid;
    uid_t uid;
    gid_t gid;
} mw_ipc_peer;

/* Writes the default socket path (/run/<product>/daemon.sock) into buf. */
mw_err mw_ipc_default_path(char *buf, size_t len);

/* Server: binds a Unix stream socket at path (removing a stale one first),
 * mode 0660, and listens. The caller owns the containing directory. */
mw_err mw_ipc_server_open(const char *path, mw_ipc_server **out);
int mw_ipc_server_fd(const mw_ipc_server *server);
mw_err mw_ipc_server_accept(mw_ipc_server *server, mw_ipc_conn **out);
void mw_ipc_server_close(mw_ipc_server *server);

/* Client: connects to an existing server. */
mw_err mw_ipc_client_connect(const char *path, mw_ipc_conn **out);

/* Connections (either side). recv returns a pointer into the connection that
 * stays valid until the next recv or close on that connection. Both directions
 * time out after a couple of seconds (MW_ERR_TIMEOUT), so a silent peer cannot
 * stall the daemon. */
int mw_ipc_conn_fd(const mw_ipc_conn *conn);
const mw_ipc_peer *mw_ipc_conn_peer(const mw_ipc_conn *conn);
mw_err mw_ipc_conn_send(mw_ipc_conn *conn, const void *body, size_t len);
mw_err mw_ipc_conn_recv(mw_ipc_conn *conn, const void **body, size_t *len);
void mw_ipc_conn_close(mw_ipc_conn *conn);

#endif /* MW_IPC_H */
