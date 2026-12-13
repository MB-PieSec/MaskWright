/* Local DNS forwarder. One listener, one literal upstream, plain UDP, no
 * cache. Kept deliberately dumb: M4.3 adds policy and M4.5 the encrypted
 * upstreams, and both need this data path to stay small. */

#define _DEFAULT_SOURCE /* SO_MARK */

#include <mw/dns.h>
#include <mw/mem.h>
#include <mw/nft_rules.h>
#include <mw/http.h>
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MW_DNS_UPSTREAM_WAIT_MS 2000

struct mw_dns {
    int fd;
    struct sockaddr_storage upstream;
    socklen_t upstream_len;
    struct sockaddr_storage bound; /* what the listener actually got */
    socklen_t bound_len;
    unsigned port;
    char *doh_url;
};

/* "1.2.3.4:53" or "[2001:db8::1]:53". Port 0 is only valid for listening. */
static mw_err split_spec(const char *text, char *host, size_t cap,
                         unsigned *port, int allow_zero)
{
    const char *h = text;
    const char *colon;
    size_t hlen;
    unsigned long p;
    char *end;

    if (!text || !host || cap == 0 || !port)
        return MW_ERR_INVALID;
    if (text[0] == '[') {
        const char *close = strchr(text, ']');

        if (!close || close[1] != ':')
            return MW_ERR_INVALID;
        h = text + 1;
        hlen = (size_t)(close - h);
        colon = close + 1;
    } else {
        colon = strrchr(text, ':');
        if (!colon)
            return MW_ERR_INVALID;
        hlen = (size_t)(colon - text);
    }
    if (hlen == 0 || hlen >= cap)
        return MW_ERR_INVALID;
    memcpy(host, h, hlen);
    host[hlen] = '\0';

    errno = 0;
    p = strtoul(colon + 1, &end, 10);
    if (errno != 0 || *end != '\0' || p > 65535 || (p == 0 && !allow_zero))
        return MW_ERR_INVALID;
    *port = (unsigned)p;
    return MW_OK;
}

static mw_err to_sockaddr(const char *host, unsigned port,
                          struct sockaddr_storage *ss, socklen_t *len)
{
    struct sockaddr_in *v4 = (struct sockaddr_in *)ss;
    struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)ss;

    memset(ss, 0, sizeof *ss);
    if (inet_pton(AF_INET, host, &v4->sin_addr) == 1) {
        v4->sin_family = AF_INET;
        v4->sin_port = htons((uint16_t)port);
        *len = sizeof *v4;
        return MW_OK;
    }
    if (inet_pton(AF_INET6, host, &v6->sin6_addr) == 1) {
        v6->sin6_family = AF_INET6;
        v6->sin6_port = htons((uint16_t)port);
        *len = sizeof *v6;
        return MW_OK;
    }
    return MW_ERR_INVALID;
}

mw_err mw_dns_open(const char *listen_spec, const char *upstream_spec,
                   mw_dns **out)
{
    struct sockaddr_storage up;
    socklen_t up_len;
    mw_nft_pin pin;
    char host[MW_NFT_ADDR_MAX];
    struct sockaddr_storage listen;
    socklen_t listen_len;
    socklen_t bound_len = sizeof listen;
    struct sockaddr_storage bound;
    mw_dns *dns;
    unsigned port;
    int fd;
    mw_err rc;

    if (!listen_spec || !upstream_spec || !out)
        return MW_ERR_INVALID;
    *out = NULL;
    if (mw_nft_pin_parse(upstream_spec, &pin) != MW_OK)
        return MW_ERR_INVALID;
    rc = to_sockaddr(pin.addr, pin.port, &up, &up_len);
    if (rc != MW_OK)
        return rc;
    if (split_spec(listen_spec, host, sizeof host, &port, 1) != MW_OK)
        return MW_ERR_INVALID;
    rc = to_sockaddr(host, port, &listen, &listen_len);
    if (rc != MW_OK)
        return rc;

    dns = mw_calloc(1, sizeof *dns);
    if (!dns)
        return MW_ERR_NOMEM;
    fd = socket(listen.ss_family, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        free(dns);
        return MW_ERR_IO;
    }
    if (bind(fd, (struct sockaddr *)&listen, listen_len) != 0 ||
        getsockname(fd, (struct sockaddr *)&bound, &bound_len) != 0) {
        close(fd);
        free(dns);
        return MW_ERR_IO;
    }

    dns->fd = fd;
    dns->upstream = up;
    dns->upstream_len = up_len;
    dns->bound = bound;
    dns->bound_len = bound_len;
    dns->port = bound.ss_family == AF_INET
                    ? ntohs(((struct sockaddr_in *)&bound)->sin_port)
                    : ntohs(((struct sockaddr_in6 *)&bound)->sin6_port);
    *out = dns;
    return MW_OK;
}

