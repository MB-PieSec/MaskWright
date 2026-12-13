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

    /* ipwho.is-shaped response: numbers, a boolean, and a nested timezone. */
    MW_CHECK(PARSE("{\"ip\":\"1.1.1.1\",\"success\":true,\"country_code\":\"AU\","
                   "\"region\":\"Queensland\",\"city\":\"Brisbane\","
                   "\"latitude\":-27.4679371,\"longitude\":153.0280882,"
                   "\"timezone\":{\"id\":\"Australia/Brisbane\",\"offset\":3600}}") ==
             MW_OK);
    MW_CHECK_STR(geo.country, "AU");
    MW_CHECK_STR(geo.region, "Queensland");
    MW_CHECK_STR(geo.city, "Brisbane");
    MW_CHECK_STR(geo.timezone, "Australia/Brisbane");
    MW_CHECK(geo.has_coords == 1);
    MW_CHECK(geo.lat < -27.46 && geo.lat > -27.47);
    MW_CHECK(geo.lon > 153.02 && geo.lon < 153.03);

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

    /* Free providers send shapes the strict IPC parser rejects; the geo reader
     * must still get the fields out. ipwho.is: numbers plus a nested timezone. */
    MW_CHECK(PARSE("{\"ip\":\"1.1.1.1\",\"success\":true,\"type\":\"IPv4\","
                   "\"country_code\":\"AU\",\"region\":\"Queensland\","
                   "\"city\":\"Brisbane\",\"latitude\":-27.4679371,"
                   "\"longitude\":153.0280882,\"is_eu\":false,"
                   "\"timezone\":{\"id\":\"Australia/Brisbane\","
                   "\"abbr\":\"AEST\",\"is_dst\":false,\"offset\":36000,"
                   "\"utc\":\"+10:00\"},\"postal\":\"4001\",\"flag\":{},"
                   "\"connection\":{\"asn\":13335}}") == MW_OK);
    MW_CHECK_STR(geo.country, "AU");
    MW_CHECK_STR(geo.region, "Queensland");
    MW_CHECK_STR(geo.city, "Brisbane");
    MW_CHECK_STR(geo.timezone, "Australia/Brisbane");
    MW_CHECK(geo.has_coords == 1);
    MW_CHECK(geo.lat > -27.468 && geo.lat < -27.467);
    MW_CHECK(geo.lon > 153.028 && geo.lon < 153.029);

    /* ip2location: alternate key names, a string time zone that is not IANA,
     * an exponent number and a nested object we skip. */
    MW_CHECK(PARSE("{\"country_code\":\"DE\",\"region_name\":\"Bayern\","
                   "\"city_name\":\"Munich\",\"latitude\":48.13743,"
                   "\"longitude\":1.157549e1,\"time_zone\":\"+01:00\","
                   "\"is_proxy\":false,\"nested\":{\"a\":[1,2,3]}}") == MW_OK);
    MW_CHECK_STR(geo.country, "DE");
    MW_CHECK_STR(geo.region, "Bayern");
    MW_CHECK_STR(geo.city, "Munich");
    MW_CHECK(geo.timezone[0] == '\0');
    MW_CHECK(geo.has_coords == 1);
    MW_CHECK(geo.lon > 11.575 && geo.lon < 11.576);

    /* More members than the IPC parser's limit, and arrays in the way. */
    MW_CHECK(PARSE("{\"a\":0,\"b\":0,\"c\":0,\"d\":0,\"e\":0,\"f\":0,\"g\":0,"
                   "\"h\":0,\"i\":0,\"j\":0,\"k\":0,\"l\":0,\"m\":0,\"n\":0,"
                   "\"o\":0,\"p\":0,\"q\":0,\"r\":0,\"s\":0,\"t\":0,"
                   "\"city\":\"Berlin\"}") == MW_OK);
    MW_CHECK_STR(geo.city, "Berlin");

    /* Malformed numbers or a truncated body must not crash or invent values. */
    MW_CHECK(PARSE("{\"latitude\":-27.4,\"longitude\":}") != MW_OK);
    MW_CHECK(PARSE("{\"latitude\":9e999,\"longitude\":0}")
             == MW_ERR_NOTFOUND);
    MW_CHECK(PARSE("{\"city\":\"Ber") == MW_ERR_PARSE);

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
