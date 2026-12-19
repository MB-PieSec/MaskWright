#include "mw_test.h"
#include <mw/netmon.h>
#include <fcntl.h>
#include <string.h>

int main(void)
{
    mw_iface *list = NULL;
    size_t count = 0;
    mw_netmon *mon = NULL;
    unsigned events = 0;
    size_t i;
    int found_lo = 0;

    /* Name classification. */
    MW_CHECK(mw_iface_classify(NULL) == MW_IFACE_OTHER);
    MW_CHECK(mw_iface_classify("") == MW_IFACE_OTHER);
    MW_CHECK(mw_iface_classify("lo") == MW_IFACE_OTHER);
    MW_CHECK(mw_iface_classify("docker0") == MW_IFACE_OTHER);
    MW_CHECK(mw_iface_classify("br-1234") == MW_IFACE_OTHER);
    MW_CHECK(mw_iface_classify("tun0") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("tap0") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("wg0") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("ppp0") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("nordlynx") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("tailscale0") == MW_IFACE_TUNNEL);
    MW_CHECK(mw_iface_classify("eth0") == MW_IFACE_PHYSICAL);
    MW_CHECK(mw_iface_classify("enp3s0") == MW_IFACE_PHYSICAL);
    MW_CHECK(mw_iface_classify("wlp2s0") == MW_IFACE_PHYSICAL);
    MW_CHECK(mw_iface_classify("wwan0") == MW_IFACE_PHYSICAL);

    /* Enumeration: at least loopback must exist, with sane fields. */
    MW_CHECK(mw_iface_list(&list, &count) == MW_OK);
    MW_CHECK(list != NULL);
    MW_CHECK(count > 0);
    for (i = 0; i < count; i++) {
        MW_CHECK(list[i].name[0] != '\0');
        MW_CHECK(list[i].index != 0);
        MW_CHECK(list[i].kind == mw_iface_classify(list[i].name));
        if (strcmp(list[i].name, "lo") == 0) {
            found_lo = 1;
            MW_CHECK(list[i].kind == MW_IFACE_OTHER);
        }
    }
    MW_CHECK(found_lo);
    mw_iface_list_free(list);

    /* IPv6 parser: unusable address flags are skipped and later active
     * addresses are still found (BUG-045). */
    {
        char ifname[MW_IFNAME_MAX];
        char addr[64];
        const char *bad_tentative =
            "20010db800000000000000000000000a 02 40 00 40 eth0\n";
        const char *bad_optimistic =
            "20010db800000000000000000000000b 02 40 00 04 eth0\n";
        const char *bad_dad =
            "20010db800000000000000000000000c 02 40 00 08 eth0\n";
        const char *bad_deprecated =
            "20010db800000000000000000000000d 02 40 00 20 eth0\n";
        const char *mixed =
            "20010db800000000000000000000000a 02 40 00 40 eth0\n"
            "20010db8000000000000000000000002 07 40 00 00  wg0\n";
        const char *permanent =
            "20010db8000000000000000000000003 02 40 00 80 eth0\n";
        const char *temporary =
            "20010db8000000000000000000000004 02 40 00 01 eth0\n";

        MW_CHECK(mw_iface_ipv6_scan(bad_tentative, ifname, sizeof ifname,
                                    addr, sizeof addr) == 0);
        MW_CHECK(mw_iface_ipv6_scan(bad_optimistic, ifname, sizeof ifname,
                                    addr, sizeof addr) == 0);
        MW_CHECK(mw_iface_ipv6_scan(bad_dad, ifname, sizeof ifname, addr,
                                    sizeof addr) == 0);
        MW_CHECK(mw_iface_ipv6_scan(bad_deprecated, ifname, sizeof ifname,
                                    addr, sizeof addr) == 0);
        MW_CHECK(mw_iface_ipv6_scan(mixed, ifname, sizeof ifname, addr,
                                    sizeof addr) == 1);
        MW_CHECK_STR(ifname, "wg0");
        MW_CHECK_STR(addr, "2001:db8::2");
        MW_CHECK(mw_iface_ipv6_scan(permanent, ifname, sizeof ifname, addr,
                                    sizeof addr) == 1);
        MW_CHECK_STR(addr, "2001:db8::3");
        MW_CHECK(mw_iface_ipv6_scan(temporary, ifname, sizeof ifname, addr,
                                    sizeof addr) == 1);
        MW_CHECK_STR(addr, "2001:db8::4");
    }

    /* Argument checks. */
    MW_CHECK(mw_iface_list(NULL, &count) == MW_ERR_INVALID);
    MW_CHECK(mw_iface_list(&list, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_netmon_fd(NULL) == -1);

    /* Monitor: opens unprivileged, is non-blocking, and drains cleanly. */
    MW_CHECK(mw_netmon_open(&mon) == MW_OK);
    MW_CHECK(mon != NULL);
    MW_CHECK(mw_netmon_fd(mon) >= 0);
    MW_CHECK((fcntl(mw_netmon_fd(mon), F_GETFL) & O_NONBLOCK) != 0);
    MW_CHECK(mw_netmon_poll(mon, &events) == MW_OK);
    MW_CHECK((events & ~(MW_NET_EVENT_LINK | MW_NET_EVENT_ADDR |
                         MW_NET_EVENT_ROUTE)) == 0);
    MW_CHECK(mw_netmon_poll(NULL, &events) == MW_ERR_INVALID);
    MW_CHECK(mw_netmon_poll(mon, NULL) == MW_ERR_INVALID);
    mw_netmon_close(mon);
    mw_netmon_close(NULL);

    return mw_test_failures ? 1 : 0;
}