mw_err mw_dns_open_doh(const char *listen_spec, const char *doh_url,
                       mw_dns **out)
{
    char host[MW_NFT_ADDR_MAX];
    struct sockaddr_storage listen;
    socklen_t listen_len;
    socklen_t bound_len = sizeof listen;
    struct sockaddr_storage bound;
    mw_dns *dns;
    size_t url_len;
    unsigned port;
    int fd;

    if (!listen_spec || !doh_url || !out)
        return MW_ERR_INVALID;
    *out = NULL;
    if (strncmp(doh_url, "https://", 8) != 0)
        return MW_ERR_INVALID;
    url_len = strlen(doh_url);
    if (url_len > MW_DNS_MSG_MAX)
        return MW_ERR_RANGE;
    if (split_spec(listen_spec, host, sizeof host, &port, 1) != MW_OK)
        return MW_ERR_INVALID;
    if (to_sockaddr(host, port, &listen, &listen_len) != MW_OK)
        return MW_ERR_INVALID;

    dns = mw_calloc(1, sizeof *dns);
    if (!dns)
        return MW_ERR_NOMEM;
    dns->doh_url = mw_strdup(doh_url);
    if (!dns->doh_url) {
        free(dns);
        return MW_ERR_NOMEM;
    }
    fd = socket(listen.ss_family, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        free(dns->doh_url);
        free(dns);
        return MW_ERR_IO;
    }
    if (bind(fd, (struct sockaddr *)&listen, listen_len) != 0 ||
        getsockname(fd, (struct sockaddr *)&bound, &bound_len) != 0) {
        close(fd);
        free(dns->doh_url);
        free(dns);
        return MW_ERR_IO;
    }

    dns->fd = fd;
    dns->bound = bound;
    dns->bound_len = bound_len;
    dns->port = bound.ss_family == AF_INET
                    ? ntohs(((struct sockaddr_in *)&bound)->sin_port)
                    : ntohs(((struct sockaddr_in6 *)&bound)->sin6_port);
    *out = dns;
    return MW_OK;
}

int mw_dns_fd(const mw_dns *dns)
{
    return dns ? dns->fd : -1;
}

unsigned mw_dns_port(const mw_dns *dns)
{
    return dns ? dns->port : 0;
}

mw_err mw_dns_nameserver(const mw_dns *dns, char *out, size_t cap)
{
    const struct sockaddr_in *v4 = (const struct sockaddr_in *)&dns->bound;
    const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *)&dns->bound;
    const void *addr;

    if (!dns || !out || cap < INET6_ADDRSTRLEN)
        return MW_ERR_INVALID;
    if (dns->port != 53)
        return MW_ERR_INVALID; /* resolv.conf has no port field */
    if (v4->sin_family == AF_INET) {
        if (v4->sin_addr.s_addr == htonl(INADDR_ANY))
            return MW_ERR_INVALID;
        addr = &v4->sin_addr;
    } else if (v6->sin6_family == AF_INET6) {
        if (IN6_IS_ADDR_UNSPECIFIED(&v6->sin6_addr))
            return MW_ERR_INVALID;
        addr = &v6->sin6_addr;
    } else {
        return MW_ERR_INVALID;
    }
    return inet_ntop(dns->bound.ss_family, addr, out, (socklen_t)cap) != NULL
               ? MW_OK
               : MW_ERR_IO;
}

