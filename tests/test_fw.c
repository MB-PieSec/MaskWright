#include "mw_test.h"
#include <mw/fw.h>
#include <string.h>

int main(void)
{
    mw_fw_backend *fw = NULL;
    int armed = -1;

    /* Factory contract. */
    MW_CHECK(mw_fw_open(NULL, &fw) == MW_ERR_INVALID);
    MW_CHECK(mw_fw_open("mock", NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_fw_open("nft", &fw) == MW_ERR_INVALID);
    MW_CHECK(fw == NULL);
    MW_CHECK(mw_fw_name(NULL) == NULL);
    MW_CHECK(mw_fw_apply(NULL, "x") == MW_ERR_INVALID);
    MW_CHECK(mw_fw_clear(NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_fw_is_armed(NULL, &armed) == MW_ERR_INVALID);
    mw_fw_close(NULL);

    MW_CHECK(mw_fw_open("mock", &fw) == MW_OK);
    MW_CHECK(fw != NULL);
    MW_CHECK(strcmp(mw_fw_name(fw), "mock") == 0);

    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 0);

    /* Empty rules never arm the backend, so a bug cannot silently unblock. */
    MW_CHECK(mw_fw_apply(fw, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_fw_apply(fw, "") == MW_ERR_INVALID);
    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 0);

    MW_CHECK(mw_fw_apply(fw, "table inet test {}") == MW_OK);
    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 1);

    /* Applying again replaces the ruleset instead of stacking one. */
    MW_CHECK(mw_fw_apply(fw, "table inet test { chain c {} }") == MW_OK);
    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 1);

    MW_CHECK(mw_fw_clear(fw) == MW_OK);
    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 0);
    MW_CHECK(mw_fw_clear(fw) == MW_OK); /* idempotent */
    MW_CHECK(mw_fw_is_armed(fw, &armed) == MW_OK && armed == 0);

    MW_CHECK(mw_fw_is_armed(fw, NULL) == MW_ERR_INVALID);

    mw_fw_close(fw);
    return mw_test_failures ? 1 : 0;
}
