/* Timezone state and validation (M8.1): the id rules, capturing and restoring
 * the original zone through a fake backend (no root, no timedated), and that
 * an invalid id never reaches the backend. */
#include "mw_test.h"
#include <mw/tz.h>
#include <string.h>

static char fake_current[MW_TZ_ID_MAX];
static char fake_last_set[MW_TZ_ID_MAX];
static int fake_set_calls;
static mw_err fake_get_fail;
static mw_err fake_set_fail;

static mw_err fake_get(char *id, size_t cap)
{
    if (fake_get_fail != MW_OK)
        return fake_get_fail;
    (void)snprintf(id, cap, "%s", fake_current);
    return MW_OK;
}

static mw_err fake_set(const char *id)
{
    if (fake_set_fail != MW_OK)
        return fake_set_fail;
    fake_set_calls++;
    (void)snprintf(fake_last_set, sizeof fake_last_set, "%s", id);
    (void)snprintf(fake_current, sizeof fake_current, "%s", id);
    return MW_OK;
}

static const mw_tz_backend fake_backend = {
    .name = "fake",
    .get = fake_get,
    .set = fake_set,
};

static void fake_reset(const char *current)
{
    memset(fake_current, 0, sizeof fake_current);
    memset(fake_last_set, 0, sizeof fake_last_set);
    (void)snprintf(fake_current, sizeof fake_current, "%s", current);
    fake_set_calls = 0;
    fake_get_fail = MW_OK;
    fake_set_fail = MW_OK;
}

int main(void)
{
    mw_tz_state state;
    char id[MW_TZ_ID_MAX];
    mw_err rc;

    /* Validation: shape first, then existence on disk. */
    MW_CHECK(mw_tz_validate("Asia/Tehran") == MW_OK);
    MW_CHECK(mw_tz_validate("UTC") == MW_OK);
    MW_CHECK(mw_tz_validate("America/New_York") == MW_OK);
    MW_CHECK(mw_tz_validate("") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate(NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("/Asia/Tehran") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("../etc/passwd") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Asia//Tehran") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Asia/Tehran/") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Asia.Tehran") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Bad Zone") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("Asia/Tehran\n") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_validate("No/SuchZone") == MW_ERR_NOTFOUND);

    /* Apply captures the original, then sets; restore puts it back. */
    fake_reset("Asia/Tehran");
    mw_tz_state_init(&state, &fake_backend);
    MW_CHECK(!mw_tz_changed(&state));
    MW_CHECK(mw_tz_apply(&state, "Europe/Berlin") == MW_OK);
    MW_CHECK(fake_set_calls == 1);
    MW_CHECK_STR(fake_last_set, "Europe/Berlin");
    MW_CHECK_STR(fake_current, "Europe/Berlin");
    MW_CHECK(mw_tz_changed(&state));
    MW_CHECK_STR(state.original, "Asia/Tehran");

    /* A second apply keeps the first original. */
    MW_CHECK(mw_tz_apply(&state, "America/New_York") == MW_OK);
    MW_CHECK_STR(state.original, "Asia/Tehran");
    MW_CHECK_STR(state.applied, "America/New_York");

    /* Restore goes back to the original, and only once. */
    MW_CHECK(mw_tz_restore(&state) == MW_OK);
    MW_CHECK(fake_set_calls == 3);
    MW_CHECK_STR(fake_last_set, "Asia/Tehran");
    MW_CHECK(!mw_tz_changed(&state));
    MW_CHECK(mw_tz_restore(&state) == MW_OK);
    MW_CHECK(fake_set_calls == 3); /* nothing left to undo: no call */

    /* Capture on its own is idempotent, even if the zone moves under us. */
    fake_reset("UTC");
    mw_tz_state_init(&state, &fake_backend);
    MW_CHECK(mw_tz_capture(&state) == MW_OK);
    (void)snprintf(fake_current, sizeof fake_current, "Europe/Berlin");
    MW_CHECK(mw_tz_capture(&state) == MW_OK);
    MW_CHECK_STR(state.original, "UTC");
    MW_CHECK(!mw_tz_changed(&state));

    /* An invalid id is refused before the backend is touched. */
    fake_reset("Asia/Tehran");
    mw_tz_state_init(&state, &fake_backend);
    MW_CHECK(mw_tz_apply(&state, "../etc/passwd") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_apply(&state, "No/SuchZone") == MW_ERR_NOTFOUND);
    MW_CHECK(fake_set_calls == 0);
    MW_CHECK(state.original[0] == '\0'); /* not even captured */

    /* If the original cannot be read, nothing is changed. */
    fake_reset("Asia/Tehran");
    fake_get_fail = MW_ERR_NOTFOUND;
    mw_tz_state_init(&state, &fake_backend);
    rc = mw_tz_apply(&state, "Europe/Berlin");
    MW_CHECK(rc == MW_ERR_NOTFOUND);
    MW_CHECK(fake_set_calls == 0);
    MW_CHECK(!mw_tz_changed(&state));

    /* A failed set leaves the state unchanged. */
    fake_reset("Asia/Tehran");
    mw_tz_state_init(&state, &fake_backend);
    fake_set_fail = MW_ERR_IO;
    MW_CHECK(mw_tz_apply(&state, "Europe/Berlin") == MW_ERR_IO);
    MW_CHECK(!mw_tz_changed(&state));
    MW_CHECK(mw_tz_restore(&state) == MW_OK); /* still nothing to undo */

    /* A failed restore keeps the applied flag, so a retry is possible. */
    fake_reset("Asia/Tehran");
    mw_tz_state_init(&state, &fake_backend);
    MW_CHECK(mw_tz_apply(&state, "Europe/Berlin") == MW_OK);
    fake_set_fail = MW_ERR_IO;
    MW_CHECK(mw_tz_restore(&state) == MW_ERR_IO);
    MW_CHECK(mw_tz_changed(&state));
    fake_set_fail = MW_OK;
    MW_CHECK(mw_tz_restore(&state) == MW_OK);
    MW_CHECK(!mw_tz_changed(&state));

    /* NULL safety. */
    MW_CHECK(mw_tz_apply(NULL, "UTC") == MW_ERR_INVALID);
    MW_CHECK(mw_tz_apply(&state, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_tz_restore(NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_tz_capture(NULL) == MW_ERR_INVALID);
    MW_CHECK(!mw_tz_changed(NULL));

    /* The real Linux backend reads this host's zone (or honestly reports that
     * it cannot); whatever it returns must be a valid id. */
    rc = mw_tz_backend_linux.get(id, sizeof id);
    if (rc == MW_OK)
        MW_CHECK(mw_tz_validate(id) == MW_OK);
    else
        MW_CHECK(rc == MW_ERR_NOTFOUND);

    if (mw_test_failures) {
        fprintf(stderr, "tz: %d check(s) failed\n", mw_test_failures);
        return 1;
    }
    printf("tz: all checks passed\n");
    return 0;
}
