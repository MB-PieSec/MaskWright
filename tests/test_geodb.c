#include "mw_test.h"
#include <mw/geodb.h>
#include <stdio.h>
#include <string.h>

#define DB_PATH MW_TEST_GEO_DB

int main(void)
{
    mw_geodb *db = NULL;
    mw_geo geo;
    char missing[512];

    MW_CHECK(mw_geodb_open(NULL, &db) == MW_ERR_INVALID);
    MW_CHECK(mw_geodb_open(DB_PATH, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_geodb_lookup(NULL, "1.2.3.4", &geo) == MW_ERR_INVALID);

    snprintf(missing, sizeof missing, "%s/does-not-exist.mmdb",
             MW_TEST_TMP_DIR);
    MW_CHECK(mw_geodb_open(missing, &db) == MW_ERR_IO);
    MW_CHECK(db == NULL);
    MW_CHECK(mw_geodb_lookup(NULL, "1.2.3.4", &geo) == MW_ERR_INVALID);
    mw_geodb_close(NULL);

    MW_CHECK(mw_geodb_open(DB_PATH, &db) == MW_OK);
    MW_CHECK(db != NULL);

    /* IPv4 with city, region, timezone and coordinates. */
    MW_CHECK(mw_geodb_lookup(db, "2.125.160.216", &geo) == MW_OK);
    MW_CHECK_STR(geo.country, "GB");
    MW_CHECK_STR(geo.region, "England");
    MW_CHECK_STR(geo.city, "Boxford");
    MW_CHECK_STR(geo.timezone, "Europe/London");
    MW_CHECK(geo.has_coords == 1);
    MW_CHECK(geo.lat > 51.7499 && geo.lat < 51.7501);
    MW_CHECK(geo.lon > -1.2501 && geo.lon < -1.2499);

    /* UTF-8 region name passes through unchanged. */
    MW_CHECK(mw_geodb_lookup(db, "89.160.20.112", &geo) == MW_OK);
    MW_CHECK_STR(geo.country, "SE");
    MW_CHECK_STR(geo.region, "Östergötland County");
    MW_CHECK_STR(geo.city, "Linköping");
    MW_CHECK_STR(geo.timezone, "Europe/Stockholm");

    MW_CHECK(mw_geodb_lookup(db, "216.160.83.56", &geo) == MW_OK);
    MW_CHECK_STR(geo.country, "US");
    MW_CHECK_STR(geo.city, "Milton");
    MW_CHECK_STR(geo.timezone, "America/Los_Angeles");

    /* IPv6, country/timezone only: no city, coordinates still present. */
    MW_CHECK(mw_geodb_lookup(db, "2001:218::1", &geo) == MW_OK);
    MW_CHECK_STR(geo.country, "JP");
    MW_CHECK_STR(geo.timezone, "Asia/Tokyo");
    MW_CHECK(geo.city[0] == '\0');

    /* Unassigned address: no entry. */
    MW_CHECK(mw_geodb_lookup(db, "203.0.113.1", &geo) == MW_ERR_NOTFOUND);
    MW_CHECK(!mw_geo_has_data(&geo));

    /* Malformed and NULL input. */
    MW_CHECK(mw_geodb_lookup(db, "not-an-ip", &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geodb_lookup(db, NULL, &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geodb_lookup(db, "1.2.3.4", NULL) == MW_ERR_INVALID);

    mw_geodb_close(db);
    return mw_test_failures ? 1 : 0;
}
