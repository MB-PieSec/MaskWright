#ifndef MW_RESOLVCONF_H
#define MW_RESOLVCONF_H

#include <mw/err.h>
#include <stddef.h>

/* /etc/resolv.conf takeover (M4.2a). The daemon points the system resolver at
 * its own forwarder and puts back exactly what was there when it stops: a
 * regular file's bytes and mode, a symlink's target (systemd-resolved's stub
 * symlink is the usual case), or the absence of the file.
 *
 * The original is written to "<path>.<slug>-backup" before the change, so a
 * crash is recoverable: the next start (or "ctl dns-restore") puts it back.
 * Only this one file is touched; systemd-resolved's per-link settings are
 * handled by mw_resolved (M4.2b), NetworkManager's config by mw_nm (M4.2c). */

#define MW_RC_DEFAULT_PATH "/etc/resolv.conf"
/* shortcut: resolv.conf paths are capped at 512 bytes (PATH_MAX is 4096), which
 * every real /etc/resolv.conf fits; raise it if that ever stops being true. */
#define MW_RC_PATH_MAX     512
#define MW_RC_PAYLOAD_MAX  65535

#define MW_RC_MISSING 0
#define MW_RC_FILE    1
#define MW_RC_SYMLINK 2

typedef struct mw_resolvconf {
    char path[MW_RC_PATH_MAX];
    char backup[MW_RC_PATH_MAX];
    int kind;
    unsigned mode;
    unsigned uid;
    unsigned gid;
    char *payload; /* file bytes or symlink target */
    size_t len;
    int recovered; /* a leftover backup was restored during capture */
} mw_resolvconf;

/* Finishes any takeover left behind by a crash (restores its backup), then
 * remembers the current state of path. MW_ERR_PARSE when a backup exists but
 * is not ours or is corrupt: refusing is safer than capturing our own file as
 * the original. */
mw_err mw_rc_capture(mw_resolvconf *rc, const char *path);

/* Writes the backup, then replaces path with a marked nameserver file. The
 * nameserver must be a literal address. Fails when a previous takeover is
 * active with no backup to restore. A failed write puts the captured original
 * back; if that rollback itself fails the backup is kept for recovery. */
mw_err mw_rc_point(mw_resolvconf *rc, const char *nameserver);

/* Same backup, marker and crash-recovery rules as mw_rc_point, but with caller
 * supplied content. Used for the NetworkManager drop-in (M4.2c), which is dead
 * simple to recreate and needs exactly the same restore guarantees. */
mw_err mw_rc_write(mw_resolvconf *rc, const char *content);

/* Puts back the captured state and removes the backup only on success. Safe
 * to repeat: a failed restore keeps the backup and captured state for a retry
 * or the next start's crash recovery. */
mw_err mw_rc_restore(mw_resolvconf *rc);

void mw_rc_free(mw_resolvconf *rc);

#endif /* MW_RESOLVCONF_H */
