#ifndef MW_NM_H
#define MW_NM_H

#include <mw/err.h>
#include <mw/resolvconf.h>
#include <stddef.h>

/* NetworkManager DNS suppression (M4.2c), through the nmcli CLI: the same
 * exec-with-argv rule as the nft and resolved backends, no libnm dependency.
 *
 * NetworkManager owns DNS for its connections and overwrites both resolv.conf
 * and resolved's per-link servers whenever a link changes. A drop-in with
 * "[main] dns=none" makes it leave DNS alone; "nmcli general reload" makes the
 * change live, and the reverse reload on stop returns DNS management to it.
 * The drop-in is saved and restored like resolv.conf, so a crash is recoverable
 * on the next start. Nothing else under /etc/NetworkManager is edited.
 *
 * Missing NetworkManager or a refusing nmcli is handled by the caller (the
 * daemon logs a warning and keeps protecting); failures are returned, never
 * silently ignored. A rollback or reload that cannot finish keeps the captured
 * state so a later mw_nm_restore() can retry it. */

#define MW_NM_DEFAULT_DIR "/etc/NetworkManager/conf.d"

typedef struct mw_nm {
    mw_resolvconf conf; /* the drop-in: backup, marker, crash recovery */
    char path[MW_RC_PATH_MAX];
    int active; /* the drop-in is in place and nmcli accepted it */
} mw_nm;

/* Builds the product's default drop-in path into out. */
mw_err mw_nm_default_path(char *out, size_t cap);

/* Writes the drop-in and reloads NetworkManager. MW_ERR_NOTFOUND means NM is
 * absent or refused, and the drop-in was put back before returning. When the
 * drop-in or backup could not be rolled back, MW_ERR_IO is returned with
 * active/conf retained so a later mw_nm_restore() can retry. */
mw_err mw_nm_apply(mw_nm *nm);

/* Puts the drop-in back and reloads NetworkManager. Safe to repeat; active and
 * the captured state are kept unless both restore and reload succeed. */
mw_err mw_nm_restore(mw_nm *nm);

void mw_nm_free(mw_nm *nm);

#endif /* MW_NM_H */
