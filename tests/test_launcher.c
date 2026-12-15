/* Per-app launcher (M9.1): argument parsing and profile->environment mapping
 * (pure), plus an end-to-end run against a real daemon proving the child
 * actually receives the profile's TZ/LANG. Cgroup creation is best effort
 * and warns on this host; only its absence/failure path is exercised. */
#define main launcher_main_unused
#include "../src/launcher/main.c"
#undef main

#include "mw_test.h"
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef MW_DAEMON_PATH
#error MW_DAEMON_PATH must name the daemon executable
#endif
#ifndef MW_RUN_PATH
#error MW_RUN_PATH must name the launcher executable
#endif
#ifndef MW_TEST_TMP_DIR
#error MW_TEST_TMP_DIR must name a writable test directory
#endif

static void wait_ms(long ms)
{
    struct timespec delay;

    delay.tv_sec = ms / 1000;
    delay.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR)
        ;
}

/* Runs the launcher with stdout captured. Returns the exit code (128+sig
 * when signalled, -1 on harness trouble) and the captured output. */
static int run_launcher(char *const argv[], char *out, size_t cap)
{
    int fds[2], status = 0;
    pid_t pid;
    size_t used = 0;

    if (pipe(fds) != 0)
        return -1;
    pid = fork();
    if (pid == 0) {
        (void)close(fds[0]);
        (void)dup2(fds[1], STDOUT_FILENO);
        (void)close(fds[1]);
        execv(argv[0], argv);
        _exit(127);
    }
    (void)close(fds[1]);
    for (;;) {
        ssize_t n;

        if (used + 1 >= cap)
            break;
        n = read(fds[0], out + used, cap - 1 - used);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            break;
        used += (size_t)n;
    }
    out[used] = '\0';
    (void)close(fds[0]);
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return -1;
}

/* 1 when this host lets an unprivileged process create a user+net namespace
 * (some distros turn that off; the netns checks then skip instead of fail). */
