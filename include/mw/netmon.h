#ifndef MW_NETMON_H
#define MW_NETMON_H

#include <mw/err.h>
#include <stddef.h>

#define MW_IFNAME_MAX 16

typedef enum mw_iface_kind {
    MW_IFACE_OTHER = 0, /* loopback, bridges, container links, unknown */
    MW_IFACE_PHYSICAL,
    MW_IFACE_TUNNEL
} mw_iface_kind;

typedef struct mw_iface {
    char name[MW_IFNAME_MAX]; /* NUL-terminated */
    unsigned index;
    mw_iface_kind kind;
} mw_iface;

/* Name-based heuristic. Linux interface names are the only portable signal we
 * have here; flags and peer information need the kernel driver. */
mw_iface_kind mw_iface_classify(const char *name);

/* Snapshot of the current interfaces. Caller frees with mw_iface_list_free. */
mw_err mw_iface_list(mw_iface **out, size_t *count);
void mw_iface_list_free(mw_iface *list);

/* Netlink route monitor: link, address and route changes. The fd is
 * non-blocking and meant for the daemon's poll loop. */
#define MW_NET_EVENT_LINK  1u
#define MW_NET_EVENT_ADDR  2u
#define MW_NET_EVENT_ROUTE 4u

typedef struct mw_netmon mw_netmon;

mw_err mw_netmon_open(mw_netmon **out);
int mw_netmon_fd(const mw_netmon *mon);
/* Drains pending messages without blocking; ORs MW_NET_EVENT_* into events. */
mw_err mw_netmon_poll(mw_netmon *mon, unsigned *events);
void mw_netmon_close(mw_netmon *mon);

#endif /* MW_NETMON_H */
