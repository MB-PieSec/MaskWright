#include <mw/ipmon.h>
#include <stdio.h>
#include <string.h>

int mw_ip_state_update(mw_ip_state *state, const mw_public_ip *ip,
                       uint64_t changed_at)
{
    if (!state || !ip)
        return 0;

    if ((state->flags & MW_IPSTATE_VALID) != 0 &&
        strcmp(state->ip.address, ip->address) == 0) {
        state->ip = *ip;
        return 0;
    }

    state->ip = *ip;
    state->changed_at = changed_at;
    state->flags |= MW_IPSTATE_VALID;
    return 1;
}

mw_err mw_ip_event_json(const mw_ip_state *state, char *buf, size_t cap)
{
    int n;

    if (!state || !buf || cap == 0)
        return MW_ERR_INVALID;
    if ((state->flags & MW_IPSTATE_VALID) == 0)
        return MW_ERR_INVALID;

    n = snprintf(buf, cap,
                 "{\"event\":\"ip-changed\",\"ip\":\"%s\",\"family\":%d,"
                 "\"tunnel\":%d,\"since\":%llu}",
                 state->ip.address, (int)state->ip.family, state->tunnel,
                 (unsigned long long)state->changed_at);
    if (n < 0 || (size_t)n >= cap)
        return MW_ERR_RANGE;
    return MW_OK;
}
