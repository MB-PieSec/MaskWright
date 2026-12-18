/* systemd-resolved takeover through resolvectl (M4.2b). Two pieces: a parser
 * for the kernel's default-route tables and a fork/exec of one documented CLI
 * verb per link. Nothing is parsed out of resolvectl's output: exit status is
 * the interface, because its human-readable text is not one. */

#define _GNU_SOURCE

#include <mw/resolved.h>
#include <mw/mem.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MW_ROUTE_BUF     8192
#define MW_NS_MAX        64
#define MW_RESOLVECTL    "resolvectl"

struct mw_resolved {
    char nameserver[MW_NS_MAX];
    char links[MW_RESOLVED_MAX_LINKS][MW_IFNAME_MAX];
    size_t count;
};

/* Runs argv without a shell, like the nft backend. A missing resolvectl shows
 * up as exit 127 from the child.
 * shortcut: no timeout — a wedged resolved blocks the daemon until it answers;
 * add a reap timer if that is ever observed in the field. */
static mw_err run(const char *const argv[])
{
    pid_t pid;
    int status;

    pid = fork();
    if (pid < 0)
        return MW_ERR_IO;
    if (pid == 0) {
        execvp(argv[0], (char *const *)argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return MW_ERR_IO;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? MW_OK : MW_ERR_IO;
}

/* Copies the next line of *text into buf and advances *text. 0 at the end. */
static int next_line(const char **text, char *buf, size_t cap)
{
    const char *nl;
    size_t len;

    if (!text || !*text || **text == '\0')
        return 0;
    nl = strchr(*text, '\n');
    len = nl ? (size_t)(nl - *text) : strlen(*text);
    if (len >= cap)
        len = cap - 1;
    memcpy(buf, *text, len);
    buf[len] = '\0';
    *text = nl ? nl + 1 : *text + strlen(*text);
    return 1;
}

static size_t add_link(char names[][MW_IFNAME_MAX], size_t max, size_t count,
                       const char *name)
{
    size_t i;

    if (name[0] == '\0')
        return count;
    for (i = 0; i < count; i++) {
        if (strcmp(names[i], name) == 0)
            return count;
    }
    if (count == max)
        return count; /* full: the extra link keeps its own DNS */
    (void)snprintf(names[count], MW_IFNAME_MAX, "%s", name);
    return count + 1;
}

/* /proc/net/route: Iface Destination Gateway Flags RefCnt Use Metric Mask ...
 * The default route is destination 0 with mask 0; the UP flag and a real
 * interface keep out unreachable/throw routes. */
static size_t scan_v4(const char *text, char names[][MW_IFNAME_MAX], size_t max,
                      size_t count)
{
    char line[256];
    const char *p = text;

    while (next_line(&p, line, sizeof line)) {
        char iface[MW_IFNAME_MAX];
        unsigned long dest, flags, mask;

        if (sscanf(line, "%15s %lx %*x %lx %*x %*x %*x %lx", iface, &dest,
                   &flags, &mask) == 4 &&
            dest == 0 && mask == 0 && (flags & 0x1u) != 0 &&
            strcmp(iface, "lo") != 0)
            count = add_link(names, max, count, iface);
    }
    return count;
}

/* /proc/net/ipv6_route: Dest DestLen Src SrcLen Gateway Metric RefCnt Use Flags
 * Iface. The default route has destination :: and a zero prefix length; the
 * UP flag filters out the throw routes some managers install for ::/0. */
static size_t scan_v6(const char *text, char names[][MW_IFNAME_MAX], size_t max,
                      size_t count)
{
    char line[256];
    const char *p = text;

    while (next_line(&p, line, sizeof line)) {
        char dest[33];
        char iface[MW_IFNAME_MAX];
        unsigned len, flags;

        if (sscanf(line, "%32s %x %*32s %*x %*32s %*x %*x %*x %x %15s", dest,
                   &len, &flags, iface) == 4 &&
            len == 0 && strspn(dest, "0") == 32 && (flags & 0x1u) != 0 &&
            strcmp(iface, "lo") != 0)
            count = add_link(names, max, count, iface);
    }
    return count;
}

size_t mw_resolved_scan(const char *v4, const char *v6,
                        char names[][MW_IFNAME_MAX], size_t max)
{
    size_t count = 0;

    if (!names || max == 0)
        return 0;
    if (v4)
        count = scan_v4(v4, names, max, count);
    if (v6)
        count = scan_v6(v6, names, max, count);
    return count;
}

static mw_err read_proc(const char *path, char **out)
{
    char *buf;
    size_t n;
    FILE *f;

    *out = NULL;
    f = fopen(path, "r");
    if (!f)
        return MW_ERR_IO;
    buf = mw_calloc(1, MW_ROUTE_BUF);
    if (!buf) {
        fclose(f);
        return MW_ERR_NOMEM;
    }
    n = fread(buf, 1, MW_ROUTE_BUF - 1, f);
    fclose(f);
    buf[n] = '\0';
    *out = buf;
    return MW_OK;
}

mw_err mw_resolved_open(const char *nameserver, mw_resolved **out)
{
    mw_resolved *r;

    if (!nameserver || nameserver[0] == '\0' || !out)
        return MW_ERR_INVALID;
    *out = NULL;
    if (strlen(nameserver) >= MW_NS_MAX)
        return MW_ERR_RANGE;
    r = mw_calloc(1, sizeof *r);
    if (!r)
        return MW_ERR_NOMEM;
    (void)snprintf(r->nameserver, sizeof r->nameserver, "%s", nameserver);
    *out = r;
    return MW_OK;
}

mw_err mw_resolved_apply_tables(mw_resolved *r, const char *v4_text,
                                const char *v6_text, unsigned *changed)
{
    char names[MW_RESOLVED_MAX_LINKS][MW_IFNAME_MAX];
    size_t found;
    size_t i;
    size_t j;
    mw_err err = MW_OK;
    unsigned n = 0;

    if (changed)
        *changed = 0;
    if (!r)
        return MW_ERR_INVALID;
    found = mw_resolved_scan(v4_text, v6_text, names, MW_RESOLVED_MAX_LINKS);

    for (i = 0; i < found; i++) {
        const char *argv[5];
        int known = 0;

        for (j = 0; j < r->count; j++) {
            if (strcmp(r->links[j], names[i]) == 0)
                known = 1;
        }
        /* Do not touch an unknown link we cannot record: revert must be able
         * to restore every link this call changes. */
        if (!known && r->count >= MW_RESOLVED_MAX_LINKS)
            continue;
        /* Known links are set again on every call, not just new ones: DHCP or
         * NetworkManager can replace a link's DNS after we set it. */
        argv[0] = MW_RESOLVECTL;
        argv[1] = "dns";
        argv[2] = names[i];
        argv[3] = r->nameserver;
        argv[4] = NULL;
        if (run(argv) != MW_OK) {
            if (err == MW_OK)
                err = MW_ERR_IO;
            continue;
        }
        if (!known && r->count < MW_RESOLVED_MAX_LINKS) {
            (void)snprintf(r->links[r->count], MW_IFNAME_MAX, "%s", names[i]);
            r->count++;
            n++;
        }
    }
    if (changed)
        *changed = n;
    return err;
}

mw_err mw_resolved_apply(mw_resolved *r, unsigned *changed)
{
    char *v4 = NULL;
    char *v6 = NULL;
    mw_err err;

    if (!r)
        return MW_ERR_INVALID;
    if (read_proc("/proc/net/route", &v4) != MW_OK)
        return MW_ERR_IO;
    (void)read_proc("/proc/net/ipv6_route", &v6); /* absent without IPv6 */
    err = mw_resolved_apply_tables(r, v4, v6, changed);
    free(v4);
    free(v6);
    return err;
}

mw_err mw_resolved_revert(mw_resolved *r)
{
    mw_err err = MW_OK;
    size_t kept = 0;
    size_t i;

    if (!r)
        return MW_ERR_INVALID;
    for (i = 0; i < r->count; i++) {
        const char *argv[4];

        argv[0] = MW_RESOLVECTL;
        argv[1] = "revert";
        argv[2] = r->links[i];
        argv[3] = NULL;
        if (run(argv) != MW_OK) {
            /* Keep the link so a later revert can retry it. */
            if (kept != i)
                memcpy(r->links[kept], r->links[i], MW_IFNAME_MAX);
            kept++;
            err = MW_ERR_IO;
        }
    }
    r->count = kept;
    return err;
}

size_t mw_resolved_link_count(const mw_resolved *r)
{
    return r ? r->count : 0;
}

void mw_resolved_close(mw_resolved *r)
{
    if (!r)
        return;
    mw_memzero(r, sizeof *r);
    free(r);
}
