/* maskwright-run: launch one command under a profile (Tier 2, F22, M9.1).
 *
 * The profile comes from the daemon over IPC (the daemon is the authority for
 * profiles and geo state); this program only turns it into environment
 * variables and joins the profile's cgroup group, which the daemon prepares
 * and hands to the calling user (M9.2, launch-prep). Nothing here needs
 * root: where the group cannot be prepared or joined the command still
 * launches with the profile environment and a warning says so. With --netns
 * (M9.3) the child additionally gets a private network namespace with only
 * loopback up — fully isolated, no external connectivity. The Apps screen
 * that drives this is M9.4. */
#define _GNU_SOURCE

#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/profile.h>
#include <mw/tz.h>
#include <errno.h>
#include <net/if.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define MW_RUN_CGROUP_ROOT "/sys/fs/cgroup"

/* One framed request, like the UI client's. Returns 1 on an ok reply, -1 on
 * a refusal, 0 when the daemon could not be reached or answered nonsense. */
static int call_daemon(const char *socket_path, const char *request,
                       mw_json_obj *reply)
{
    const void *body = NULL;
    size_t len = 0;
    mw_ipc_conn *conn = NULL;
    uint64_t id, ok;
    mw_err rc;

    rc = mw_ipc_client_connect(socket_path, &conn);
    if (rc != MW_OK)
        return 0;
    rc = mw_ipc_conn_send(conn, request, strlen(request));
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc == MW_OK)
        rc = mw_json_parse(body, len, reply);
    mw_ipc_conn_close(conn);
    if (rc != MW_OK || !mw_json_uint(reply, "id", &id) || id != 1 ||
        !mw_json_uint(reply, "ok", &ok))
        return 0;
    return ok == 1 ? 1 : -1;
}

/* The TZ value for this profile, or an empty string when the system zone
 * should be inherited (unset in the child). custom uses the profile id,
 * follow-ip the geo timezone; an id that does not validate is treated as
 * system and *warned about by the caller* via the return of 0 with the bad
 * id copied out — simpler: this returns 1 only for a usable id. */
static int profile_tz(const mw_profile *profile, const char *geo_tz,
                      char *out, size_t cap)
{
    const char *id = NULL;

    if (!profile || !out || cap == 0)
        return 0;
    out[0] = '\0';
    if (profile->tz_mode == MW_TZ_CUSTOM)
        id = profile->tz;
    else if (profile->tz_mode == MW_TZ_FOLLOW_IP)
        id = geo_tz;
    if (!id || !id[0] || mw_tz_validate(id) != MW_OK)
        return 0;
    (void)snprintf(out, cap, "%s", id);
    return 1;
}

/* Parses [--socket PATH] [--cgroup-root PATH] [--netns] <profile> -- <cmd>...
 * in any option order. On success the two path options are NULL when not
 * given, netns_out is 0/1, profile_out the profile name and cmd_at the first
 * command argument (the rest of argv belongs to the command). 0 on error. */
static int parse_run_args(int argc, char **argv, const char **socket_path,
                          const char **cgroup_root, int *netns_out,
                          const char **profile, int *cmd_at)
{
    int i = 1;

    *socket_path = NULL;
    *cgroup_root = NULL;
    *netns_out = 0;
    *profile = NULL;
    *cmd_at = -1;
    while (i < argc) {
        if (strcmp(argv[i], "--socket") == 0 ||
            strcmp(argv[i], "--cgroup-root") == 0) {
            if (i + 1 >= argc)
                return 0;
            if (strcmp(argv[i], "--socket") == 0)
                *socket_path = argv[i + 1];
            else
                *cgroup_root = argv[i + 1];
            i += 2;
        } else if (strcmp(argv[i], "--netns") == 0) {
            *netns_out = 1;
            i++;
        } else {
            break;
        }
    }
    if (i >= argc)
        return 0;
    *profile = argv[i++];
    if (i >= argc || strcmp(argv[i], "--") != 0)
        return 0;
    i++;
    if (i >= argc || !argv[i][0])
        return 0;
    *cmd_at = i;
    return 1;
}

/* Writes text to a proc file the child owns after unshare. */
static int write_proc(const char *path, const char *text)
{
    FILE *fp = fopen(path, "w");

    if (!fp)
        return -1;
    if (fputs(text, fp) == EOF) {
        (void)fclose(fp);
        return -1;
    }
    return fclose(fp) == 0 ? 0 : -1;
}

/* Creates a private user+network namespace and brings loopback up, so the
 * command has no route anywhere (M9.3). Runs in the child after fork, after
 * the cgroup join (which needs host credentials). 0 on success; on failure
 * the caller exits rather than launching connected behind the user's back. */
