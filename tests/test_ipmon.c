#include "mw_test.h"
#include <mw/ipmon.h>
#include <string.h>

int main(void)
{
    mw_ip_state state;
    mw_public_ip a;
    mw_public_ip b;
    mw_geo geo;
    char json[512];

    MW_CHECK(mw_ip_parse("1.2.3.4", 7, &a) == MW_OK);
    MW_CHECK(mw_ip_parse("5.6.7.8", 7, &b) == MW_OK);

    memset(&state, 0, sizeof state);
    MW_CHECK(mw_ip_event_json(&state, NULL, json, sizeof json) ==
             MW_ERR_INVALID);

    /* First observation counts as a change. */
    MW_CHECK(mw_ip_state_update(&state, &a, 100) == 1);
    MW_CHECK((state.flags & MW_IPSTATE_VALID) != 0);
    MW_CHECK(state.changed_at == 100);
    MW_CHECK_STR(state.ip.address, "1.2.3.4");

    /* Same address: no change, timestamp stays. */
    MW_CHECK(mw_ip_state_update(&state, &a, 200) == 0);
    MW_CHECK(state.changed_at == 100);

    /* Different address: change, timestamp moves. */
    MW_CHECK(mw_ip_state_update(&state, &b, 300) == 1);
    MW_CHECK(state.changed_at == 300);
    MW_CHECK_STR(state.ip.address, "5.6.7.8");

    state.tunnel = 1;
    MW_CHECK(mw_ip_event_json(&state, NULL, json, sizeof json) == MW_OK);
    MW_CHECK_STR(json,
                 "{\"event\":\"ip-changed\",\"ip\":\"5.6.7.8\",\"family\":4,"
                 "\"tunnel\":1,\"since\":300}");
    MW_CHECK(mw_ip_event_json(&state, NULL, json, 8) == MW_ERR_RANGE);
    MW_CHECK(mw_ip_event_json(&state, NULL, NULL, sizeof json) ==
             MW_ERR_INVALID);

    /* Geo fields are appended only when present. */
    memset(&geo, 0, sizeof geo);
    MW_CHECK_STR(geo.country, "");
    MW_CHECK(mw_ip_event_json(&state, &geo, json, sizeof json) == MW_OK);
    MW_CHECK(strstr(json, "country") == NULL);
    memcpy(geo.country, "DE", 3);
    memcpy(geo.city, "Munich", 7);
    memcpy(geo.timezone, "Europe/Berlin", 14);
    geo.lat = 48.137;
    geo.lon = 11.575;
    geo.has_coords = 1;
    MW_CHECK(mw_ip_event_json(&state, &geo, json, sizeof json) == MW_OK);
    MW_CHECK(strstr(json, "\"country\":\"DE\"") != NULL);
    MW_CHECK(strstr(json, "\"city\":\"Munich\"") != NULL);
    MW_CHECK(strstr(json, "\"timezone\":\"Europe/Berlin\"") != NULL);
    MW_CHECK(strstr(json, "\"loc\":\"48.137000,11.575000\"") != NULL);

    /* Argument checks. */
    MW_CHECK(mw_ip_state_update(NULL, &a, 1) == 0);
    MW_CHECK(mw_ip_state_update(&state, NULL, 1) == 0);

    return mw_test_failures ? 1 : 0;
}
