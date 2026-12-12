#define _POSIX_C_SOURCE 200809L

#include "geo_internal.h"
#include <mw/geo.h>
#include <mw/http.h>
#include <mw/json.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MW_GEO_BODY_MAX 4096
#define MW_GEO_URL_MAX  512

/* Third-party display strings are copied into our own replies, so drop the
 * characters that would need JSON escaping. */
void mw_geo_text_copy_n(char *dst, size_t cap, const char *src, size_t len)
{
    size_t n = 0;

    if (!dst || cap == 0)
        return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    for (; len > 0 && n + 1 < cap; src++, len--) {
        unsigned char ch = (unsigned char)*src;

        if (ch < 0x20 || ch == 0x7f || ch == '"' || ch == '\\')
            continue;
        dst[n++] = (char)ch;
    }
    dst[n] = '\0';
}

static void copy_safe(char *dst, size_t cap, const char *src)
{
    mw_geo_text_copy_n(dst, cap, src, src ? strlen(src) : 0);
}

int mw_geo_has_data(const mw_geo *geo)
{
    if (!geo)
        return 0;
    return geo->country[0] != '\0' || geo->region[0] != '\0' ||
           geo->city[0] != '\0' || geo->timezone[0] != '\0' ||
           geo->has_coords;
}

static void parse_loc(const char *loc, mw_geo *out)
{
    char *end_lat = NULL;
    char *end_lon = NULL;
    double lat;
    double lon;

    if (!loc || *loc == '\0')
        return;
    lat = strtod(loc, &end_lat);
    if (end_lat == loc || *end_lat != ',')
        return;
    lon = strtod(end_lat + 1, &end_lon);
    if (end_lon == end_lat + 1 || *end_lon != '\0')
        return;
    if (!isfinite(lat) || !isfinite(lon))
        return;
    if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0)
        return;
    out->lat = lat;
    out->lon = lon;
    out->has_coords = 1;
}

mw_err mw_geo_parse(const char *body, size_t len, mw_geo *out)
{
    mw_json_obj obj;
    mw_err rc;

    if (!body || !out)
        return MW_ERR_INVALID;
    memset(out, 0, sizeof *out);

    rc = mw_json_parse(body, len, &obj);
    if (rc != MW_OK)
        return rc;

    copy_safe(out->country, sizeof out->country,
              mw_json_str(&obj, "country"));
    copy_safe(out->region, sizeof out->region, mw_json_str(&obj, "region"));
    copy_safe(out->city, sizeof out->city, mw_json_str(&obj, "city"));
    copy_safe(out->timezone, sizeof out->timezone,
              mw_json_str(&obj, "timezone"));
    parse_loc(mw_json_str(&obj, "loc"), out);

    if (!mw_geo_has_data(out))
        return MW_ERR_NOTFOUND;
    return MW_OK;
}

static int ip_text_ok(const char *ip)
{
    const char *p;

    if (!ip || *ip == '\0')
        return 0;
    for (p = ip; *p != '\0'; p++) {
        unsigned char ch = (unsigned char)*p;

        if (ch == '.' || ch == ':')
            continue;
        if (ch >= '0' && ch <= '9')
            continue;
        if ((ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F'))
            continue;
        return 0;
    }
    return 1;
}

mw_err mw_geo_fetch(const char *url_template, const char *ip, mw_geo *out)
{
    char url[MW_GEO_URL_MAX];
    char body[MW_GEO_BODY_MAX];
    const char *at;
    size_t prefix;
    size_t suffix;
    size_t ip_len;
    size_t len = 0;
    mw_err rc;

    if (!url_template || !ip || !out)
        return MW_ERR_INVALID;
    memset(out, 0, sizeof *out);
    if (strncmp(url_template, "https://", 8) != 0)
        return MW_ERR_INVALID;
    if (!ip_text_ok(ip))
        return MW_ERR_INVALID;
    at = strstr(url_template, "{ip}");
    if (!at)
        return MW_ERR_INVALID;

    prefix = (size_t)(at - url_template);
    suffix = strlen(at + 4);
    ip_len = strlen(ip);
    if (prefix + ip_len + suffix + 1 > sizeof url)
        return MW_ERR_RANGE;

    memcpy(url, url_template, prefix);
    memcpy(url + prefix, ip, ip_len);
    memcpy(url + prefix + ip_len, at + 4, suffix + 1);

    rc = mw_http_get(url, body, sizeof body, &len);
    if (rc != MW_OK)
        return rc;
    return mw_geo_parse(body, len, out);
}