static int enter_netns(void)
{
    char text[64];
    uid_t uid = getuid(); /* before unshare: afterwards this reads 65534 */
    gid_t gid = getgid();
    int fd;

    if (unshare(CLONE_NEWUSER | CLONE_NEWNET) != 0) {
        (void)dprintf(2, "%s-run: cannot create network namespace: %s\n",
                      MW_PRODUCT_SLUG, strerror(errno));
        return -1;
    }
    /* Map only our own uid/gid inside: the one mapping an unprivileged user
     * is allowed, and enough for the command to run as itself. */
    if (write_proc("/proc/self/setgroups", "deny") != 0 ||
        snprintf(text, sizeof text, "%d %d 1\n", (int)uid, (int)uid) >=
            (int)sizeof text ||
        write_proc("/proc/self/uid_map", text) != 0 ||
        snprintf(text, sizeof text, "%d %d 1\n", (int)gid, (int)gid) >=
            (int)sizeof text ||
        write_proc("/proc/self/gid_map", text) != 0) {
        (void)dprintf(2, "%s-run: cannot map ids in network namespace: %s\n",
                      MW_PRODUCT_SLUG, strerror(errno));
        return -1;
    }
    (void)setgid(gid);
    (void)setuid(uid);

    fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        (void)dprintf(2, "%s-run: cannot open socket for loopback: %s\n",
                      MW_PRODUCT_SLUG, strerror(errno));
        return -1;
    }
    {
        struct ifreq req;

        memset(&req, 0, sizeof req);
        (void)snprintf(req.ifr_name, sizeof req.ifr_name, "%s", "lo");
        req.ifr_flags = IFF_UP | IFF_RUNNING;
        if (ioctl(fd, SIOCSIFFLAGS, &req) != 0) {
            (void)dprintf(2, "%s-run: cannot bring loopback up: %s\n",
                          MW_PRODUCT_SLUG, strerror(errno));
            (void)close(fd);
            return -1;
        }
    }
    (void)close(fd);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
            "usage: %s-run [--socket PATH] [--cgroup-root PATH] [--netns]"
            " <profile> -- <command> [args...]\n"
            "  Runs the command with the profile's timezone and locale in its\n"
            "  environment, in the profile's cgroup group when the daemon\n"
            "  prepared one. --netns isolates it in a private network\n"
            "  namespace with loopback only (no external connectivity).\n",
            MW_PRODUCT_SLUG);
}

/* Best-effort: puts the caller in the profile group just before exec. Runs
 * in the child; a failure only loses the grouping, never the launch, but it
 * is said out loud because the firewall rules key on this group. */
static void join_cgroup(const char *group_abs)
{
    char procs[640];
    char pid_text[32];
    int n;
    FILE *fp;

    if (!group_abs[0])
        return;
    n = snprintf(procs, sizeof procs, "%s/cgroup.procs", group_abs);
    if (n < 0 || (size_t)n >= sizeof procs) {
        (void)dprintf(2, "%s-run: warning: cgroup path too long; "
                         "launching without grouping\n",
                      MW_PRODUCT_SLUG);
        return;
    }
    fp = fopen(procs, "w");
    if (!fp) {
        (void)dprintf(2, "%s-run: warning: cannot join cgroup %s (%s); "
                         "launching without grouping\n",
                      MW_PRODUCT_SLUG, group_abs, strerror(errno));
        return;
    }
    (void)snprintf(pid_text, sizeof pid_text, "%ld\n", (long)getpid());
    (void)fputs(pid_text, fp);
    (void)fclose(fp);
}

