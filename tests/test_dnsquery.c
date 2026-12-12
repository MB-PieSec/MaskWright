#include "mw_test.h"
#include <mw/dnsquery.h>
#include <string.h>

/* Handcrafted DNS responses. The parser is the security-sensitive half here
 * (replies come from the network), so every case below is byte-exact. */

static size_t put_header(unsigned char *b, unsigned ancount, unsigned rcode)
{
    memset(b, 0, 12);
    b[0] = 0x12;
    b[1] = 0x34;
    b[2] = 0x81; /* QR, recursion desired + available */
    b[3] = (unsigned char)(0x80 | rcode);
    b[5] = 1; /* one question */
    b[7] = (unsigned char)ancount;
    return 12;
}

static size_t put_question(unsigned char *b, size_t n)
{
    b[n++] = 1;
    b[n++] = 'a';
    b[n++] = 4;
    memcpy(b + n, "test", 4);
    n += 4;
    b[n++] = 0;
    b[n++] = 0; /* A */
    b[n++] = 1;
    b[n++] = 0; /* IN */
    b[n++] = 1;
    return n;
}

static size_t put_answer(unsigned char *b, size_t n, unsigned type,
                         unsigned rclass, const void *rdata, size_t rdlen)
{
    b[n++] = 0xc0; /* name: pointer to the question */
    b[n++] = 0x0c;
    b[n++] = (unsigned char)(type >> 8);
    b[n++] = (unsigned char)(type & 0xff);
    b[n++] = (unsigned char)(rclass >> 8);
    b[n++] = (unsigned char)(rclass & 0xff);
    memset(b + n, 0, 4); /* ttl */
    n += 4;
    b[n++] = (unsigned char)(rdlen >> 8);
    b[n++] = (unsigned char)(rdlen & 0xff);
    memcpy(b + n, rdata, rdlen);
    return n + rdlen;
}

static unsigned char answer[512];
static char addrs[MW_DNS_MAX_ADDRS][MW_DNS_ADDR_MAX];

int main(void)
{
    const unsigned char v4[4] = { 192, 0, 2, 7 };
    const unsigned char v4b[4] = { 192, 0, 2, 8 };
    unsigned char v6[16] = { 0x20, 0x01, 0x0d, 0xb8 };
    size_t n, count;
    unsigned char cname[8] = { 1, 'b', 4, 't', 'e', 's', 't', 0 };

    /* One A record. */
    memset(addrs, 0, sizeof addrs);
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    n = put_answer(answer, n, 1, 1, v4, sizeof v4);
    count = mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS);
    MW_CHECK(count == 1);
    MW_CHECK_STR(addrs[0], "192.0.2.7");

    /* AAAA. */
    memset(addrs, 0, sizeof addrs);
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    n = put_answer(answer, n, 28, 1, v6, sizeof v6);
    count = mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS);
    MW_CHECK(count == 1);
    MW_CHECK_STR(addrs[0], "2001:db8::");

    /* CNAME first, then the A the server recursed to. */
    memset(addrs, 0, sizeof addrs);
    n = put_header(answer, 2, 0);
    n = put_question(answer, n);
    n = put_answer(answer, n, 5, 1, cname, sizeof cname);
    n = put_answer(answer, n, 1, 1, v4, sizeof v4);
    count = mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS);
    MW_CHECK(count == 1 && strcmp(addrs[0], "192.0.2.7") == 0);

    /* Two records but room for one. */
    memset(addrs, 0, sizeof addrs);
    n = put_header(answer, 2, 0);
    n = put_question(answer, n);
    n = put_answer(answer, n, 1, 1, v4, sizeof v4);
    n = put_answer(answer, n, 1, 1, v4b, sizeof v4b);
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, 1) == 1);

    /* Class CH and a wrong-size A are ignored. */
    memset(addrs, 0, sizeof addrs);
    n = put_header(answer, 2, 0);
    n = put_question(answer, n);
    n = put_answer(answer, n, 1, 3, v4, sizeof v4);
    n = put_answer(answer, n, 1, 1, v4, 3);
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* NXDOMAIN, a query instead of a response, and a short header. */
    n = put_header(answer, 0, 3);
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);
    n = put_header(answer, 1, 0);
    answer[2] = 0x01; /* clear QR */
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);
    MW_CHECK(mw_dns_answer_addrs(answer, 11, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* Claims one answer but ends after the question: no read past the end. */
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* Truncated label in the answer name. */
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    answer[n++] = 40; /* label longer than what follows */
    answer[n++] = 'x';
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* Answer name ends in a compression pointer with no second byte. */
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    answer[n++] = 0xc0;
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* RDATA length larger than the packet. */
    n = put_header(answer, 1, 0);
    n = put_question(answer, n);
    answer[n++] = 0xc0;
    answer[n++] = 0x0c;
    answer[n++] = 0;
    answer[n++] = 1;
    answer[n++] = 0;
    answer[n++] = 1;
    memset(answer + n, 0, 4);
    n += 4;
    answer[n++] = 0;
    answer[n++] = 99; /* rdlen */
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, MW_DNS_MAX_ADDRS) == 0);

    /* Argument checks. */
    MW_CHECK(mw_dns_answer_addrs(NULL, 12, addrs, 1) == 0);
    MW_CHECK(mw_dns_answer_addrs(answer, n, NULL, 1) == 0);
    MW_CHECK(mw_dns_answer_addrs(answer, n, addrs, 0) == 0);
    MW_CHECK(mw_dns_query(NULL, addrs, 1, &count) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_query("a.test", NULL, 1, &count) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_query("a.test", addrs, 0, &count) == MW_ERR_INVALID);
    MW_CHECK(mw_dns_query("a.test", addrs, 1, NULL) == MW_ERR_INVALID);

    return mw_test_failures ? 1 : 0;
}
