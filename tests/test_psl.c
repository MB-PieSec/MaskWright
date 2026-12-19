/* PSL registrable-domain extraction (M7.2): the algorithm's corner cases from
 * publicsuffix.org's test suite plus this app's contract (lower case in and
 * out, A-labels only, rejection instead of guessing). */
#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/psl.h>
#include <stdio.h>
#include <string.h>

#ifndef MW_TEST_DATA_DIR
#error MW_TEST_DATA_DIR must name the test data directory
#endif

/* Runs the official publicsuffix.org suite (tests/data/psl_tests.txt,
 * public domain): "input output" per line, "null" for "must fail". */
static int untouched(const char *buf, size_t cap)
{
    size_t i;

    for (i = 0; i < cap; i++) {
        if (buf[i] != 'x')
            return 0;
    }
    return 1;
}

static void check_suite(void)
{
    FILE *fh = fopen(MW_TEST_DATA_DIR "/psl_tests.txt", "r");
    char line[512];
    int cases = 0;
    int malformed = 0;

    MW_CHECK(fh != NULL);
    if (!fh)
        return;
    while (fgets(line, sizeof line, fh)) {
        char host[256];
        char want[256];
        char out[256];
        size_t i;

        if (line[0] == '/' || line[0] == '\n' || line[0] == '\r')
            continue;
        if (line[0] == '\0')
            continue;
        if (sscanf(line, "%255s %255s", host, want) != 2) {
            fprintf(stderr, "psl suite: malformed fixture line: %s\n", line);
            malformed++;
            continue;
        }
        if (strcmp(host, "null") == 0)
            continue; /* "null input" case: covered by explicit checks */
        /* U-label lines: this API demands A-labels by contract, so they must
         * fail (the same names in punycode are exercised further down in the
         * suite and must pass). */
        {
            const unsigned char *p = (const unsigned char *)host;
            int u_label = 0;

            for (; *p; p++)
                if (*p > 0x7f)
                    u_label = 1;
            if (u_label) {
                cases++;
                memset(out, 'x', sizeof out);
                MW_CHECK(mw_psl_registrable(host, out, sizeof out) ==
                         MW_PSL_ERR);
                MW_CHECK(untouched(out, sizeof out));
                continue;
            }
        }
        cases++;
        memset(out, 'x', sizeof out);
        if (strcmp(want, "null") == 0) {
            MW_CHECK(mw_psl_registrable(host, out, sizeof out) == MW_PSL_ERR);
            MW_CHECK(untouched(out, sizeof out));
            continue;
        }
        /* The suite mixes case; this API lower-cases its input, so the
         * expectation is lower-cased for the comparison only. */
        for (i = 0; want[i]; i++)
            if (want[i] >= 'A' && want[i] <= 'Z')
                want[i] = (char)(want[i] - 'A' + 'a');
        if (mw_psl_registrable(host, out, sizeof out) != MW_PSL_OK) {
            fprintf(stderr, "%s:%d: suite: \"%s\" rejected, wanted \"%s\"\n",
                    __FILE__, __LINE__, host, want);
            mw_test_failures++;
            continue;
        }
        MW_CHECK_STR(out, want);
    }
    (void)fclose(fh);
    fprintf(stderr, "suite cases: %d\n", cases);
    MW_CHECK(cases > 60);
    MW_CHECK(malformed == 0);
}

/* Checks one case: the registrable domain must come out exactly as want
 * ("" means MW_PSL_ERR is expected, out must be untouched then). */
static void check(const char *host, const char *want)
{
    char out[256];

    memset(out, 'x', sizeof out); /* sentinel: failure must not touch it */
    if (want[0] == '\0') {
        MW_CHECK(mw_psl_registrable(host, out, sizeof out) == MW_PSL_ERR);
        MW_CHECK(untouched(out, sizeof out));
        return;
    }
    if (mw_psl_registrable(host, out, sizeof out) != MW_PSL_OK) {
        fprintf(stderr, "%s:%d: \"%s\" rejected, wanted \"%s\"\n", __FILE__,
                __LINE__, host, want);
        mw_test_failures++;
        return;
    }
    MW_CHECK_STR(out, want);
}

