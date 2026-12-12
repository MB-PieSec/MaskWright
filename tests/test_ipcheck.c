#include "mw_test.h"
#include <mw/ipcheck.h>
#include <string.h>

static void expect_ip(const char *input, const char *want, mw_ip_family family)
{
    mw_public_ip ip;

    memset(&ip, 0, sizeof ip);
    MW_CHECK(mw_ip_parse(input, strlen(input), &ip) == MW_OK);
    MW_CHECK_STR(ip.address, want);
    MW_CHECK(ip.family == family);
}

int main(void)
{
    mw_public_ip ip;
    const char *bad_scheme[] = { "http://127.0.0.1/" };
    const char *unreachable[] = { "https://127.0.0.1:1/" };

    /* Literal parsing, trimming and canonical form. */
    expect_ip("1.2.3.4", "1.2.3.4", MW_IP_V4);
    expect_ip("  1.2.3.4\r\n", "1.2.3.4", MW_IP_V4);
    expect_ip("2001:DB8::1", "2001:db8::1", MW_IP_V6);
    expect_ip("::1", "::1", MW_IP_V6);
    expect_ip("  ::ffff:192.0.2.1\t", "::ffff:192.0.2.1", MW_IP_V6);

    /* Rejections. */
    MW_CHECK(mw_ip_parse(NULL, 0, &ip) == MW_ERR_INVALID);
    MW_CHECK(mw_ip_parse("1.2.3.4", 7, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_ip_parse("", 0, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("   \n", 4, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("1.2.3", 5, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("999.1.1.1", 9, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("1.2.3.4/24", 10, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("1.2.3.4 extra", 13, &ip) == MW_ERR_PARSE);
    MW_CHECK(mw_ip_parse("example.com", 11, &ip) == MW_ERR_PARSE);

    /* Fetch argument checks and the no-network paths. */
    MW_CHECK(mw_ipcheck_fetch(NULL, 1, &ip) == MW_ERR_INVALID);
    MW_CHECK(mw_ipcheck_fetch(bad_scheme, 0, &ip) == MW_ERR_INVALID);
    MW_CHECK(mw_ipcheck_fetch(bad_scheme, 1, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_ipcheck_fetch(bad_scheme, 1, &ip) == MW_ERR_INVALID);
    MW_CHECK(mw_ipcheck_fetch(unreachable, 1, &ip) != MW_OK);

    return mw_test_failures ? 1 : 0;
}
