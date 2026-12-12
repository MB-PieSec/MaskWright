/* Minimal HTTPS GET for user-configured endpoints. libcurl handles TLS and
 * certificate verification; callers treat the body as hostile input. */

#include <mw/branding.h>
#include <mw/http.h>
#include <mw/version.h>
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

#define MW_HTTP_CONNECT_TIMEOUT 5L
#define MW_HTTP_TIMEOUT        10L

struct sink {
    char *data;
    size_t cap;
    size_t len;
    int overflow;
};

/* curl_global_init must run once per process, and is not thread-safe. The
 * daemon is single-threaded today; revisit if checks move to a worker. */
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

    if (nmemb != 0 && size > (size_t)-1 / nmemb)
        return 0;
    n = size * nmemb;
    if (n > sink->cap - 1 - sink->len) {
        sink->overflow = 1;
        return 0; /* aborts the transfer */
    }
    memcpy(sink->data + sink->len, ptr, n);
    sink->len += n;
    sink->data[sink->len] = '\0';
    return n;
}

mw_err mw_http_get(const char *url, char *buf, size_t cap, size_t *len)
{
    struct sink sink;
    char user_agent[64];
    CURL *curl;
    CURLcode cres;
    long status = 0;

    if (!url || !buf || cap == 0 || !len)
        return MW_ERR_INVALID;
    *len = 0;
    buf[0] = '\0';
    if (strncmp(url, "https://", 8) != 0)
        return MW_ERR_INVALID;
    if (curl_ensure() != MW_OK)
        return MW_ERR_IO;

    curl = curl_easy_init();
    if (!curl)
        return MW_ERR_IO;
    if (snprintf(user_agent, sizeof user_agent, "%s/%s", MW_PRODUCT_SLUG,
                 mw_version()) < 0)
        user_agent[0] = '\0';

    sink.data = buf;
    sink.cap = cap;
    sink.len = 0;
    sink.overflow = 0;

    curl_easy_setopt(curl, CURLOPT_URL, url);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTPS);
#endif
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    /* Ignore http_proxy/https_proxy: a proxy would add a party the user did
     * not choose and could rewrite the answer. */
    curl_easy_setopt(curl, CURLOPT_PROXY, "");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, MW_HTTP_CONNECT_TIMEOUT);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, MW_HTTP_TIMEOUT);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, user_agent);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);

    cres = curl_easy_perform(curl);
    if (cres == CURLE_WRITE_ERROR || sink.overflow) {
        curl_easy_cleanup(curl);
        return MW_ERR_RANGE;
    }
    if (cres == CURLE_OPERATION_TIMEDOUT) {
        curl_easy_cleanup(curl);
        return MW_ERR_TIMEOUT;
    }
    if (cres != CURLE_OK) {
        curl_easy_cleanup(curl);
        return MW_ERR_IO;
    }
    if (curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status) != CURLE_OK ||
        status != 200L) {
        curl_easy_cleanup(curl);
        return MW_ERR_IO;
    }

    curl_easy_cleanup(curl);
    *len = sink.len;
    return MW_OK;
}
