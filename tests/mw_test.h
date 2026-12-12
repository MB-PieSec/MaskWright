#ifndef MW_TEST_H
#define MW_TEST_H

/* Tiny in-repo test harness: no framework, one counter, a nonzero exit on
 * failure so CTest reports it. Include in exactly one translation unit. */

#include <stdio.h>
#include <string.h>

static int mw_test_failures;

#define MW_CHECK(cond)                                                       \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, \
                    #cond);                                                  \
            mw_test_failures++;                                              \
        }                                                                    \
    } while (0)

#define MW_CHECK_STR(got, want)                                              \
    do {                                                                     \
        const char *mw_got_ = (got);                                         \
        const char *mw_want_ = (want);                                       \
        if (mw_got_ == NULL || mw_want_ == NULL ||                           \
            strcmp(mw_got_, mw_want_) != 0) {                                \
            fprintf(stderr, "%s:%d: expected \"%s\", got \"%s\"\n",          \
                    __FILE__, __LINE__, mw_want_ ? mw_want_ : "(null)",      \
                    mw_got_ ? mw_got_ : "(null)");                           \
            mw_test_failures++;                                              \
        }                                                                    \
    } while (0)

#endif /* MW_TEST_H */