int main(void)
{
    MW_CHECK(mw_psl_rule_count() > 0);
    check_suite();
    MW_CHECK(mw_psl_version() != NULL && mw_psl_version()[0] != '\0');

    /* Plain cases. */
    check("example.com", "example.com");
    check("www.example.com", "example.com");
    check("a.b.c.example.com", "example.com");
    check("EXAMPLE.COM", "example.com");
    check("WwW.ExAmPlE.CoM", "example.com");

    /* Multi-label suffixes: co.uk, com.au. */
    check("example.co.uk", "example.co.uk");
    check("www.example.co.uk", "example.co.uk");
    check("co.uk", "");          /* a suffix alone is not registrable */
    check("example.com.au", "example.com.au");
    check("a.b.example.com.au", "example.com.au");

    /* PRIVATE section: github.io is a suffix, its subdomains are sites. */
    check("my-blog.github.io", "my-blog.github.io");
    check("example.github.io", "example.github.io");
    check("a.b.github.io", "b.github.io");
    check("github.io", "");
    check("user.appspot.com", "user.appspot.com");

    /* Wildcard rules: the star itself is part of the public suffix, so a
     * site under "*.sch.uk" needs four labels. */
    check("b.sch.uk", "");
    check("a.b.sch.uk", "a.b.sch.uk");
    check("x.y.z.sch.uk", "y.z.sch.uk");
    check("kawasaki.jp", "");
    check("town.kawasaki.jp", "");
    check("abc.town.kawasaki.jp", "abc.town.kawasaki.jp");
    check("city.kawasaki.jp", "city.kawasaki.jp"); /* exception rule */
    check("www.city.kawasaki.jp", "city.kawasaki.jp");
    check("a.city.kawasaki.jp", "city.kawasaki.jp");

    /* Exception rule !www.ck (a real PSL entry). */
    check("www.ck", "www.ck");
    check("a.www.ck", "www.ck");
    check("bar.foo.www.ck", "www.ck");
    check("other.ck", ""); /* *.ck: the star takes one label */
    check("a.other.ck", "a.other.ck");

    /* IDN TLD, A-label form. */
    check("пример.xn--p1ai", "");              /* U-labels are rejected */
    check("xn--e1afmkfd.xn--p1ai", "xn--e1afmkfd.xn--p1ai");
    check("www.xn--e1afmkfd.xn--p1ai", "xn--e1afmkfd.xn--p1ai");

    /* Underscore labels (SRV, DKIM records) still resolve to their domain. */
    check("_dmarc.example.com", "example.com");
    check("_sip._tcp.example.co.uk", "example.co.uk");

    /* Malformed names. */
    check("", "");
    check(".", "");
    check("example.com.", "");   /* trailing dot: not this API's input */
    check("example..com", "");
    check(".example.com", "");
    check("example.com..", "");
    check("-example.com", "");
    check("example-.com", "");
    check("exa mple.com", "");
    {
        char long_host[300];

        memset(long_host, 'a', sizeof long_host - 1);
        long_host[sizeof long_host - 1] = '\0';
        check(long_host, "");
        memset(long_host, 'a', 70);
        long_host[69] = '\0';
        check(long_host, "");     /* one over-long label */
    }
    /* A non-ASCII byte (U-label) and a control byte. */
    check("пример.com", "");
    check("exa\tmple.com", "");

    /* Cap handling: "example.co.uk" needs 14 bytes with its NUL, so 13 fails
     * and 14 succeeds; a failed call must leave out untouched. */
    {
        char out[32];

        memset(out, 'x', sizeof out);
        MW_CHECK(mw_psl_registrable("www.example.co.uk", out, 13) ==
                 MW_PSL_ERR);
        MW_CHECK(untouched(out, sizeof out));
        MW_CHECK(mw_psl_registrable("www.example.co.uk", out, 14) == MW_PSL_OK);
        MW_CHECK_STR(out, "example.co.uk");
    }

    /* NULL / zero arguments. */
    {
        char out[8];

        memset(out, 'x', sizeof out);
        MW_CHECK(mw_psl_registrable(NULL, out, sizeof out) == MW_PSL_ERR);
        MW_CHECK(untouched(out, sizeof out));
        MW_CHECK(mw_psl_registrable("example.com", NULL, sizeof out) ==
                 MW_PSL_ERR);
        MW_CHECK(mw_psl_registrable("example.com", out, 0) == MW_PSL_ERR);
        MW_CHECK(untouched(out, sizeof out));
    }

    if (mw_test_failures)
        fprintf(stderr, "%d failure(s)\n", mw_test_failures);
    else
        printf("psl: all checks passed\n");
    return mw_test_failures != 0;
}
