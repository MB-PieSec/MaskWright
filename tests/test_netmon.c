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
