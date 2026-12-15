#define _POSIX_C_SOURCE 200809L

#include <mw/ipcheck.h>
#include <mw/rules.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define MW_RULE_FIELDS   4
#define MW_RULE_LINE_MAX 256

static const char *const match_names[] = { "site", "domain", "app", "cgroup" };
static const char *const action_names[] = { "profile", "ip", "block",
                                           "direct" };

/* Accepts printable ASCII minus the three characters that would need escaping
 * in the line format or in JSON. Empty fields are the caller's business. */
static int field_ok(const char *s, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        unsigned char ch = (unsigned char)s[i];

        if (ch < 0x20 || ch >= 0x7f || ch == '|' || ch == '"' || ch == '\\')
            return 0;
    }
    return 1;
}

/* Dot-separated labels of [a-z0-9-]: no empty label, none starting or ending
 * with '-'. allow_wild permits exactly one leading "*." (domain patterns). */
static int hostname_ok(const char *s, int allow_wild)
{
    size_t label = 0;
    size_t i;

    if (allow_wild && s[0] == '*' && s[1] == '.') {
        s += 2;
    } else if (s[0] == '*') {
        return 0;
    }
    for (i = 0;; i++) {
        char c = s[i];

        if (c == '.' || c == '\0') {
            if (label == 0 || label > 63)
                return 0;
            if (s[i - label] == '-' || s[i - 1] == '-')
                return 0;
            if (c == '\0')
                return 1;
            label = 0;
            continue;
        }
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'))
            return 0;
        label++;
    }
}

/* Relative cgroup v2 path: components of [A-Za-z0-9_.:-], no leading or
 * trailing '/', no empty, "." or ".." component. */
static int cgroup_ok(const char *s)
{
    size_t i = 0;

    if (!s[0] || s[0] == '/')
        return 0;
    while (s[i]) {
        size_t start = i;
        size_t len;

        while (s[i] && s[i] != '/') {
            char c = s[i];

            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                  c == '.' || c == ':'))
                return 0;
            i++;
        }
        len = i - start;
        if (len == 0 || (len == 1 && s[start] == '.') ||
            (len == 2 && s[start] == '.' && s[start + 1] == '.'))
            return 0;
        if (s[i] == '/') {
            i++;
            if (!s[i])
                return 0;
        }
    }
    return 1;
}

static size_t cgroup_level(const char *path)
{
    size_t level = 1;

    for (; *path; path++) {
        if (*path == '/')
            level++;
    }
    return level;
}

static int match_index(mw_rule_match match)
{
    return match >= MW_RULE_SITE && match <= MW_RULE_CGROUP;
}

static int action_index(mw_rule_action action)
{
    return action >= MW_RULE_REQUIRE_PROFILE && action <= MW_RULE_DIRECT;
}

static mw_err parse_match(const char *s, size_t len, mw_rule_match *out)
{
    size_t i;

    for (i = 0; i < 4; i++) {
        if (strlen(match_names[i]) == len &&
            memcmp(match_names[i], s, len) == 0) {
            *out = (mw_rule_match)i;
            return MW_OK;
        }
    }
    return MW_ERR_PARSE;
}

static mw_err parse_action(const char *s, size_t len, mw_rule_action *out)
{
    size_t i;

    for (i = 0; i < 4; i++) {
        if (strlen(action_names[i]) == len &&
            memcmp(action_names[i], s, len) == 0) {
            *out = (mw_rule_action)i;
            return MW_OK;
        }
    }
    return MW_ERR_PARSE;
}

/* Copies and validates the pattern. Hostnames are lower-cased, the only
 * normalization they need; app keys keep their case (paths are case-sensitive
 * on Linux). */