/* A query we are willing to forward: a header, not a response, a standard
 * opcode, and at least one question. Anything else is dropped rather than
 * answered, so this listener cannot be turned into a reflector. */
static int is_query(const unsigned char *q, size_t len)
{
    if (!q || len < 12)
        return 0;
    if ((q[2] & 0x80) != 0) /* QR: responses are not accepted */
        return 0;
    if (((q[2] >> 3) & 0x0f) != 0) /* opcode: only standard QUERY */
        return 0;
    return (q[4] << 8 | q[5]) >= 1;
}

static void mark_socket(int fd)
{
    int mark = (int)MW_FW_MARK;

    (void)setsockopt(fd, SOL_SOCKET, SO_MARK, &mark, sizeof mark);
}

/* Sends q upstream and waits for the reply. A fresh connected socket per query
 * keeps this free of state: the kernel already filters replies by address, and
 * the transaction ID is checked below because the client chose it. */
static mw_err ask_upstream(const mw_dns *dns, const unsigned char *q,
                           size_t qlen, unsigned char *reply, size_t cap,
                           size_t *rlen)
{
    if (dns->doh_url)
        return mw_http_post(dns->doh_url, "application/dns-message",
                            q, qlen, reply, cap, rlen);

    struct pollfd pfd;
    ssize_t n;
    int fd;
    int r;

    fd = socket(dns->upstream.ss_family, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return MW_ERR_IO;
    mark_socket(fd);
    if (connect(fd, (const struct sockaddr *)&dns->upstream,
                dns->upstream_len) != 0 ||
        send(fd, q, qlen, MSG_NOSIGNAL) != (ssize_t)qlen) {
        close(fd);
        return MW_ERR_IO;
    }

    pfd.fd = fd;
    pfd.events = POLLIN;
    pfd.revents = 0;
    for (;;) {
        r = poll(&pfd, 1, MW_DNS_UPSTREAM_WAIT_MS);
        if (r < 0 && errno == EINTR)
            continue;
        break;
    }
    if (r <= 0) {
        close(fd);
        return r == 0 ? MW_ERR_TIMEOUT : MW_ERR_IO;
    }
    n = recv(fd, reply, cap, MSG_TRUNC);
    close(fd);
    if (n < 0)
        return MW_ERR_IO;
    if ((size_t)n > cap)
        return MW_ERR_RANGE; /* bigger than UDP should be; never truncate one */
    if (n < 12 || (reply[2] & 0x80) == 0 || reply[0] != q[0] ||
        reply[1] != q[1])
        return MW_ERR_PARSE;
    *rlen = (size_t)n;
    return MW_OK;
}

mw_err mw_dns_handle(mw_dns *dns)
{
    struct sockaddr_storage client;
    socklen_t client_len = sizeof client;
    unsigned char q[MW_DNS_MSG_MAX];
    unsigned char reply[MW_DNS_MSG_MAX];
    size_t rlen = 0;
    ssize_t n;
    mw_err rc;

    if (!dns)
        return MW_ERR_INVALID;
    n = recvfrom(dns->fd, q, sizeof q, MSG_TRUNC,
                 (struct sockaddr *)&client, &client_len);
    if (n < 0)
        return (errno == EAGAIN || errno == EWOULDBLOCK) ? MW_OK : MW_ERR_IO;
    if ((size_t)n > sizeof q || !is_query(q, (size_t)n))
        return MW_OK; /* dropped: not something we forward */

    rc = ask_upstream(dns, q, (size_t)n, reply, sizeof reply, &rlen);
    if (rc != MW_OK)
        return rc;
    /* Best effort: a client that vanished is not an error worth reporting. */
    (void)sendto(dns->fd, reply, rlen, MSG_NOSIGNAL,
                 (struct sockaddr *)&client, client_len);
    return MW_OK;
}

void mw_dns_close(mw_dns *dns)
{
    if (!dns)
        return;
    close(dns->fd);
    free(dns->doh_url);
    mw_memzero(dns, sizeof *dns);
    free(dns);
}
