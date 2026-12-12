/* maskwrightctl: small IPC client, plus local firewall commands. */
#define _POSIX_C_SOURCE 200809L

#include <mw/branding.h>
#include <mw/ipc.h>
#include <mw/json.h>
#include <mw/nft_rules.h>
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MW_CTL_ID 1u

static void usage(void)
{
    fprintf(stderr,
            "usage: %sctl [--socket PATH] status\n"
            "       %sctl fw dry-run [--pin IP:PORT]... [--allow-lan]\n",
            MW_PRODUCT_SLUG, MW_PRODUCT_SLUG);
}

/* Accepts 1.2.3.4:51820 or [2001:db8::1]:51820. Port 0 and hostnames are
 * rejected: the endpoint must be a literal address to be pinnable. */
static mw_err parse_pin(const char *s, mw_nft_pin *pin)
{
    const char *host = s;
    const char *colon;
    char hostbuf[MW_NFT_ADDR_MAX];
    struct in_addr a4;
    struct in6_addr a6;
    unsigned long port;
    char *end;
    size_t host_len;

    if (s[0] == '[') {
        const char *close = strchr(s, ']');

        if (!close || close[1] != ':')
            return MW_ERR_INVALID;
        host = s + 1;
        host_len = (size_t)(close - host);
        colon = close + 1;
    } else {
        colon = strrchr(s, ':');
        if (!colon)
            return MW_ERR_INVALID;
        host_len = (size_t)(colon - s);
    }
    if (host_len == 0 || host_len >= sizeof hostbuf)
        return MW_ERR_INVALID;
    memcpy(hostbuf, host, host_len);
    hostbuf[host_len] = '\0';

    if (inet_pton(AF_INET, hostbuf, &a4) != 1 &&
        inet_pton(AF_INET6, hostbuf, &a6) != 1)
        return MW_ERR_INVALID;

    errno = 0;
    port = strtoul(colon + 1, &end, 10);
    if (errno != 0 || *end != '\0' || port < 1 || port > 65535)
        return MW_ERR_INVALID;

    memcpy(pin->addr, hostbuf, host_len + 1);
    pin->port = (unsigned)port;
    return MW_OK;
}

/* Local, read-only preview. Never opens a socket and never runs nft. */
static int fw_cmd(int argc, char **argv)
{
    mw_nft_config cfg;
    char rules[4096];
    mw_err rc;
    int i;

    if (argc < 1 || strcmp(argv[0], "dry-run") != 0) {
        usage();
        return 2;
    }

    memset(&cfg, 0, sizeof cfg);
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--allow-lan") == 0) {
            cfg.allow_lan = 1;
        } else if (strcmp(argv[i], "--pin") == 0) {
            if (i + 1 >= argc || cfg.pin_count == MW_NFT_MAX_PINS) {
                fprintf(stderr, "%sctl: --pin needs IP:PORT (max %d)\n",
                        MW_PRODUCT_SLUG, MW_NFT_MAX_PINS);
                return 2;
            }
            if (parse_pin(argv[++i], &cfg.pins[cfg.pin_count]) != MW_OK) {
                fprintf(stderr,
                        "%sctl: bad --pin '%s' (need IP:PORT, IPv6 in"
                        " brackets)\n", MW_PRODUCT_SLUG, argv[i]);
                return 2;
            }
            cfg.pin_count++;
        } else {
            usage();
            return 2;
        }
    }

    rc = mw_nft_ruleset(&cfg, rules, sizeof rules);
    if (rc != MW_OK) {
        fprintf(stderr, "%sctl: cannot render ruleset: %s\n", MW_PRODUCT_SLUG,
                mw_strerror(rc));
        return 2;
    }
    fputs(rules, stdout);
    return 0;
}

