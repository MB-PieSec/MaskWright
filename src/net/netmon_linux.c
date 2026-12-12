/* Linux interface enumeration and netlink route monitoring. */
#define _GNU_SOURCE

#include <mw/mem.h>
#include <mw/netmon.h>
#include <errno.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <net/if.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MW_NETMON_BUF 8192

struct mw_netmon {
    int fd;
};

static const char *const tunnel_prefixes[] = {
    "tun", "tap", "wg", "ppp", "ipsec", "vti", "gre", "sit",
    "nordlynx", "tailscale", "utun", "zt"
};

static const char *const physical_prefixes[] = {
    "eth", "en", "wl", "ww"
};

static int has_prefix(const char *name, const char *prefix)
{
    return strncmp(name, prefix, strlen(prefix)) == 0;
}

mw_iface_kind mw_iface_classify(const char *name)
{
    size_t i;

    if (!name || name[0] == '\0')
        return MW_IFACE_OTHER;
    for (i = 0; i < sizeof tunnel_prefixes / sizeof tunnel_prefixes[0]; i++) {
        if (has_prefix(name, tunnel_prefixes[i]))
            return MW_IFACE_TUNNEL;
    }
    for (i = 0; i < sizeof physical_prefixes / sizeof physical_prefixes[0];
         i++) {
        if (has_prefix(name, physical_prefixes[i]))
            return MW_IFACE_PHYSICAL;
    }
    return MW_IFACE_OTHER;
}

mw_err mw_iface_list(mw_iface **out, size_t *count)
{
    struct if_nameindex *list;
    struct if_nameindex *it;
    mw_iface *items;
    size_t n = 0;
    size_t i = 0;

    if (!out || !count)
        return MW_ERR_INVALID;
    *out = NULL;
    *count = 0;

    list = if_nameindex();
    if (!list)
        return MW_ERR_IO;
    for (it = list; it->if_index != 0; it++)
        n++;
    if (n == 0) {
        if_freenameindex(list);
        return MW_ERR_NOTFOUND;
    }

    items = mw_calloc(n, sizeof *items);
    if (!items) {
        if_freenameindex(list);
        return MW_ERR_NOMEM;
    }
    for (it = list; it->if_index != 0; it++) {
        size_t len = strlen(it->if_name);

        if (len >= sizeof items[i].name)
            continue; /* cannot happen with IFNAMSIZ, but never truncate */
        memcpy(items[i].name, it->if_name, len + 1);
        items[i].index = it->if_index;
        items[i].kind = mw_iface_classify(it->if_name);
        i++;
    }
    if_freenameindex(list);

    if (i == 0) {
        free(items);
        return MW_ERR_NOTFOUND;
    }
    *out = items;
    *count = i;
    return MW_OK;
}

void mw_iface_list_free(mw_iface *list)
{
    free(list);
}

mw_err mw_netmon_open(mw_netmon **out)
{
    struct sockaddr_nl addr;
    mw_netmon *mon;
    int fd;

    if (!out)
        return MW_ERR_INVALID;
    *out = NULL;

    fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK,
                NETLINK_ROUTE);
    if (fd < 0)
        return MW_ERR_IO;

    memset(&addr, 0, sizeof addr);
    addr.nl_family = AF_NETLINK;
    addr.nl_groups = RTMGRP_LINK | RTMGRP_IPV4_IFADDR | RTMGRP_IPV6_IFADDR |
                     RTMGRP_IPV4_ROUTE | RTMGRP_IPV6_ROUTE;
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        close(fd);
        return MW_ERR_IO;
    }

    mon = mw_calloc(1, sizeof *mon);
    if (!mon) {
        close(fd);
        return MW_ERR_NOMEM;
    }
    mon->fd = fd;
    *out = mon;
    return MW_OK;
}

int mw_netmon_fd(const mw_netmon *mon)
{
    return mon ? mon->fd : -1;
}

mw_err mw_netmon_poll(mw_netmon *mon, unsigned *events)
{
    union {
        char bytes[MW_NETMON_BUF];
        unsigned long align;
    } buf;
    unsigned seen = 0;

    if (!mon || !events)
        return MW_ERR_INVALID;

    for (;;) {
        struct nlmsghdr *nh;
        ssize_t got;
        int rem;

        got = recv(mon->fd, buf.bytes, sizeof buf.bytes, 0);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            return MW_ERR_IO;
        }
        if (got == 0)
            break;

        rem = (int)got;
        for (nh = (struct nlmsghdr *)buf.bytes; NLMSG_OK(nh, rem);
             nh = NLMSG_NEXT(nh, rem)) {
            switch (nh->nlmsg_type) {
            case RTM_NEWLINK:
            case RTM_DELLINK:
                seen |= MW_NET_EVENT_LINK;
                break;
            case RTM_NEWADDR:
            case RTM_DELADDR:
                seen |= MW_NET_EVENT_ADDR;
                break;
            case RTM_NEWROUTE:
            case RTM_DELROUTE:
                seen |= MW_NET_EVENT_ROUTE;
                break;
            default:
                break; /* NLMSG_DONE, NLMSG_ERROR, uninteresting types */
            }
        }
    }

    *events = seen;
    return MW_OK;
}

void mw_netmon_close(mw_netmon *mon)
{
    if (!mon)
        return;
    if (mon->fd >= 0)
        close(mon->fd);
    free(mon);
}
