/* Stub launcher for test_apps_ui: stands in for maskwright-run and stays
 * alive until the test kills it, so the running badge can be observed. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <time.h>

int main(void)
{
    struct timespec ts = { 5, 0 };

    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
    return 0;
}
