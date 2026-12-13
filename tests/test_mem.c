#include "mw_test.h"
#include <mw/err.h>
#include <mw/mem.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    size_t out = 0;
    char *dup;
    char secret[4] = { 'a', 'b', 'c', 'd' };

    MW_CHECK(mw_size_mul(6, 7, &out) == 0);
    MW_CHECK(out == 42);
    MW_CHECK(mw_size_mul(SIZE_MAX, 2, &out) != 0);
    MW_CHECK(mw_calloc(SIZE_MAX, 2) == NULL);

    dup = mw_strdup("hello");
    MW_CHECK(dup != NULL);
    MW_CHECK(dup != NULL && strcmp(dup, "hello") == 0);
    free(dup);

    mw_memzero(secret, sizeof secret);
    MW_CHECK(secret[0] == 0 && secret[1] == 0 && secret[2] == 0 &&
             secret[3] == 0);

    MW_CHECK(mw_strerror(MW_OK) != NULL);
    MW_CHECK(mw_strerror(MW_ERR_NOMEM) != NULL);
    MW_CHECK(mw_strerror(MW_ERR_HTTP) != NULL);

    return mw_test_failures ? 1 : 0;
}
