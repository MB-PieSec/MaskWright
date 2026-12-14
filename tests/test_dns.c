/* The forwarder's data path, exercised over loopback with a fake upstream in a
 * forked child. No root and no outside network: two ephemeral UDP sockets on
 * 127.0.0.1 and one real query/response pair. */

#define _DEFAULT_SOURCE

#include "mw_test.h"
#include <mw/dns.h>
#include <mw/rules.h>
#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

static int open_udp(unsigned *port)
{
    struct sockaddr_in sa;
    socklen_t len = sizeof sa;
    int fd;

    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa) != 0 ||
        getsockname(fd, (struct sockaddr *)&sa, &len) != 0) {
        close(fd);
        return -1;
    }
    *port = ntohs(sa.sin_port);
    return fd;
}

/* A minimal valid query: one A question for a.test. */
static size_t make_query(unsigned char *b, unsigned id)
{
    size_t n = 12;

    memset(b, 0, 12);
    b[0] = (unsigned char)(id >> 8);
    b[1] = (unsigned char)(id & 0xff);
    b[2] = 0x01; /* recursion desired, a query */
    b[5] = 1;    /* one question */
    b[n++] = 1;
    b[n++] = 'a';
    b[n++] = 4;
    memcpy(b + n, "test", 4);
    n += 4;
    b[n++] = 0;
    b[n++] = 0;
    b[n++] = 1; /* A */
    b[n++] = 0;
    b[n++] = 1; /* IN */
    return n;
}

/* Forked fake upstream: read one datagram on fd, answer with the same message
 * marked as a response, then exit. flip_id corrupts the transaction ID so the
 * forwarder must reject it. */
static pid_t fake_upstream(int fd, int flip_id)
{
    pid_t pid = fork();

    if (pid != 0)
        return pid;
    {
        unsigned char buf[512];
        struct sockaddr_storage from;
        socklen_t from_len = sizeof from;
        struct timeval tv;
        ssize_t n;

        /* Never let a broken forwarder hang the test on waitpid. */
        tv.tv_sec = 5;
        tv.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        n = recvfrom(fd, buf, sizeof buf, 0, (struct sockaddr *)&from,
                     &from_len);

        if (n >= 12) {
            buf[2] = (unsigned char)(buf[2] | 0x80);
            if (flip_id)
                buf[0] = (unsigned char)(buf[0] ^ 0xff);
            (void)sendto(fd, buf, (size_t)n, 0, (struct sockaddr *)&from,
                         from_len);
        }
    }
    _exit(0);
}