static mw_err set_pattern(mw_rule *r, const char *src, size_t len)
{
    size_t i;

    if (len == 0 || len >= sizeof r->pattern || !field_ok(src, len))
        return MW_ERR_INVALID;
    memcpy(r->pattern, src, len);
    r->pattern[len] = '\0';

    if (r->match == MW_RULE_SITE || r->match == MW_RULE_DOMAIN) {
        for (i = 0; i < len; i++) {
            char c = r->pattern[i];

            if (c >= 'A' && c <= 'Z')
                r->pattern[i] = (char)(c - 'A' + 'a');
        }
        if (!hostname_ok(r->pattern, r->match == MW_RULE_DOMAIN))
            return MW_ERR_INVALID;
    } else if (r->match == MW_RULE_CGROUP) {
        if (!cgroup_ok(r->pattern))
            return MW_ERR_INVALID;
    }
    return MW_OK;
}

static mw_err set_target(mw_rule *r, const char *src, size_t len)
{
    mw_public_ip ip;

    if (len >= sizeof r->target || !field_ok(src, len))
        return MW_ERR_INVALID;

    if (r->action == MW_RULE_BLOCK || r->action == MW_RULE_DIRECT)
        return len == 0 ? MW_OK : MW_ERR_INVALID;
    if (len == 0)
        return MW_ERR_INVALID;

    if (r->action == MW_RULE_REQUIRE_PROFILE) {
        memcpy(r->target, src, len);
        r->target[len] = '\0';
        return MW_OK;
    }

    /* require-ip: a literal address (canonicalized) or an ISO country code. */
    if (len == 2 && ((src[0] >= 'A' && src[0] <= 'Z') ||
                     (src[0] >= 'a' && src[0] <= 'z')) &&
        ((src[1] >= 'A' && src[1] <= 'Z') ||
         (src[1] >= 'a' && src[1] <= 'z'))) {
        char c0 = src[0], c1 = src[1];

        if (c0 >= 'a')
            c0 = (char)(c0 - 'a' + 'A');
        if (c1 >= 'a')
            c1 = (char)(c1 - 'a' + 'A');
        r->target[0] = c0;
        r->target[1] = c1;
        r->target[2] = '\0';
        return MW_OK;
    }
    if (mw_ip_parse(src, len, &ip) != MW_OK)
        return MW_ERR_INVALID;
    (void)snprintf(r->target, sizeof r->target, "%s", ip.address);
    return MW_OK;
}

/* Re-validates a stored rule; format and compile never emit unvalidated text. */
static mw_err rule_check(const mw_rule *r)
{
    mw_rule copy;

    if (!match_index(r->match) || !action_index(r->action))
        return MW_ERR_INVALID;
    memset(&copy, 0, sizeof copy);
    copy.match = r->match;
    copy.action = r->action;
    if (set_pattern(&copy, r->pattern, strlen(r->pattern)) != MW_OK)
        return MW_ERR_INVALID;
    if (strcmp(copy.pattern, r->pattern) != 0)
        return MW_ERR_INVALID; /* not in canonical form */
    if (set_target(&copy, r->target, strlen(r->target)) != MW_OK)
        return MW_ERR_INVALID;
    return strcmp(copy.target, r->target) == 0 ? MW_OK : MW_ERR_INVALID;
}

static mw_err parse_line(const char *line, size_t len, mw_rule *r)
{
    const char *field[MW_RULE_FIELDS];
    size_t flen[MW_RULE_FIELDS];
    size_t fields = 0;
    size_t start = 0;
    size_t i;
    mw_err rc;

    if (len == 0 || len >= MW_RULE_LINE_MAX)
        return MW_ERR_RANGE;
    memset(r, 0, sizeof *r);

    for (i = 0; i <= len; i++) {
        if (i == len || line[i] == '|') {
            if (fields == MW_RULE_FIELDS)
                return MW_ERR_PARSE; /* too many separators */
            field[fields] = line + start;
            flen[fields] = i - start;
            fields++;
            start = i + 1;
        }
    }
    if (fields != MW_RULE_FIELDS)
        return MW_ERR_PARSE;

    rc = parse_match(field[0], flen[0], &r->match);
    if (rc == MW_OK)
        rc = set_pattern(r, field[1], flen[1]);
    if (rc == MW_OK)
        rc = parse_action(field[2], flen[2], &r->action);
    if (rc == MW_OK)
        rc = set_target(r, field[3], flen[3]);
    return rc;
}

