/* Default-route discovery for the resolved takeover: real /proc layouts, a
 * dedupe between v4 and v6, the UP-flag filter and the cap. No root, no
 * network, no resolvectl. */

#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/resolved.h>
#include <net/if.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef MW_TEST_TMP_DIR
#error "MW_TEST_TMP_DIR must be defined by CMake"
#endif

/* /proc/net/route as the kernel prints it: hex, destination 0 + mask 0 is the
 * default route. The header, a subnet route and a down default must be ignored. */
static const char v4[] =
    "Iface\tDestination\tGateway \tFlags\tRefCnt\tUse\tMetric\tMask\t\tMTU"
    "\tWindow\tIRTT\n"
    "eth0\t00000000\t0102A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n"
    "eth0\t0002A8C0\t00000000\t0001\t0\t0\t100\t00FFFFFF\t0\t0\t0\n"
    "eth0\t00000000\t00000000\t0000\t0\t0\t200\t00000000\t0\t0\t0\n"
    "tun0\t00000000\t00000000\t0003\t0\t0\t50\t00000000\t0\t0\t0\n";

/* /proc/net/ipv6_route: destination :: with prefix length 00 is the v6 default.
 * The last line is the throw route systemd-networkd installs for ::/0 (not UP,
 * on lo): the daemon must not treat it as a default route. */
static const char v6[] =
    "00000000000000000000000000000000 00 00000000000000000000000000000000"
    " 00 20010db8000000000000000000000002 00000400 00000001 00000000"
    " 00000003     eth0\n"
    "20010db8000000000000000000000000 40 00000000000000000000000000000000"
    " 00 00000000000000000000000000000000 00000400 00000001 00000000"
    " 00010000     eth0\n"
    "00000000000000000000000000000000 00 00000000000000000000000000000000"
    " 00 00000000000000000000000000000000 00000400 00000001 00000000"
    " 00000001     tun0\n"
    "00000000000000000000000000000000 00 00000000000000000000000000000000"
    " 00 00000000000000000000000000000000 ffffffff 00000001 00000000"
    " 00200200       lo\n";

static void test_both_families(void)
{
    char names[8][MW_IFNAME_MAX];
    size_t n = mw_resolved_scan(v4, v6, names, 8);

    /* eth0 (v4 default) and tun0 (v6 default); eth0 again from v6 is a dupe. */
    MW_CHECK(n == 2);
    MW_CHECK_STR(names[0], "eth0");
    MW_CHECK_STR(names[1], "tun0");
}

static void test_v4_only(void)
{
    char names[8][MW_IFNAME_MAX];
    size_t n = mw_resolved_scan(v4, NULL, names, 8);

    MW_CHECK(n == 2);
    MW_CHECK_STR(names[0], "eth0");
    MW_CHECK_STR(names[1], "tun0");
}

static void test_no_default_route(void)
{
    char names[8][MW_IFNAME_MAX];

    MW_CHECK(mw_resolved_scan("", "", names, 8) == 0);
    MW_CHECK(mw_resolved_scan(NULL, NULL, names, 8) == 0);
    MW_CHECK(mw_resolved_scan("bad\n\nnonsense 1 2\n", NULL, names, 8) == 0);
    /* The throw route on its own is not a default route. */
    MW_CHECK(mw_resolved_scan(NULL, v6, names, 8) == 2);
}

static void test_cap(void)
{
    char names[1][MW_IFNAME_MAX];
    size_t n = mw_resolved_scan(v4, v6, names, 1);

    MW_CHECK(n == 1);
    MW_CHECK_STR(names[0], "eth0");
}

