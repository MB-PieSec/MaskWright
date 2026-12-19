/* Stub launcher for test_apps_ui: stands in for steadipie-run and stays
 * alive until the test kills it, so the running badge can be observed. */
#define _POSIX_C_SOURCE 200809L

#include <unistd.h>

int main(void)
{
    for (;;)
        pause();
    return 0;
}
