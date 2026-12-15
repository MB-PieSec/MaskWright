#ifndef MW_FW_INTERNAL_H
#define MW_FW_INTERNAL_H

#include <mw/fw.h>

/* Backend interface. Each backend owns ctx and is single-threaded, like the
 * daemon that drives it. destroy() releases ctx; mw_fw_close frees the
 * backend struct itself. */
typedef struct mw_fw_ops {
    const char *name;
    mw_err (*apply)(void *ctx, const char *ruleset);
    mw_err (*clear)(void *ctx);
    mw_err (*armed)(const void *ctx, int *out);
    void (*destroy)(void *ctx);
} mw_fw_ops;

struct mw_fw_backend {
    const mw_fw_ops *ops;
    void *ctx;
};

/* Backends are created by the factory in fw.c. */
mw_err mw_fw_mock_create(mw_fw_backend **out);
#ifdef _WIN32
mw_err mw_fw_wfp_create(mw_fw_backend **out);
#else
mw_err mw_fw_nft_create(mw_fw_backend **out);
#endif

#endif /* MW_FW_INTERNAL_H */
