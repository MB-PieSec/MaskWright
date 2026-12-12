#include "fw_internal.h"
#include <stdlib.h>

/* Records what was asked of it and enforces the same contract a real backend
 * must honour. It never touches the host network. */
struct mock_ctx {
    int armed;
    unsigned applies;
    unsigned clears;
};

static mw_err mock_apply(void *ctx, const char *ruleset)
{
    struct mock_ctx *m = ctx;

    (void)ruleset;
    m->applies++;
    m->armed = 1;
    return MW_OK;
}

static mw_err mock_clear(void *ctx)
{
    struct mock_ctx *m = ctx;

    m->clears++;
    m->armed = 0;
    return MW_OK;
}

static mw_err mock_armed(const void *ctx, int *out)
{
    const struct mock_ctx *m = ctx;

    *out = m->armed;
    return MW_OK;
}

static void mock_destroy(void *ctx)
{
    free(ctx);
}

static const mw_fw_ops mock_ops = {
    "mock",
    mock_apply,
    mock_clear,
    mock_armed,
    mock_destroy,
};

mw_err mw_fw_mock_create(mw_fw_backend **out)
{
    mw_fw_backend *fw;
    struct mock_ctx *ctx;

    if (!out)
        return MW_ERR_INVALID;
    *out = NULL;
    fw = calloc(1, sizeof *fw);
    ctx = calloc(1, sizeof *ctx);
    if (!fw || !ctx) {
        free(fw);
        free(ctx);
        return MW_ERR_NOMEM;
    }
    fw->ops = &mock_ops;
    fw->ctx = ctx;
    *out = fw;
    return MW_OK;
}