int main(int argc, char **argv)
{
    const char *socket_opt, *cgroup_root_opt, *profile_name;
    char socket_path[256];
    char cgroup_root_buf[512];
    char group_rel[MW_PROFILE_NAME_MAX + 64] = "";
    char group_abs[640] = "";
    char tz_value[MW_TZ_ID_MAX];
    char geo_tz[MW_TZ_ID_MAX] = "";
    mw_profile_set profiles;
    mw_json_obj reply;
    const mw_profile *profile = NULL;
    const char *text;
    const char *cgroup_root;
    int cmd_at, have_tz, netns = 0, status = 0;
    size_t i;
    pid_t pid;

    if (!parse_run_args(argc, argv, &socket_opt, &cgroup_root_opt, &netns,
                        &profile_name, &cmd_at)) {
        usage();
        return 2;
    }
    if (socket_opt) {
        if (strlen(socket_opt) >= sizeof socket_path) {
            fprintf(stderr, "%s-run: socket path too long\n",
                    MW_PRODUCT_SLUG);
            return 2;
        }
        (void)snprintf(socket_path, sizeof socket_path, "%s", socket_opt);
    } else if (mw_ipc_default_path(socket_path, sizeof socket_path) !=
               MW_OK) {
        fprintf(stderr, "%s-run: socket path too long\n", MW_PRODUCT_SLUG);
        return 2;
    }

    if (call_daemon(socket_path, "{\"id\":1,\"cmd\":\"profiles\"}",
                    &reply) != 1) {
        fprintf(stderr,
                "%s-run: cannot read profiles from the daemon at %s "
                "(is it running?)\n",
                MW_PRODUCT_SLUG, socket_path);
        return 1;
    }
    text = mw_json_str(&reply, "profiles");
    if (!text ||
        mw_profiles_parse(&profiles, text, strlen(text)) != MW_OK) {
        fprintf(stderr, "%s-run: daemon sent an unusable profile list\n",
                MW_PRODUCT_SLUG);
        return 1;
    }
    for (i = 0; i < profiles.count; i++) {
        if (strcmp(profiles.items[i].name, profile_name) == 0)
            profile = &profiles.items[i];
    }
    if (!profile) {
        fprintf(stderr, "%s-run: no such profile '%s'\n", MW_PRODUCT_SLUG,
                profile_name);
        return 1;
    }

    /* Geo timezone for follow-ip profiles; absence just means unset. */
    if (call_daemon(socket_path, "{\"id\":1,\"cmd\":\"status\"}", &reply) ==
        1) {
        text = mw_json_str(&reply, "timezone");
        if (text)
            (void)snprintf(geo_tz, sizeof geo_tz, "%s", text);
    }
    have_tz = profile_tz(profile, geo_tz, tz_value, sizeof tz_value);
    if (!have_tz && profile->tz_mode == MW_TZ_CUSTOM)
        fprintf(stderr, "%s-run: warning: profile timezone '%s' is not "
                        "usable here; inheriting the system zone\n",
                MW_PRODUCT_SLUG, profile->tz);
    if (!have_tz && profile->tz_mode == MW_TZ_FOLLOW_IP)
        fprintf(stderr, "%s-run: warning: no geo timezone known; "
                        "inheriting the system zone\n",
                MW_PRODUCT_SLUG);
    cgroup_root = MW_RUN_CGROUP_ROOT;
    if (cgroup_root_opt) {
        if (strlen(cgroup_root_opt) >= sizeof cgroup_root_buf) {
            fprintf(stderr, "%s-run: cgroup root path too long\n",
                    MW_PRODUCT_SLUG);
            return 2;
        }
        (void)snprintf(cgroup_root_buf, sizeof cgroup_root_buf, "%s",
                       cgroup_root_opt);
        cgroup_root = cgroup_root_buf;
    } else {
        (void)snprintf(cgroup_root_buf, sizeof cgroup_root_buf, "%s",
                       MW_RUN_CGROUP_ROOT);
        cgroup_root = cgroup_root_buf;
    }

    /* Ask the daemon to prepare (and hand over) this profile's cgroup group.
     * Profile names cannot contain '"' or '\' (the profile format forbids
     * them), so the name embeds safely. Any failure degrades to environment
     * only, loudly. */
    {
        char prep[320];

        if (snprintf(prep, sizeof prep,
                     "{\"id\":1,\"cmd\":\"launch-prep\",\"profile\":\"%s\"}",
                     profile_name) < (int)sizeof prep &&
            call_daemon(socket_path, prep, &reply) == 1)
            text = mw_json_str(&reply, "group");
        else
            text = NULL;
        if (text && text[0])
            (void)snprintf(group_rel, sizeof group_rel, "%s", text);
    }
    if (!group_rel[0]) {
        fprintf(stderr, "%s-run: warning: no cgroup group for profile "
                        "'%s'; launching with environment only\n",
                MW_PRODUCT_SLUG, profile_name);
    } else if (snprintf(group_abs, sizeof group_abs, "%s/%s", cgroup_root,
                        group_rel) >= (int)sizeof group_abs) {
        fprintf(stderr, "%s-run: warning: cgroup path too long; launching "
                        "with environment only\n",
                MW_PRODUCT_SLUG);
        group_abs[0] = '\0';
    }

    pid = fork();
    if (pid < 0) {
        fprintf(stderr, "%s-run: fork failed: %s\n", MW_PRODUCT_SLUG,
                strerror(errno));
        return 1;
    }
    if (pid == 0) {
        join_cgroup(group_abs);
        if (netns && enter_netns() != 0)
            _exit(125);
        if (have_tz)
            (void)setenv("TZ", tz_value, 1);
        else
            (void)unsetenv("TZ"); /* system mode: truly the system zone */
        if (profile->locale[0]) {
            (void)setenv("LANG", profile->locale, 1);
            (void)setenv("LC_ALL", profile->locale, 1);
        }
        execvp(argv[cmd_at], &argv[cmd_at]);
        (void)dprintf(2, "%s-run: cannot run '%s': %s\n", MW_PRODUCT_SLUG,
                      argv[cmd_at], strerror(errno));
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            status = 0;
            break;
        }
    }
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return 1;
}
