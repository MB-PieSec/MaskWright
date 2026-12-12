/* Feature test macro: the daemon uses POSIX signal APIs, and our build is
 * strict C99, so ask glibc for POSIX.1-2008 explicitly. */
#define _POSIX_C_SOURCE 200809L

#include <mw/branding.h>
#include <mw/log.h>
#include <mw/version.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

int main(void)
{
    sigset_t stop_set;
    int sig;

    /* Block the stop signals and wait for them synchronously. This avoids the
     * classic check-then-pause race of an async handler. Single-threaded today;
     * every future thread must inherit this mask. */
    sigemptyset(&stop_set);
    sigaddset(&stop_set, SIGINT);
    sigaddset(&stop_set, SIGTERM);
    if (sigprocmask(SIG_BLOCK, &stop_set, NULL) != 0) {
        mw_log(MW_LOG_ERROR, "failed to block stop signals");
        return EXIT_FAILURE;
    }

    mw_log(MW_LOG_INFO, "%s daemon %s starting (pid %ld)",
           MW_PRODUCT_NAME, mw_version(), (long)getpid());

    /* Main loop. IPC and timers arrive in later tasks (M1.2+); for now the
     * daemon simply waits for a stop signal. */
    for (;;) {
        sig = sigwaitinfo(&stop_set, NULL);
        if (sig < 0) {
            mw_log(MW_LOG_ERROR, "signal wait failed");
            return EXIT_FAILURE;
        }
        mw_log(MW_LOG_INFO, "received %s, stopping",
               sig == SIGINT ? "SIGINT" : "SIGTERM");
        break;
    }

    mw_log(MW_LOG_INFO, "stopped");
    return EXIT_SUCCESS;
}