static int wait_ok(pid_t pid)
{
    int status = 0;

    if (pid < 0 || waitpid(pid, &status, 0) != pid)
        return 0;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(void)
{
    mw_dns *dns = NULL;
    unsigned up_port = 0, listen_port = 0;
    int up = -1, client = -1;
    char up_spec[64];
    unsigned char q[512], reply[512];
    struct sockaddr_in to;
    size_t qlen;
    ssize_t n;
    pid_t pid;

    /* Argument and spec validation. */
    MW_CHECK(mw_dns_open(NULL, "127.0.0.1:53", &dns) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_open("127.0.0.1:0", NULL, &dns) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_open("127.0.0.1:0", "localhost:53", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open("127.0.0.1:0", "10.0.0.1:0", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open("127.0.0.1", "10.0.0.1:53", &dns) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_open("127.0.0.1:0", "10.0.0.1:53", &dns) == MW_OK);
    if (dns) {
        MW_CHECK(mw_dns_fd(dns) >= 0);
        MW_CHECK(mw_dns_port(dns) != 0);
        mw_dns_close(dns);
        dns = NULL;
    }

    MW_CHECK(mw_dns_open_doh(NULL, "https://resolver.test/dns-query", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_doh("127.0.0.1:0", "http://resolver.test/dns-query",
                             &dns) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_doh("127.0.0.1", "https://resolver.test/dns-query",
                             &dns) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_doh("127.0.0.1:0", "https://resolver.test/dns-query",
                             &dns) == MW_OK);
    if (dns) {
        MW_CHECK(mw_dns_fd(dns) >= 0);
        MW_CHECK(mw_dns_port(dns) != 0);
        mw_dns_close(dns);
        dns = NULL;
    }

    MW_CHECK(mw_dns_open_dot(NULL, "resolver.test:853", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_dot("127.0.0.1:0", "resolver.test", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_dot("127.0.0.1:0", "resolver.test:0", &dns) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_dns_open_dot("127.0.0.1:0", "127.0.0.1:853", &dns) ==
             MW_OK);
    if (dns) {
        MW_CHECK(mw_dns_fd(dns) >= 0);
        MW_CHECK(mw_dns_port(dns) != 0);
        mw_dns_close(dns);
        dns = NULL;
    }

    up = open_udp(&up_port);
    client = open_udp(&listen_port);
    MW_CHECK(up >= 0 && client >= 0);
    if (up < 0 || client < 0)
        return 1;

    (void)snprintf(up_spec, sizeof up_spec, "127.0.0.1:%u", up_port);
    MW_CHECK(mw_dns_open("127.0.0.1:0", up_spec, &dns) == MW_OK);
    if (!dns)
        return 1;
    MW_CHECK(mw_dns_port(dns) != up_port);

    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    to.sin_port = htons((uint16_t)mw_dns_port(dns));

    /* A valid query is forwarded and the reply comes back byte for byte. */
    qlen = make_query(q, 0xabcd);
    MW_CHECK(sendto(client, q, qlen, 0, (struct sockaddr *)&to, sizeof to) ==
             (ssize_t)qlen);
    pid = fake_upstream(up, 0);
    MW_CHECK(mw_dns_handle(dns) == MW_OK);
    MW_CHECK(wait_ok(pid));
    n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
    MW_CHECK(n == (ssize_t)qlen);
    if (n > 0) {
        MW_CHECK((reply[2] & 0x80) != 0); /* came back as a response */
        reply[2] = q[2];                  /* ignore the bit the fake set */
        MW_CHECK(memcmp(reply, q, (size_t)n) == 0);
    }

    /* A reply with the wrong transaction ID is discarded, not passed on. */
    qlen = make_query(q, 0x1234);
    MW_CHECK(sendto(client, q, qlen, 0, (struct sockaddr *)&to, sizeof to) ==
             (ssize_t)qlen);
    pid = fake_upstream(up, 1);
    MW_CHECK(mw_dns_handle(dns) == MW_ERR_PARSE);
    MW_CHECK(wait_ok(pid));
    n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
    MW_CHECK(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK));

    /* Responses, short packets and oversized ones are dropped without being
     * forwarded: the fake upstream must never see them. */
    q[2] = (unsigned char)(q[2] | 0x80);
    MW_CHECK(sendto(client, q, qlen, 0, (struct sockaddr *)&to, sizeof to) ==
             (ssize_t)qlen);
    MW_CHECK(mw_dns_handle(dns) == MW_OK);
    MW_CHECK(sendto(client, "abc", 3, 0, (struct sockaddr *)&to, sizeof to) ==
             3);
    MW_CHECK(mw_dns_handle(dns) == MW_OK);
    {
        struct pollfd p;

        p.fd = up;
        p.events = POLLIN;
        p.revents = 0;
        MW_CHECK(poll(&p, 1, 100) == 0);
    }

    /* Resolver policy (M6.4): a refused name gets REFUSED and never reaches
     * the upstream; an allowed name is still forwarded. */
    {
        mw_rule_set rules;
        mw_profile_set profiles;
        unsigned char small_q[512];
        size_t slen;

        MW_CHECK(mw_dns_set_rules(NULL, NULL, NULL, NULL, NULL) ==
                 MW_ERR_INVALID);
        memset(&rules, 0, sizeof rules);
        memset(&profiles, 0, sizeof profiles);
        MW_CHECK(mw_rules_parse(&rules, "site|blocked.test|block|\n",
                                sizeof("site|blocked.test|block|\n") - 1) ==
                 MW_OK);
        MW_CHECK(mw_dns_set_rules(dns, &rules, &profiles, "", "") == MW_OK);

        /* "blocked.test": build the query by hand (a.test helper is fixed). */
        memset(small_q, 0, 12);
        small_q[0] = 0x12;
        small_q[1] = 0x34;
        small_q[2] = 0x01;
        small_q[5] = 1;
        slen = 12;
        small_q[slen++] = 7;
        memcpy(small_q + slen, "blocked", 7);
        slen += 7;
        small_q[slen++] = 4;
        memcpy(small_q + slen, "test", 4);
        slen += 4;
        small_q[slen++] = 0;
        small_q[slen++] = 0;
        small_q[slen++] = 1; /* A */
        small_q[slen++] = 0;
        small_q[slen++] = 1; /* IN */
        MW_CHECK(sendto(client, small_q, slen, 0,
                        (struct sockaddr *)&to, sizeof to) == (ssize_t)slen);
        MW_CHECK(mw_dns_handle(dns) == MW_OK);
        n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
        MW_CHECK(n == (ssize_t)slen);
        if (n >= 12) {
            MW_CHECK((reply[0] == 0x12 && reply[1] == 0x34));
            MW_CHECK((reply[2] & 0x80) != 0);        /* response */
            MW_CHECK((reply[3] & 0x0f) == 5);        /* REFUSED */
            MW_CHECK(reply[6] == 0 && reply[7] == 0); /* no answers */
        }
        {
            struct pollfd p;

            p.fd = up;
            p.events = POLLIN;
            p.revents = 0;
            MW_CHECK(poll(&p, 1, 100) == 0); /* upstream never saw it */
        }

        /* Uppercase also matches (names are lower-cased before the check). */
        small_q[0] = 0x56;
        small_q[1] = 0x78;
        small_q[13] = 'B'; /* BLOCKED */
        MW_CHECK(sendto(client, small_q, slen, 0,
                        (struct sockaddr *)&to, sizeof to) == (ssize_t)slen);
        MW_CHECK(mw_dns_handle(dns) == MW_OK);
        n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
        MW_CHECK(n == (ssize_t)slen && (reply[3] & 0x0f) == 5);

        /* An unmatched name still forwards normally. */
        small_q[0] = 0x9a;
        small_q[1] = 0xbc;
        qlen = make_query(q, 0x9abc);
        MW_CHECK(sendto(client, q, qlen, 0, (struct sockaddr *)&to,
                        sizeof to) == (ssize_t)qlen);
        pid = fake_upstream(up, 0);
        MW_CHECK(mw_dns_handle(dns) == MW_OK);
        MW_CHECK(wait_ok(pid));
        n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
        MW_CHECK(n == (ssize_t)qlen);

        /* Clearing policy restores plain forwarding. */
        MW_CHECK(mw_dns_set_rules(dns, NULL, NULL, NULL, NULL) == MW_OK);
        small_q[0] = 0x12;
        small_q[1] = 0x34;
        small_q[13] = 'b';
        MW_CHECK(sendto(client, small_q, slen, 0,
                        (struct sockaddr *)&to, sizeof to) == (ssize_t)slen);
        pid = fake_upstream(up, 0);
        MW_CHECK(mw_dns_handle(dns) == MW_OK);
        MW_CHECK(wait_ok(pid));
        n = recv(client, reply, sizeof reply, MSG_DONTWAIT);
        MW_CHECK(n == (ssize_t)slen);
    }

    mw_dns_close(dns);
    close(up);
    close(client);
    return mw_test_failures ? 1 : 0;
}
