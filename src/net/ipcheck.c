/* Public IP lookup over user-configured HTTPS endpoints. libcurl handles TLS
 * and certificate verification; we keep the response tiny and untrusted. */
#define _POSIX_C_SOURCE 200809L

#include <mw/branding.h>
#include <mw/ipcheck.h>
#include <mw/version.h>
#include <arpa/inet.h>
#include <ctype.h>
#include <curl/curl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MW_IPCHECK_BODY_MAX       128
#define MW_IPCHECK_CONNECT_TIMEOUT 5L
#define MW_IPCHECK_TIMEOUT        10L

struct sink {
    char data[MW_IPCHECK_BODY_MAX];
    size_t len;
    int overflow;
};

/* curl_global_init must run once per process, and is not thread-safe. The
 * daemon is single-threaded today; call this again from a thread entry point
 * if that changes. */
static int g_curl_ready;

static mw_err curl_ensure(void)
{
    if (g_curl_ready)
        return MW_OK;
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
        return MW_ERR_IO;
    g_curl_ready = 1;
    return MW_OK;
}

static size_t on_body(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    struct sink *sink = userdata;
    size_t n;

    if (nmemb != 0 && size > SIZE_MAX / nmemb)
        return 0;
    n = size * nmemb;
    if (n > sizeof sink->data - sink->len) {
        sink->overflow = 1;
        return 0; /* aborts the transfer */
    }
    memcpy(sink->data + sink->len, ptr, n);
    sink->len += n;
    return n;
}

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
    CURL *curl;
    mw_err rc = MW_ERR_IO;
    char user_agent[64];
    size_t i;

    if (!urls || !out || count == 0)
        return MW_ERR_INVALID;
    memset(out, 0, sizeof *out);
    if (curl_ensure() != MW_OK)
        return MW_ERR_IO;

    curl = curl_easy_init();
    if (!curl)
        return MW_ERR_IO;
    if (snprintf(user_agent, sizeof user_agent, "%s/%s", MW_PRODUCT_SLUG,
                 mw_version()) < 0)
        user_agent[0] = '\0';

    for (i = 0; i < count; i++) {
        struct sink sink;
        CURLcode cres;
        long status = 0;

        if (!urls[i] || strncmp(urls[i], "https://", 8) != 0) {
            rc = MW_ERR_INVALID;
            continue;
        }

        memset(&sink, 0, sizeof sink);
        curl_easy_reset(curl);
        curl_easy_setopt(curl, CURLOPT_URL, urls[i]);
#if LIBCURL_VERSION_NUM >= 0x075500
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
#endif
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        /* Ignore http_proxy/https_proxy: a proxy would answer with its own IP
         * and add a party the user did not choose. */
        curl_easy_setopt(curl, CURLOPT_PROXY, "");
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT,
                         MW_IPCHECK_CONNECT_TIMEOUT);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, MW_IPCHECK_TIMEOUT);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);

        cres = curl_easy_perform(curl);
        if (cres == CURLE_OPERATION_TIMEDOUT) {
            rc = MW_ERR_TIMEOUT;
            continue;
        }
        if (cres == CURLE_WRITE_ERROR) {
            rc = MW_ERR_RANGE;
            continue;
        }
        if (cres != CURLE_OK) {
            rc = MW_ERR_IO;
            continue;
        }
        if (sink.overflow) {
            rc = MW_ERR_RANGE;
            continue;
        }
        if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) !=
                CURLE_OK ||
            status != 200L) {
            rc = MW_ERR_IO;
            continue;
        }

        rc = mw_ip_parse(sink.data, sink.len, out);
        if (rc == MW_OK)
            break;
    }

    curl_easy_cleanup(curl);
    return rc;
}
