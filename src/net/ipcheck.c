/* Public IP lookup over user-configured HTTPS endpoints. The response is
 * tiny and treated as hostile. */
#define _POSIX_C_SOURCE 200809L

#include <mw/http.h>
#include <mw/ipcheck.h>
#include <arpa/inet.h>
#include <ctype.h>
#include <string.h>

#define MW_IPCHECK_BODY_MAX 128

mw_err mw_ip_parse(const char *text, size_t len, mw_public_ip *out)
{
    char buf[MW_IP_TEXT_MAX];
    unsigned char raw[16];
    int family;

    if (!text || !out)
        return MW_ERR_INVALID;
    while (len > 0 && isspace((unsigned char)text[0])) {
        text++;
        len--;
    }
    while (len > 0 && isspace((unsigned char)text[len - 1]))
        len--;
    if (len == 0 || len >= sizeof buf)
        return MW_ERR_PARSE;

    memcpy(buf, text, len);
    buf[len] = '\0';

    if (inet_pton(AF_INET, buf, raw) == 1) {
        family = AF_INET;
        out->family = MW_IP_V4;
    } else if (inet_pton(AF_INET6, buf, raw) == 1) {
        family = AF_INET6;
        out->family = MW_IP_V6;
    } else {
        return MW_ERR_PARSE;
    }

    if (!inet_ntop(family, raw, out->address, sizeof out->address))
        return MW_ERR_IO;
    return MW_OK;
}

mw_err mw_ipcheck_fetch(const char *const *urls, size_t count,
                        mw_public_ip *out)
{
    char body[MW_IPCHECK_BODY_MAX];
    mw_err rc = MW_ERR_IO;
    size_t i;

    if (!urls || !out || count == 0)
        return MW_ERR_INVALID;
    memset(out, 0, sizeof *out);

    for (i = 0; i < count; i++) {
        size_t len = 0;

        if (!urls[i] || strncmp(urls[i], "https://", 8) != 0) {
            rc = MW_ERR_INVALID;
            continue;
        }
        rc = mw_http_get(urls[i], body, sizeof body, &len);
        if (rc != MW_OK)
            continue;
        rc = mw_ip_parse(body, len, out);
        if (rc == MW_OK)
            break;
    }
    return rc;
}
