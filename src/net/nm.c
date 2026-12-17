/* NetworkManager DNS suppression (M4.2c): one drop-in file plus a reload, the
 * same shape as the resolved takeover. Nothing is parsed out of nmcli output;
 * exit status is the whole interface. */

#define _GNU_SOURCE

#include <mw/nm.h>
#include <mw/branding.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MW_NMCLI     "nmcli"
#define MW_NM_TEXT   256

mw_err mw_nm_default_path(char *out, size_t cap)
{
    int n;

    if (!out || cap == 0)
        return MW_ERR_INVALID;
    n = snprintf(out, cap, MW_NM_DEFAULT_DIR "/90-%s-dns.conf",
                 MW_PRODUCT_SLUG);
    if (n < 0 || (size_t)n >= cap)
        return MW_ERR_RANGE;
    return MW_OK;
}

/* Runs "nmcli general reload" without a shell, like the nft and resolvectl
 * backends. A missing nmcli shows up as exit 127 from the child.
 * shortcut: no timeout — a wedged NetworkManager blocks the daemon until it
 * answers; add a reap timer if that is ever observed in the field. */
static mw_err run_nmcli(void)
{
    static const char *const argv[] = { MW_NMCLI, "general", "reload", NULL };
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

mw_err mw_nm_apply(mw_nm *nm)
{
    char text[MW_NM_TEXT];
    int n;
    mw_err err;

    if (!nm || nm->path[0] == '\0')
        return MW_ERR_INVALID;
    if (nm->active)
        return MW_OK;
    err = mw_rc_capture(&nm->conf, nm->path);
    if (err != MW_OK)
        return err;
    n = snprintf(text, sizeof text,
                 "# " MW_PRODUCT_SLUG ": DNS takeover active; removed when the"
                 " daemon stops\n[main]\ndns=none\n");
    if (n < 0 || (size_t)n >= sizeof text) {
        mw_rc_free(&nm->conf);
        return MW_ERR_RANGE;
    }
    err = mw_rc_write(&nm->conf, text);
    if (err == MW_OK && run_nmcli() == MW_OK) {
        nm->active = 1;
        return MW_OK;
    }
    /* The drop-in or its backup may still be in place: put the original back
     * before reporting. If even that fails, keep everything so a later
     * mw_nm_restore() can finish the job instead of losing the backup state. */
    if (mw_rc_restore(&nm->conf) == MW_OK) {
        mw_rc_free(&nm->conf);
        return err == MW_OK ? MW_ERR_NOTFOUND : err;
    }
    nm->active = 1;
    return MW_ERR_IO;
}

mw_err mw_nm_restore(mw_nm *nm)
{
    mw_err err;
    mw_err reload;

    if (!nm)
        return MW_ERR_INVALID;
    if (!nm->active)
        return MW_OK;
    err = mw_rc_restore(&nm->conf);
    /* Reload even when the restore failed: a half-restored file and a reload is
     * closer to the original than the drop-in staying live. */
    reload = run_nmcli();
    /* Keep the state unless both steps worked, so a retry can finish the job. */
    if (err != MW_OK || reload != MW_OK)
        return MW_ERR_IO;
    mw_rc_free(&nm->conf);
    nm->active = 0;
    return MW_OK;
}

void mw_nm_free(mw_nm *nm)
{
    if (!nm)
        return;
    mw_rc_free(&nm->conf);
    nm->path[0] = '\0';
    nm->active = 0;
}
