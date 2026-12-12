#include "mw_test.h"
#include <mw/config.h>
#include <mw/err.h>

#ifndef MW_TEST_DATA_DIR
#error "MW_TEST_DATA_DIR must be defined by CMake"
#endif

int main(void)
{
    mw_config *cfg = NULL;

    MW_CHECK(mw_config_load(MW_TEST_DATA_DIR "/missing.conf", &cfg) ==
             MW_ERR_NOTFOUND);
    MW_CHECK(cfg == NULL);

    MW_CHECK(mw_config_load(MW_TEST_DATA_DIR "/config_bad.conf", &cfg) ==
             MW_ERR_PARSE);
    MW_CHECK(cfg == NULL);

    MW_CHECK(mw_config_load(MW_TEST_DATA_DIR "/config_basic.conf", &cfg) ==
             MW_OK);
    MW_CHECK(cfg != NULL);
    MW_CHECK_STR(mw_config_get(cfg, "name"), "my app");
    MW_CHECK_STR(mw_config_get(cfg, "dup"), "two"); /* last duplicate wins */
    MW_CHECK_STR(mw_config_get(cfg, "empty"), "");
    MW_CHECK_STR(mw_config_get(cfg, "spaced"), "value with spaces");
    MW_CHECK(mw_config_get(cfg, "missing") == NULL);
    mw_config_free(cfg);

    return mw_test_failures ? 1 : 0;
}