static int netns_available(void)
{
    pid_t pid = fork();
    int status = 0;

    if (pid == 0)
        _exit(unshare(CLONE_NEWUSER | CLONE_NEWNET) == 0 ? 0 : 1);
    if (pid < 0)
        return 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

int main(void)
{
    /* Argument parsing. */
    {
        const char *socket_path, *cgroup_root, *profile;
        int cmd_at, netns;
        char *ok1[] = { "run", "work", "--", "/bin/true", NULL };
        char *ok2[] = { "run", "--socket", "/tmp/s.sock", "work", "--",
                        "cmd", "-x", NULL };
        char *ok3[] = { "run", "--cgroup-root", "/tmp/cg", "--socket",
                        "/tmp/s.sock", "work", "--", "cmd", NULL };
        char *ok4[] = { "run", "--netns", "work", "--", "cmd", NULL };
        char *bad_opt[] = { "run", "work", "--socket", "/tmp/s.sock", NULL };
        char *ns_late[] = { "run", "work", "--", "--netns", NULL };

        MW_CHECK(parse_run_args(5, ok1, &socket_path, &cgroup_root, &netns,
                                &profile, &cmd_at));
        MW_CHECK(socket_path == NULL && cgroup_root == NULL && !netns &&
                 strcmp(profile, "work") == 0 && cmd_at == 3);
        MW_CHECK(parse_run_args(7, ok2, &socket_path, &cgroup_root, &netns,
                                &profile, &cmd_at));
        MW_CHECK(strcmp(socket_path, "/tmp/s.sock") == 0 && cmd_at == 5);
        MW_CHECK(parse_run_args(9, ok3, &socket_path, &cgroup_root, &netns,
                                &profile, &cmd_at));
        MW_CHECK(strcmp(cgroup_root, "/tmp/cg") == 0 && cmd_at == 7);
        MW_CHECK(parse_run_args(6, ok4, &socket_path, &cgroup_root, &netns,
                                &profile, &cmd_at));
        MW_CHECK(netns && cmd_at == 4);
        /* After --, --netns is the command, not our flag. */
        MW_CHECK(parse_run_args(5, ns_late, &socket_path, &cgroup_root,
                                &netns, &profile, &cmd_at));
        MW_CHECK(!netns && cmd_at == 3);
        MW_CHECK(!parse_run_args(1, ok1, &socket_path, &cgroup_root, &netns,
                                 &profile, &cmd_at));
        MW_CHECK(!parse_run_args(3, ok1, &socket_path, &cgroup_root, &netns,
                                 &profile, &cmd_at));
        MW_CHECK(!parse_run_args(5, bad_opt, &socket_path, &cgroup_root,
                                 &netns, &profile, &cmd_at));
        {
            char *no_dash[] = { "run", "work", "/bin/true", NULL };
            char *no_cmd[] = { "run", "work", "--", NULL };
            char *empty_cmd[] = { "run", "work", "--", "", NULL };
            char *sock_no_val[] = { "run", "--socket", NULL };
            char *ns_no_profile[] = { "run", "--netns", NULL };

            MW_CHECK(!parse_run_args(3, no_dash, &socket_path, &cgroup_root,
                                     &netns, &profile, &cmd_at));
            MW_CHECK(!parse_run_args(3, no_cmd, &socket_path, &cgroup_root,
                                     &netns, &profile, &cmd_at));
            MW_CHECK(!parse_run_args(4, empty_cmd, &socket_path, &cgroup_root,
                                     &netns, &profile, &cmd_at));
            MW_CHECK(!parse_run_args(2, sock_no_val, &socket_path,
                                     &cgroup_root, &netns, &profile, &cmd_at));
            MW_CHECK(!parse_run_args(2, ns_no_profile, &socket_path,
                                     &cgroup_root, &netns, &profile, &cmd_at));
        }
    }

    /* Profile -> TZ mapping. */
    {
        mw_profile p;
        char tz[MW_TZ_ID_MAX];

        memset(&p, 0, sizeof p);
        p.tz_mode = MW_TZ_CUSTOM;
        (void)snprintf(p.tz, sizeof p.tz, "%s", "Europe/Berlin");
        MW_CHECK(profile_tz(&p, "", tz, sizeof tz));
        MW_CHECK_STR(tz, "Europe/Berlin");

        (void)snprintf(p.tz, sizeof p.tz, "%s", "No/SuchZone");
        MW_CHECK(!profile_tz(&p, "", tz, sizeof tz));

        p.tz_mode = MW_TZ_SYSTEM;
        p.tz[0] = '\0';
        MW_CHECK(!profile_tz(&p, "Asia/Tehran", tz, sizeof tz));

        p.tz_mode = MW_TZ_FOLLOW_IP;
        MW_CHECK(profile_tz(&p, "Asia/Tehran", tz, sizeof tz));
        MW_CHECK_STR(tz, "Asia/Tehran");
        MW_CHECK(!profile_tz(&p, "", tz, sizeof tz));
        MW_CHECK(!profile_tz(&p, "weird zone!", tz, sizeof tz));
        MW_CHECK(!profile_tz(NULL, "UTC", tz, sizeof tz));
    }

    /* End-to-end against a real daemon with two seeded profiles. */
    {
        char dir[] = MW_TEST_TMP_DIR "/launcher-XXXXXX";
        char socket_path[256], log_path[256], profiles_path[256];
        char rules_path[256], history_path[256], config_path[256];
        char cgroup_root[256], work_group[384];
        char out[8192];
        pid_t pid;
        int status_code = 0, i, rc;

        MW_CHECK(mkdtemp(dir) != NULL);
        (void)snprintf(socket_path, sizeof socket_path, "%s/daemon.sock",
                       dir);
        (void)snprintf(log_path, sizeof log_path, "%s/events.log", dir);
        (void)snprintf(profiles_path, sizeof profiles_path, "%s/p.conf", dir);
        (void)snprintf(rules_path, sizeof rules_path, "%s/r.conf", dir);
        (void)snprintf(history_path, sizeof history_path, "%s/h.bin", dir);
        (void)snprintf(config_path, sizeof config_path, "%s/settings.conf",
                       dir);
        (void)snprintf(cgroup_root, sizeof cgroup_root, "%s/cgroup", dir);
        (void)snprintf(work_group, sizeof work_group,
                       "%s/maskwright-run/work", cgroup_root);
        {
            FILE *fp = fopen(profiles_path, "w");

            MW_CHECK(fp != NULL);
            if (fp) {
                (void)fputs("work||DE|custom|Europe/Berlin|de_DE.UTF-8\n"
                            "plain|||system||\n",
                            fp);
                (void)fclose(fp);
            }
        }
        pid = fork();
        if (pid == 0) {
            execl(MW_DAEMON_PATH, MW_DAEMON_PATH, "--socket", socket_path,
                  "--log", log_path, "--profiles", profiles_path, "--rules",
                  rules_path, "--history", history_path, "--config",
                  config_path, "--fw-backend", "mock", "--cgroup-root",
                  cgroup_root, (char *)NULL);
            _exit(127);
        }
        MW_CHECK(pid > 0);
        for (i = 0; i < 200 && access(socket_path, F_OK) != 0; i++)
            wait_ms(10);

        /* custom + locale land in the child's environment, and the daemon
         * prepared the profile's cgroup group under the test root. */
        {
            char *argv[] = { MW_RUN_PATH, "--socket", socket_path,
                             "--cgroup-root", cgroup_root, "work", "--",
                             "/usr/bin/env", NULL };
            struct stat st;

            rc = run_launcher(argv, out, sizeof out);
            MW_CHECK(rc == 0);
            MW_CHECK(strstr(out, "\nTZ=Europe/Berlin\n") != NULL);
            MW_CHECK(strstr(out, "\nLANG=de_DE.UTF-8\n") != NULL);
            MW_CHECK(strstr(out, "\nLC_ALL=de_DE.UTF-8\n") != NULL);
            MW_CHECK(stat(work_group, &st) == 0 && S_ISDIR(st.st_mode));
        }
        /* system unsets TZ even when the parent exported one. */
        {
            char *argv[] = { MW_RUN_PATH, "--socket", socket_path, "plain",
                             "--", "/usr/bin/env", NULL };

            (void)setenv("TZ", "Parent/Zone", 1);
            rc = run_launcher(argv, out, sizeof out);
            MW_CHECK(rc == 0);
            MW_CHECK(strstr(out, "TZ=Parent/Zone") == NULL);
            MW_CHECK(strstr(out, "\nTZ=") == NULL && strncmp(out, "TZ=", 3));
            (void)unsetenv("TZ");
        }
        /* Exit status propagates; unknown profile/command are errors. */
        {
            char *argv[] = { MW_RUN_PATH, "--socket", socket_path, "work",
                             "--", "/bin/false", NULL };
            char *argv2[] = { MW_RUN_PATH, "--socket", socket_path, "nope",
                              "--", "/bin/true", NULL };
            char *argv3[] = { MW_RUN_PATH, "--socket", socket_path, "work",
                              "--", "/no/such/command", NULL };

            MW_CHECK(run_launcher(argv, out, sizeof out) == 1);
            MW_CHECK(run_launcher(argv2, out, sizeof out) == 1);
            MW_CHECK(run_launcher(argv3, out, sizeof out) == 127);
        }
        /* Network namespace mode (M9.3): the profile environment still
         * applies, and the child can reach nothing (loopback only). */
        if (netns_available()) {
            char *argv[] = { MW_RUN_PATH, "--socket", socket_path,
                             "--cgroup-root", cgroup_root, "--netns", "work",
                             "--", "/usr/bin/env", NULL };
            char *argv_iso[] = {
                MW_RUN_PATH, "--socket", socket_path, "--netns", "work", "--",
                "python3", "-c",
                "import socket,sys\n"
                "s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)\n"
                "try:\n"
                " s.sendto(b'x',('1.1.1.1',53))\n"
                "except OSError:\n"
                " sys.exit(0)\n"
                "sys.exit(1)\n",
                NULL
            };

            rc = run_launcher(argv, out, sizeof out);
            MW_CHECK(rc == 0);
            MW_CHECK(strstr(out, "\nTZ=Europe/Berlin\n") != NULL);
            MW_CHECK(run_launcher(argv_iso, out, sizeof out) == 0);
        } else {
            printf("launcher: netns unavailable on this host, skipped\n");
        }

        (void)kill(pid, SIGTERM);
        MW_CHECK(waitpid(pid, &status_code, 0) == pid);
        MW_CHECK(WIFEXITED(status_code) && WEXITSTATUS(status_code) == 0);
    }

    if (mw_test_failures) {
        fprintf(stderr, "launcher: %d check(s) failed\n", mw_test_failures);
        return 1;
    }
    printf("launcher: all checks passed\n");
    return 0;
}