mw_err mw_rules_parse(mw_rule_set *out, const char *text, size_t len)
{
    mw_rule_set parsed;
    size_t pos = 0;

    if (!out || (!text && len > 0))
        return MW_ERR_INVALID;
    parsed.count = 0;

    while (pos < len) {
        const char *line = text + pos;
        const char *nl = memchr(line, '\n', len - pos);
        size_t llen = nl ? (size_t)(nl - line) : len - pos;
        mw_err rc;

        pos += llen + (nl ? 1 : 0);
        if (llen > 0 && line[llen - 1] == '\r')
            llen--;
        if (llen == 0 || line[0] == '#')
            continue;
        if (parsed.count == MW_RULE_MAX)
            return MW_ERR_RANGE;
        rc = parse_line(line, llen, &parsed.items[parsed.count]);
        if (rc != MW_OK)
            return rc;
        parsed.count++;
    }
    *out = parsed;
    return MW_OK;
}

mw_err mw_rules_format(const mw_rule_set *set, char *out, size_t cap,
                       size_t *used)
{
    size_t i;
    size_t off = 0;

    if (!set || !out || cap == 0)
        return MW_ERR_INVALID;
    if (set->count > MW_RULE_MAX)
        return MW_ERR_RANGE;

    for (i = 0; i < set->count; i++) {
        const mw_rule *r = &set->items[i];
        int n;

        if (rule_check(r) != MW_OK)
            return MW_ERR_INVALID;
        n = snprintf(out + off, cap - off, "%s|%s|%s|%s\n",
                     match_names[r->match], r->pattern,
                     action_names[r->action], r->target);
        if (n < 0 || (size_t)n >= cap - off)
            return MW_ERR_RANGE;
        off += (size_t)n;
    }
    out[off] = '\0'; /* off < cap: every append checked the room */
    if (used)
        *used = off;
    return MW_OK;
}

mw_err mw_rules_load(const char *path, mw_rule_set *out)
{
    char text[MW_RULE_TEXT_MAX + 1];
    size_t len = 0;
    int fd;

    if (!path || !out)
        return MW_ERR_INVALID;
    out->count = 0;

    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return errno == ENOENT ? MW_OK : MW_ERR_IO;
    while (len < sizeof text) {
        ssize_t n = read(fd, text + len, sizeof text - len);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            (void)close(fd);
            return MW_ERR_IO;
        }
        if (n == 0)
            break;
        len += (size_t)n;
    }
    (void)close(fd);
    if (len > MW_RULE_TEXT_MAX)
        return MW_ERR_RANGE;
    return mw_rules_parse(out, text, len);
}

mw_err mw_rules_save(const char *path, const mw_rule_set *set)
{
    char text[MW_RULE_TEXT_MAX];
    char tmp[PATH_MAX];
    size_t len = 0;
    size_t off = 0;
    int fd;
    int n;
    mw_err rc;

    if (!path || !set)
        return MW_ERR_INVALID;
    rc = mw_rules_format(set, text, sizeof text, &len);
    if (rc != MW_OK)
        return rc;

    n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof tmp)
        return MW_ERR_RANGE;
    (void)unlink(tmp);

    /* Same directory as the target, so rename() stays atomic; O_EXCL stops a
     * pre-existing temp file (or symlink) from being followed. */
    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0)
        return MW_ERR_IO;
    while (off < len) {
        ssize_t w = write(fd, text + off, len - off);

        if (w < 0 && errno == EINTR)
            continue;
        if (w <= 0)
            break;
        off += (size_t)w;
    }
    if (off != len || fchmod(fd, 0600) != 0 || fsync(fd) != 0 ||
        close(fd) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    return MW_OK;
}

