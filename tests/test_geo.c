#include "mw_test.h"
#include <mw/geo.h>
#include <stdio.h>
#include <string.h>

#define IPINFO_BODY                                                          \
    "{\"ip\":\"8.8.8.8\",\"city\":\"Mountain View\","                       \
    "\"region\":\"California\",\"country\":\"US\","                          \
    "\"loc\":\"37.4056,-122.0775\",\"org\":\"AS15169 Google LLC\","          \
    "\"postal\":\"94043\",\"timezone\":\"America/Los_Angeles\"}"

#define PARSE(s) mw_geo_parse((s), strlen(s), &geo)

int main(void)
{
    mw_geo geo;
    char body[256];
    char json[320];
    char tmpl[600];

    /* Full ipinfo.io-shaped response. */
    MW_CHECK(PARSE(IPINFO_BODY) == MW_OK);
    MW_CHECK_STR(geo.country, "US");
    MW_CHECK_STR(geo.region, "California");
    MW_CHECK_STR(geo.city, "Mountain View");
    MW_CHECK_STR(geo.timezone, "America/Los_Angeles");
    MW_CHECK(geo.has_coords == 1);
    MW_CHECK(geo.lat > 37.4055 && geo.lat < 37.4057);
    MW_CHECK(geo.lon < -122.0774 && geo.lon > -122.0776);
    MW_CHECK(mw_geo_has_data(&geo));
    MW_CHECK(!mw_geo_has_data(NULL));

    /* Partial answers are still useful. */
    MW_CHECK(PARSE("{\"country\":\"DE\"}") == MW_OK);
    MW_CHECK_STR(geo.country, "DE");
    MW_CHECK(geo.timezone[0] == '\0');
    MW_CHECK(!geo.has_coords);

    /* Nothing usable. */
    MW_CHECK(PARSE("{}") == MW_ERR_NOTFOUND);
    MW_CHECK(PARSE("{\"foo\":\"bar\"}") == MW_ERR_NOTFOUND);
    MW_CHECK(PARSE("{\"country\":1}") == MW_ERR_NOTFOUND);
    MW_CHECK(PARSE("[]") == MW_ERR_PARSE);
    MW_CHECK(PARSE("nope") == MW_ERR_PARSE);
    MW_CHECK(mw_geo_parse(NULL, 0, &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geo_parse("{}", 2, NULL) == MW_ERR_INVALID);

    /* Bad coordinates never set has_coords. */
    MW_CHECK(PARSE("{\"country\":\"US\",\"loc\":\"abc\"}") == MW_OK);
    MW_CHECK(!geo.has_coords);
    MW_CHECK(PARSE("{\"country\":\"US\",\"loc\":\"1,2,3\"}") == MW_OK);
    MW_CHECK(!geo.has_coords);
    MW_CHECK(PARSE("{\"country\":\"US\",\"loc\":\"91,0\"}") == MW_OK);
    MW_CHECK(!geo.has_coords);
    MW_CHECK(PARSE("{\"country\":\"US\",\"loc\":\"0,181\"}") == MW_OK);
    MW_CHECK(!geo.has_coords);
    MW_CHECK(PARSE("{\"country\":\"US\",\"loc\":\"1,\"}") == MW_OK);
    MW_CHECK(!geo.has_coords);

    /* Quotes, backslashes and control escapes are dropped on ingest. */
    MW_CHECK(PARSE("{\"city\":\"A\\\"B\\\\C\\nD\"}") == MW_OK);
    MW_CHECK_STR(geo.city, "ABCD");

    /* Long fields are truncated, never overflowed. */
    memset(body, 'x', 90);
    body[90] = '\0';
    snprintf(json, sizeof json, "{\"city\":\"%s\"}", body);
    MW_CHECK(mw_geo_parse(json, strlen(json), &geo) == MW_OK);
    MW_CHECK(strlen(geo.city) == MW_GEO_TEXT_MAX - 1);

    /* Fetch argument and template checks never touch the network. */
    MW_CHECK(mw_geo_fetch(NULL, "1.2.3.4", &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geo_fetch("https://x/{ip}", NULL, &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geo_fetch("https://x/{ip}", "1.2.3.4", NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_geo_fetch("http://x/{ip}", "1.2.3.4", &geo) == MW_ERR_INVALID);
    MW_CHECK(mw_geo_fetch("https://x/no-placeholder", "1.2.3.4", &geo) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_geo_fetch("https://x/{ip}", "1.2.3.4/evil", &geo) ==
             MW_ERR_INVALID);

    memset(tmpl, 'a', sizeof tmpl - 1);
    tmpl[sizeof tmpl - 1] = '\0';
    memcpy(tmpl, "https://", 8);
    memcpy(tmpl + sizeof tmpl - 5, "{ip}", 4);
    MW_CHECK(mw_geo_fetch(tmpl, "1.2.3.4", &geo) == MW_ERR_RANGE);

    /* Refused connection: no service is listening on port 1. */
    MW_CHECK(mw_geo_fetch("https://127.0.0.1:1/{ip}", "1.2.3.4", &geo) !=
             MW_OK);

    return mw_test_failures ? 1 : 0;
}