int main(int argc, char **argv)
{
    const char *sock_opt = NULL;
    const char *cmd = NULL;
    const char *path;
    const char *request = "{\"id\":1,\"cmd\":\"status\"}";
    char default_path[128];
    const void *body = NULL;
    size_t len = 0;
    mw_json_obj obj;
    mw_ipc_conn *conn = NULL;
    uint64_t id = 0;
    uint64_t ok = 0;
    uint64_t pid = 0;
    uint64_t tunnel = 0;
    uint64_t since = 0;
    const char *status;
    const char *version;
    const char *ip;
    const char *country;
    const char *region;
    const char *city;
    const char *timezone;
    const char *loc;
    const char *error;
    mw_err rc;
    int i;

    if (argc >= 2 && strcmp(argv[1], "fw") == 0)
        return fw_cmd(argc - 2, argv + 2);

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0) {
            if (i + 1 >= argc) {
                usage();
                return 2;
            }
            sock_opt = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 ||
                   strcmp(argv[i], "--help") == 0) {
            usage();
            return 0;
        } else if (!cmd) {
            cmd = argv[i];
        } else {
            usage();
            return 2;
        }
    }
    if (!cmd) {
        usage();
        return 2;
    }
    if (strcmp(cmd, "status") != 0) {
        fprintf(stderr, "%sctl: unknown command '%s'\n", MW_PRODUCT_SLUG, cmd);
        return 2;
    }

    if (sock_opt) {
        path = sock_opt;
    } else {
        if (mw_ipc_default_path(default_path, sizeof default_path) != MW_OK) {
            fprintf(stderr, "%sctl: socket path too long\n", MW_PRODUCT_SLUG);
            return 2;
        }
        path = default_path;
    }

    rc = mw_ipc_client_connect(path, &conn);
    if (rc == MW_ERR_NOTFOUND) {
        fprintf(stderr,
                "%sctl: daemon socket %s not found (is the daemon running?)\n",
                MW_PRODUCT_SLUG, path);
        return 1;
    }
    if (rc != MW_OK) {
        fprintf(stderr, "%sctl: cannot connect to %s: %s\n", MW_PRODUCT_SLUG,
                path, mw_strerror(rc));
        return 1;
    }
    rc = mw_ipc_conn_send(conn, request, strlen(request));
    if (rc == MW_OK)
        rc = mw_ipc_conn_recv(conn, &body, &len);
    if (rc != MW_OK) {
        fprintf(stderr, "%sctl: daemon request failed: %s\n", MW_PRODUCT_SLUG,
                mw_strerror(rc));
        mw_ipc_conn_close(conn);
        return 1;
    }

    rc = mw_json_parse(body, len, &obj);
    mw_ipc_conn_close(conn); /* parsed values now live in obj */
    if (rc != MW_OK || !mw_json_uint(&obj, "id", &id) || id != MW_CTL_ID) {
        fprintf(stderr, "%sctl: unexpected reply from daemon\n", MW_PRODUCT_SLUG);
        return 1;
    }

    if (!mw_json_uint(&obj, "ok", &ok) || ok != 1) {
        error = mw_json_str(&obj, "error");
        fprintf(stderr, "%sctl: %s\n", MW_PRODUCT_SLUG,
                error ? error : "request failed");
        return 1;
    }

    status = mw_json_str(&obj, "status");
    version = mw_json_str(&obj, "version");
    if (!status || !version || !mw_json_uint(&obj, "pid", &pid)) {
        fprintf(stderr, "%sctl: incomplete reply from daemon\n", MW_PRODUCT_SLUG);
        return 1;
    }

    printf("status: %s\npid: %llu\nversion: %s\n", status,
           (unsigned long long)pid, version);

    ip = mw_json_str(&obj, "ip");
    (void)mw_json_uint(&obj, "tunnel", &tunnel);
    (void)mw_json_uint(&obj, "since", &since);
    if (ip && ip[0] != '\0')
        printf("ip: %s\ntunnel: %s\nsince: %llu\n", ip,
               tunnel ? "yes" : "no", (unsigned long long)since);
    else
        printf("ip: unknown (no endpoints configured or no answer yet)\n");

    country = mw_json_str(&obj, "country");
    region = mw_json_str(&obj, "region");
    city = mw_json_str(&obj, "city");
    timezone = mw_json_str(&obj, "timezone");
    loc = mw_json_str(&obj, "loc");
    if ((country && country[0] != '\0') || (timezone && timezone[0] != '\0')) {
        if (country && country[0] != '\0')
            printf("country: %s\n", country);
        if (region && region[0] != '\0')
            printf("region: %s\n", region);
        if (city && city[0] != '\0')
            printf("city: %s\n", city);
        if (timezone && timezone[0] != '\0')
            printf("timezone: %s\n", timezone);
        if (loc && loc[0] != '\0')
            printf("location: %s\n", loc);
    }
    return 0;
}
