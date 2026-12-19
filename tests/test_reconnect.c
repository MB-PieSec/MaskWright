/* VPN reconnect command (M11.3): validation, cooldown, and a real fork/exec
 * of harmless programs, including the disabled gate and timeout/kill path. */
#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/reconnect.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static unsigned long long mono_ms(void)
{
    struct timespec ts;

    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ULL +
           (unsigned long long)ts.tv_nsec / 1000000ULL;
}

int main(int argc, char **argv)
{
    mw_reconnect rc;
    const char *args[2];
    char long_arg[MW_RECONNECT_ARG_MAX + 8];

    /* Self-exec child modes: the fork/exec tests do not depend on host
     * binaries such as /bin/true or /bin/sleep being installed. */
    if (argc == 2) {
        if (strcmp(argv[1], "--child-ok") == 0)
            return 0;
        if (strcmp(argv[1], "--child-fail") == 0)
            return 1;
        if (strcmp(argv[1], "--child-hang") == 0) {
            for (;;)
                pause();
        }
    }

    memset(&rc, 0, sizeof rc);
    MW_CHECK(mw_reconnect_due(&rc, 0) == 0); /* disabled and empty */

    /* Enabling with no command must fail: it would promise a reconnect that
     * can never run. */
    MW_CHECK(mw_reconnect_set(&rc, 1, NULL, 0) == MW_ERR_INVALID);
    MW_CHECK(mw_reconnect_set(&rc, 1, NULL, 1) == MW_ERR_INVALID);
    MW_CHECK(mw_reconnect_run(NULL, 0) == 0);
    MW_CHECK(mw_reconnect_set(&rc, 0, NULL, 0) == MW_OK);
    MW_CHECK(mw_reconnect_due(&rc, 0) == 0);

    args[0] = argv[0];
    args[1] = "--config";
    MW_CHECK(mw_reconnect_set(&rc, 1, args,
                              MW_RECONNECT_MAX_ARGS + 1) == MW_ERR_INVALID);
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_OK);
    MW_CHECK(rc.enabled == 1 && rc.argc == 2);
    MW_CHECK_STR(rc.args[0], argv[0]);
    MW_CHECK_STR(rc.args[1], "--config");
    MW_CHECK(mw_reconnect_due(&rc, 0) == 1);
    MW_CHECK(mw_reconnect_due(&rc, 1000) == 1); /* never attempted yet */

    /* A bad array leaves the stored command alone. */
    args[1] = "";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_ERR_INVALID);
    MW_CHECK_STR(rc.args[1], "--config");
    args[1] = "bad\narg";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_ERR_INVALID);
    args[1] = "bad\"arg";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_ERR_INVALID);
    memset(long_arg, 'x', sizeof long_arg);
    long_arg[sizeof long_arg - 1] = '\0';
    args[1] = long_arg;
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_ERR_INVALID);
    MW_CHECK(mw_reconnect_set(&rc, 2, args, 1) == MW_ERR_INVALID);

    /* A real run, then the cooldown holds until it has passed. */
    args[1] = "--child-ok";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_OK);
    MW_CHECK(mw_reconnect_run(&rc, 500) == 1);
    MW_CHECK(rc.attempts == 1 && rc.last_ok == 1 && rc.last_at == 500);
    MW_CHECK(mw_reconnect_due(&rc, 500) == 0);
    MW_CHECK(mw_reconnect_due(&rc, 500 + MW_RECONNECT_COOLDOWN_S - 1) == 0);
    MW_CHECK(mw_reconnect_due(&rc, 500 + MW_RECONNECT_COOLDOWN_S) == 1);

    /* A non-zero exit, and a missing program, are failures, not crashes. */
    args[1] = "--child-fail";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 2) == MW_OK);
    MW_CHECK(mw_reconnect_run(&rc, 900) == 0);
    MW_CHECK(rc.attempts == 1 && rc.last_ok == 0 && rc.last_at == 900);
    args[0] = "/nonexistent/reconnect-program";
    MW_CHECK(mw_reconnect_set(&rc, 1, args, 1) == MW_OK);
    MW_CHECK(mw_reconnect_run(&rc, 1000) == 0);
    MW_CHECK(rc.attempts == 1 && rc.last_ok == 0); /* set() reset the counter */

    /* Disabled means never due and never run, even with a command stored. */
    args[0] = argv[0];
    args[1] = "--child-ok";
    MW_CHECK(mw_reconnect_set(&rc, 0, args, 2) == MW_OK);
    MW_CHECK(rc.enabled == 0 && rc.argc == 2);
    MW_CHECK(mw_reconnect_due(&rc, 100000) == 0);
    MW_CHECK(mw_reconnect_run(&rc, 100000) == 0);
    MW_CHECK(rc.attempts == 0 && rc.last_at == 0 && rc.last_ok == 0);

    /* A command that outlives the deadline is SIGKILLed and reported failed. */
    {
        const char *slow[2];
        unsigned long long start, elapsed;

        slow[0] = argv[0];
        slow[1] = "--child-hang";
        MW_CHECK(mw_reconnect_set(&rc, 1, slow, 2) == MW_OK);
        start = mono_ms();
        MW_CHECK(mw_reconnect_run(&rc, 1234) == 0);
        elapsed = mono_ms() - start;
        MW_CHECK(rc.attempts == 1 && rc.last_at == 1234 && rc.last_ok == 0);
        MW_CHECK(elapsed >= MW_RECONNECT_TIMEOUT_MS - 1000);
        MW_CHECK(elapsed < MW_RECONNECT_TIMEOUT_MS + 10000);
    }

    return mw_test_failures ? 1 : 0;
}
