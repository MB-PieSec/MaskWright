#ifndef MW_IPMON_H
#define MW_IPMON_H

#include <mw/err.h>
#include <mw/geo.h>
#include <mw/ipcheck.h>
#include <stddef.h>
#include <stdint.h>

/* What the daemon knows about the current public IP. */
#define MW_IPSTATE_VALID 1u

typedef struct mw_ip_state {
    mw_public_ip ip;
    uint64_t changed_at; /* unix time the current address was first seen */
    unsigned flags;      /* MW_IPSTATE_VALID once an address is known */
    int tunnel;          /* a tunnel interface exists (presence, not routing) */
} mw_ip_state;

/* Records a new observation. Returns 1 if the address changed (or this is the
 * first address), 0 if it is the same. changed_at only moves on change. */
int mw_ip_state_update(mw_ip_state *state, const mw_public_ip *ip,
                       uint64_t changed_at);

/* Formats the unsolicited IPC event body for the current state. Geo fields are
 * added when geo is non-NULL and carries data. Returns MW_ERR_RANGE when cap
 * is too small. */
mw_err mw_ip_event_json(const mw_ip_state *state, const mw_geo *geo,
                        char *buf, size_t cap);

#endif /* MW_IPMON_H */