mw_err mw_rules_compile_nft(const mw_rule_set *set, char *out, size_t cap,
                            size_t *used)
{
    size_t i;
    size_t off = 0;

    if (!set || !out || cap == 0)
        return MW_ERR_INVALID;
    if (set->count > MW_RULE_MAX)
        return MW_ERR_RANGE;
    out[0] = '\0';

    for (i = 0; i < set->count; i++) {
        const mw_rule *r = &set->items[i];
        const char *verdict;
        int n;

        if (rule_check(r) != MW_OK)
            return MW_ERR_INVALID;
        if (r->match != MW_RULE_CGROUP)
            continue; /* nftables matches no hostname or executable */
        if (r->action == MW_RULE_BLOCK)
            verdict = "drop";
        else if (r->action == MW_RULE_DIRECT)
            verdict = "accept";
        else
            continue; /* profile/ip need the launcher or the resolver */
        n = snprintf(out + off, cap - off,
                     "        socket cgroupv2 level %zu \"%s\" %s\n",
                     cgroup_level(r->pattern), r->pattern, verdict);
        if (n < 0 || (size_t)n >= cap - off)
            return MW_ERR_RANGE;
        off += (size_t)n;
    }
    if (used)
        *used = off;
    return MW_OK;
}

static int dns_name_match(const mw_rule *r, const char *qname)
{
    if (r->match == MW_RULE_SITE)
        return strcmp(r->pattern, qname) == 0;
    if (r->match == MW_RULE_DOMAIN) {
        size_t plen = strlen(r->pattern);
        size_t qlen = strlen(qname);

        if (r->pattern[0] == '*') { /* "*.suffix": <label>.suffix, label non-empty */
            const char *suffix = r->pattern + 1; /* ".suffix" */
            size_t slen = plen - 1;

            return qlen > slen &&
                   strcmp(qname + qlen - slen, suffix) == 0 &&
                   qname[qlen - slen - 1] != '.';
        }
        return strcmp(r->pattern, qname) == 0;
    }
    return 0;
}

static const mw_profile *find_profile(const mw_profile_set *profiles,
                                      const char *name)
{
    size_t i;

    if (!profiles)
        return NULL;
    for (i = 0; i < profiles->count; i++) {
        if (strcmp(profiles->items[i].name, name) == 0)
            return &profiles->items[i];
    }
    return NULL;
}

/* Current-identity check for one require rule. An empty expectation is
 * satisfied by anything known; an unknown current value satisfies nothing
 * pinned. A missing profile fails closed. */
static int identity_satisfied(const mw_rule *r,
                              const mw_profile_set *profiles,
                              const char *current_ip,
                              const char *country)
{
    const mw_profile *p;
    int two_letter;

    if (r->action == MW_RULE_REQUIRE_PROFILE) {
        p = find_profile(profiles, r->target);
        if (!p)
            return 0; /* dangling reference: refuse */
        if (p->expect_ip[0] && strcmp(p->expect_ip, current_ip) != 0)
            return 0;
        if (p->country[0] && strcmp(p->country, country) != 0)
            return 0;
        return 1;
    }
    /* require-ip: target is an IP literal or a two-letter country. */
    two_letter = r->target[0] && r->target[1] && !r->target[2] &&
                 r->target[0] >= 'A' && r->target[0] <= 'Z' &&
                 r->target[1] >= 'A' && r->target[1] <= 'Z';
    if (two_letter)
        return country[0] && strcmp(r->target, country) == 0;
    return current_ip[0] && strcmp(r->target, current_ip) == 0;
}

const mw_rule *mw_rules_site_match(const mw_rule_set *set, const char *qname)
{
    size_t i;

    if (!set || !qname)
        return NULL;
    for (i = 0; i < set->count; i++) {
        if (dns_name_match(&set->items[i], qname))
            return &set->items[i];
    }
    return NULL;
}

mw_rules_dns_decision mw_rules_dns_decide(const mw_rule_set *set,
                                          const mw_profile_set *profiles,
                                          const char *qname,
                                          const char *current_ip,
                                          const char *country)
{
    const mw_rule *r;

    if (!current_ip)
        current_ip = "";
    if (!country)
        country = "";
    r = mw_rules_site_match(set, qname);
    if (!r)
        return MW_RULES_DNS_ALLOW;
    if (r->action == MW_RULE_BLOCK)
        return MW_RULES_DNS_REFUSE;
    if (r->action == MW_RULE_DIRECT)
        return MW_RULES_DNS_ALLOW;
    return identity_satisfied(r, profiles, current_ip, country)
               ? MW_RULES_DNS_ALLOW
               : MW_RULES_DNS_REFUSE;
}
