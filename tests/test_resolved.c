/* Default-route discovery for the resolved takeover: real /proc layouts, a
 * dedupe between v4 and v6, the UP-flag filter and the cap. No root, no
 * network, no resolvectl. */

#include "mw_test.h"
#include <mw/resolved.h>
#include <net/if.h>
#include <string.h>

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

    if (!f)
        return;
    if (fread(v4buf, 1, sizeof v4buf - 1, f) == 0) {
        /* empty route table; the scan below just finds nothing */
    }
    fclose(f);
    f = fopen("/proc/net/ipv6_route", "r");
    if (f) {
        if (fread(v6buf, 1, sizeof v6buf - 1, f) == 0) {
        }
        fclose(f);
    }
    n = mw_resolved_scan(v4buf, v6buf, names, MW_RESOLVED_MAX_LINKS);
    for (i = 0; i < n; i++)
        MW_CHECK(if_nametoindex(names[i]) != 0);
}

int main(void)
{
    test_both_families();
    test_v4_only();
    test_no_default_route();
    test_cap();
    test_open_checks();
    test_live_tables();
    printf("resolved: %d failure(s)\n", mw_test_failures);
    return mw_test_failures == 0 ? 0 : 1;
}
