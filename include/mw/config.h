#ifndef MW_CONFIG_H
#define MW_CONFIG_H

#include <mw/err.h>

/* A loaded "key = value" text file. Lines starting with '#' are comments.
 * Values are strings; callers parse typed values themselves. */
typedef struct mw_config mw_config;

/* Loads path into a new config. A missing file returns MW_ERR_NOTFOUND.
 * The file is untrusted input: every line and value is length-checked. */
mw_err mw_config_load(const char *path, mw_config **out);

void mw_config_free(mw_config *config);

/* Returns the value for key, or NULL. Later duplicates win. */
const char *mw_config_get(const mw_config *config, const char *key);

#endif /* MW_CONFIG_H */
