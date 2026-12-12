#include "mw_test.h"
#include <mw/http.h>

int main(void)
{
    char buf[256];
    size_t len = 123;

    MW_CHECK(mw_http_get(NULL, buf, sizeof buf, &len) == MW_ERR_INVALID);
    MW_CHECK(mw_http_get("https://127.0.0.1:1/", NULL, sizeof buf, &len) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_http_get("https://127.0.0.1:1/", buf, 0, &len) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_http_get("https://127.0.0.1:1/", buf, sizeof buf, NULL) ==
             MW_ERR_INVALID);

    /* Only https is allowed, before any connection attempt. */
    MW_CHECK(mw_http_get("http://127.0.0.1:1/", buf, sizeof buf, &len) ==
             MW_ERR_INVALID);
    MW_CHECK(mw_http_get("file:///etc/passwd", buf, sizeof buf, &len) ==
             MW_ERR_INVALID);

    /* Refused connection. */
    MW_CHECK(mw_http_get("https://127.0.0.1:1/", buf, sizeof buf, &len) !=
             MW_OK);

    return mw_test_failures ? 1 : 0;
}
