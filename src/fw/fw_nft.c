/* Linux nftables backend. A ruleset is written to a private temp file and
 * handed to `nft -f` as one transaction, so nothing is ever half-applied.
 * We only ever touch our own table (MW_PRODUCT_SLUG). */
#define _POSIX_C_SOURCE 200809L

#include "fw_internal.h"
#include <mw/branding.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MW_NFT_TMP_PREFIX "/tmp/" MW_PRODUCT_SLUG "-fw-"

/* nft is found through PATH on purpose: the test harness substitutes a fake
 * script. The systemd unit (M3.5) must keep /usr/sbin in PATH. */
static mw_err run_nft(char *const argv[], int quiet)
{
    pid_t pid;
    int status;

    pid = fork();
    if (pid < 0)
        return MW_ERR_IO;
    if (pid == 0) {
        if (quiet) {
            int nul = open("/dev/null", O_WRONLY);

            if (nul < 0 || dup2(nul, STDOUT_FILENO) < 0 ||
                dup2(nul, STDERR_FILENO) < 0) {
                if (nul >= 0)
                    close(nul);
                _exit(126);
            }
            close(nul);
        }
        execvp("nft", argv);
        _exit(127);
    }
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR)
            return MW_ERR_IO;
    }
    if (!WIFEXITED(status))
        return MW_ERR_IO;
    if (WEXITSTATUS(status) == 127)
        return MW_ERR_NOTFOUND; /* execvp failed: nft not installed */
    return WEXITSTATUS(status) == 0 ? MW_OK : MW_ERR_IO;
}

static mw_err write_all(int fd, const char *text, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, text, len);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return MW_ERR_IO;
        }
        text += (size_t)n;
        len -= (size_t)n;
    }
    return MW_OK;
}

static mw_err nft_apply_text(const char *text)
{
    char path[] = MW_NFT_TMP_PREFIX "XXXXXX";
    char *argv[4];
    mw_err rc;
    int fd;

    fd = mkstemp(path);
    if (fd < 0)
        return MW_ERR_IO;
    rc = write_all(fd, text, strlen(text));
    if (close(fd) != 0 && rc == MW_OK)
        rc = MW_ERR_IO;
    if (rc == MW_OK) {
        argv[0] = "nft";
        argv[1] = "-f";
        argv[2] = path;
        argv[3] = NULL;
        rc = run_nft(argv, 0);
    }
    unlink(path);
    return rc;
}

static mw_err nft_apply(void *ctx, const char *ruleset)
{
    (void)ctx;
    return nft_apply_text(ruleset);
}

static mw_err nft_clear(void *ctx)
{
    static const char rules[] = "table inet " MW_PRODUCT_SLUG " { }\n"
                                "delete table inet " MW_PRODUCT_SLUG "\n";

    (void)ctx;
    return nft_apply_text(rules);
}

static mw_err nft_armed(const void *ctx, int *out)
{
    char *argv[] = {"nft", "list", "table", "inet", (char *)MW_PRODUCT_SLUG,
                    NULL};
    mw_err rc;

    (void)ctx;
    rc = run_nft(argv, 1);
    if (rc == MW_ERR_NOTFOUND)
        return rc;
    /* shortcut: nft cannot tell "table missing" from another failure here, so
     * any non-zero status reads as unarmed; revisit with M3.5 persistence. */
    *out = rc == MW_OK ? 1 : 0;
    return MW_OK;
}

static void nft_destroy(void *ctx)
{
    free(ctx);
}

static const mw_fw_ops nft_ops = {
    "nft",
    nft_apply,
    nft_clear,
    nft_armed,
    nft_destroy,
};

mw_err mw_fw_nft_create(mw_fw_backend **out)
{
    mw_fw_backend *fw;

    if (!out)
        return MW_ERR_INVALID;
    *out = NULL;
    fw = calloc(1, sizeof *fw);
    if (!fw)
        return MW_ERR_NOMEM;
    fw->ops = &nft_ops;
    fw->ctx = NULL;
    *out = fw;
    return MW_OK;
}