static void test_open_checks(void)
{
    mw_resolved *r = NULL;

    MW_CHECK(mw_resolved_open(NULL, &r) == MW_ERR_INVALID);
    MW_CHECK(r == NULL);
    MW_CHECK(mw_resolved_open("", &r) == MW_ERR_INVALID);
    MW_CHECK(mw_resolved_open("127.0.0.1", &r) == MW_OK);
    MW_CHECK(r != NULL);
    /* No link was applied, so reverting is a no-op, not an error. */
    MW_CHECK(mw_resolved_revert(r) == MW_OK);
    MW_CHECK(mw_resolved_apply(NULL, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_resolved_revert(NULL) == MW_ERR_INVALID);
    mw_resolved_close(r);
    mw_resolved_close(NULL);
}

/* The real /proc tables on the machine running the tests: a wrong column or
 * width would produce a hex string instead of an interface name, so every
 * parsed name must resolve to a live interface. Skipped where /proc is absent. */
static void test_live_tables(void)
{
    char v4buf[8192] = "";
    char v6buf[8192] = "";
    char names[MW_RESOLVED_MAX_LINKS][MW_IFNAME_MAX];
    size_t n;
    size_t i;
    FILE *f = fopen("/proc/net/route", "r");

    if (!f) {
        printf("resolved: SKIP live /proc route tables (not readable here)\n");
        return;
    }
    if (fread(v4buf, 1, sizeof v4buf - 1, f) == 0) {
        printf("resolved: SKIP live /proc/net/route (empty or unreadable)\n");
    }
    fclose(f);
    f = fopen("/proc/net/ipv6_route", "r");
    if (f) {
        if (fread(v6buf, 1, sizeof v6buf - 1, f) == 0) {
            /* IPv6 may be absent or quiet; fixture tests cover the parser. */
        }
        fclose(f);
    }
    if (v4buf[0] == '\0' && v6buf[0] == '\0') {
        printf("resolved: SKIP live /proc route scan (no live tables)\n");
        return;
    }
    n = mw_resolved_scan(v4buf, v6buf, names, MW_RESOLVED_MAX_LINKS);
    if (n == 0)
        printf("resolved: SKIP live default-route check (no default routes in live tables)\n");
    for (i = 0; i < n; i++)
        MW_CHECK(if_nametoindex(names[i]) != 0);
}

/* Apply at the link cap (BUG-042): a full handle presented with a disjoint
 * set of default-route links must not write past links[MW_RESOLVED_MAX].
 * Uses a fake resolvectl (exit 0) and crafted tables. */
static void build_table(char *buf, size_t cap, const char *prefix)
{
    size_t used = 0;
    int i, n;

    n = snprintf(buf, cap, "Iface\tDestination\tGateway\tFlags\tRefCnt\tUse"
                           "\tMetric\tMask\tMTU\tWindow\tIRTT\n");
    if (n < 0)
        return;
    used = (size_t)n;
    for (i = 0; i < MW_RESOLVED_MAX_LINKS; i++) {
        n = snprintf(buf + used, cap - used,
                     "%s%02d\t00000000\t0101A8C0\t0003\t0\t0\t100\t"
                     "00000000\t0\t0\t0\n",
                     prefix, i);
        if (n < 0 || (size_t)n >= cap - used)
            return;
        used += (size_t)n;
    }
}

static void test_apply_at_cap(void)
{
    char tmpl[PATH_MAX];
    char script[512];
    char calls[512];
    char newpath[1024];
    char v4a[8192], v4b[8192];
    const char *old_path = getenv("PATH");
    char *saved_path = NULL;
    mw_resolved *r = NULL;
    unsigned changed = 99;
    FILE *f;
    int n;

    if (old_path) {
        size_t len = strlen(old_path) + 1;

        saved_path = malloc(len);
        MW_CHECK(saved_path != NULL);
        if (saved_path)
            memcpy(saved_path, old_path, len);
    }
    n = snprintf(tmpl, sizeof tmpl, "%s/resolved-test-XXXXXX",
                 MW_TEST_TMP_DIR);
    MW_CHECK(n > 0 && (size_t)n < sizeof tmpl);
    MW_CHECK(mkdtemp(tmpl) != NULL);
    n = snprintf(script, sizeof script, "%s/resolvectl", tmpl);
    MW_CHECK(n > 0 && (size_t)n < sizeof script);
    n = snprintf(calls, sizeof calls, "%s/calls.log", tmpl);
    MW_CHECK(n > 0 && (size_t)n < sizeof calls);
    f = fopen(script, "w");
    MW_CHECK(f != NULL);
    if (f) {
        MW_CHECK(fprintf(f, "#!/bin/sh\nprintf '%%s\\n' \"$*\" >> '%s'\nexit 0\n",
                         calls) > 0);
        MW_CHECK(fclose(f) == 0);
    }
    MW_CHECK(chmod(script, 0755) == 0);
    n = snprintf(newpath, sizeof newpath, "%s:%s", tmpl,
                 saved_path ? saved_path : "/usr/bin:/bin");
    MW_CHECK(n > 0 && (size_t)n < sizeof newpath);
    MW_CHECK(setenv("PATH", newpath, 1) == 0);

    build_table(v4a, sizeof v4a, "eth");
    build_table(v4b, sizeof v4b, "wlan");
    MW_CHECK(mw_resolved_open("127.0.0.1", &r) == MW_OK);
    MW_CHECK(r != NULL);
    if (r) {
        MW_CHECK(mw_resolved_apply_tables(r, v4a, NULL, &changed) == MW_OK);
        MW_CHECK(changed == MW_RESOLVED_MAX_LINKS);
        changed = 99;
        MW_CHECK(mw_resolved_apply_tables(r, v4b, NULL, &changed) == MW_OK);
        MW_CHECK(changed == 0);
        MW_CHECK(mw_resolved_revert(r) == MW_OK);
        {
            char line[256];
            int wlan_dns = 0;
            int eth_revert = 0;
            FILE *logf = fopen(calls, "r");

            MW_CHECK(logf != NULL);
            if (logf) {
                while (fgets(line, sizeof line, logf) != NULL) {
                    if (strncmp(line, "dns wlan", 8) == 0)
                        wlan_dns++;
                    if (strncmp(line, "revert eth", 10) == 0)
                        eth_revert++;
                }
                MW_CHECK(fclose(logf) == 0);
            }
            MW_CHECK(wlan_dns == 0);
            MW_CHECK(eth_revert == MW_RESOLVED_MAX_LINKS);
        }
        mw_resolved_close(r);
    }
    if (saved_path) {
        MW_CHECK(setenv("PATH", saved_path, 1) == 0);
        free(saved_path);
    }
    (void)unlink(script);
    (void)rmdir(tmpl);
}

/* Counts the log lines that start with prefix. */
static int count_calls(const char *path, const char *prefix)
{
    char line[256];
    int found = 0;
    FILE *f = fopen(path, "r");

    if (!f)
        return 0;
    while (fgets(line, sizeof line, f) != NULL) {
        if (strncmp(line, prefix, strlen(prefix)) == 0)
            found++;
    }
    fclose(f);
    return found;
}

/* A failed "resolvectl revert" must not be forgotten: the link stays in the
 * handle and the next revert retries it. */
static void test_revert_retry(void)
{
    static const char table[] =
        "Iface\tDestination\tGateway\tFlags\tRefCnt\tUse\tMetric\tMask\tMTU"
        "\tWindow\tIRTT\n"
        "eth0\t00000000\t0101A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n"
        "eth1\t00000000\t0101A8C0\t0003\t0\t0\t100\t00000000\t0\t0\t0\n";
    char tmpl[PATH_MAX];
    char script[512];
    char calls[512];
    char newpath[1024];
    const char *old_path = getenv("PATH");
    char *saved_path = NULL;
    mw_resolved *r = NULL;
    unsigned changed = 99;
    FILE *f;
    int n;

    if (old_path) {
        size_t len = strlen(old_path) + 1;

        saved_path = malloc(len);
        MW_CHECK(saved_path != NULL);
        if (saved_path)
            memcpy(saved_path, old_path, len);
    }
    n = snprintf(tmpl, sizeof tmpl, "%s/resolved-retry-XXXXXX",
                 MW_TEST_TMP_DIR);
    MW_CHECK(n > 0 && (size_t)n < sizeof tmpl);
    MW_CHECK(mkdtemp(tmpl) != NULL);
    n = snprintf(script, sizeof script, "%s/resolvectl", tmpl);
    MW_CHECK(n > 0 && (size_t)n < sizeof script);
    n = snprintf(calls, sizeof calls, "%s/calls.log", tmpl);
    MW_CHECK(n > 0 && (size_t)n < sizeof calls);
    f = fopen(script, "w");
    MW_CHECK(f != NULL);
    if (f) {
        /* Only the revert of eth1 fails, and only while the env var is set. */
        MW_CHECK(fprintf(f,
                         "#!/bin/sh\nprintf '%%s\\n' \"$*\" >> '%s'\n"
                         "[ \"$1\" = revert ] && [ \"$2\" = eth1 ] && "
                         "[ -n \"$MW_RESOLVECTL_FAIL\" ] && exit 1\nexit 0\n",
                         calls) > 0);
        MW_CHECK(fclose(f) == 0);
    }
    MW_CHECK(chmod(script, 0755) == 0);
    n = snprintf(newpath, sizeof newpath, "%s:%s", tmpl,
                 saved_path ? saved_path : "/usr/bin:/bin");
    MW_CHECK(n > 0 && (size_t)n < sizeof newpath);
    MW_CHECK(setenv("PATH", newpath, 1) == 0);
    MW_CHECK(unsetenv("MW_RESOLVECTL_FAIL") == 0);

    MW_CHECK(mw_resolved_open("127.0.0.1", &r) == MW_OK);
    MW_CHECK(r != NULL);
    if (r) {
        MW_CHECK(mw_resolved_apply_tables(r, table, NULL, &changed) == MW_OK);
        MW_CHECK(changed == 2);

        MW_CHECK(mw_resolved_link_count(r) == 2);
        MW_CHECK(setenv("MW_RESOLVECTL_FAIL", "1", 1) == 0);
        MW_CHECK(mw_resolved_revert(r) == MW_ERR_IO);
        MW_CHECK(mw_resolved_link_count(r) == 1);
        MW_CHECK(count_calls(calls, "revert eth0") == 1);
        MW_CHECK(count_calls(calls, "revert eth1") == 1);

        /* Failure removed: the retry covers the link that was kept. */
        MW_CHECK(unsetenv("MW_RESOLVECTL_FAIL") == 0);
        MW_CHECK(mw_resolved_revert(r) == MW_OK);
        MW_CHECK(mw_resolved_link_count(r) == 0);
        MW_CHECK(count_calls(calls, "revert eth0") == 1);
        MW_CHECK(count_calls(calls, "revert eth1") == 2);

        /* Nothing is left to revert, so a third call runs nothing. */
        MW_CHECK(mw_resolved_revert(r) == MW_OK);
        MW_CHECK(count_calls(calls, "revert eth0") == 1);
        MW_CHECK(count_calls(calls, "revert eth1") == 2);
        mw_resolved_close(r);
    }
    if (saved_path) {
        MW_CHECK(setenv("PATH", saved_path, 1) == 0);
        free(saved_path);
    }
    (void)unlink(script);
    (void)unlink(calls);
    (void)rmdir(tmpl);
}

int main(void)
{
    test_both_families();
    test_v4_only();
    test_no_default_route();
    test_cap();
    test_open_checks();
    test_live_tables();
    test_apply_at_cap();
    test_revert_retry();
    printf("resolved: %d failure(s)\n", mw_test_failures);
    return mw_test_failures == 0 ? 0 : 1;
}
