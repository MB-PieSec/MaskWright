#ifndef MW_ERR_H
#define MW_ERR_H

/* Explicit result codes. Functions return these, never fail silently. */
typedef enum mw_err {
    MW_OK = 0,
    MW_ERR_INVALID,
    MW_ERR_NOMEM,
    MW_ERR_IO,
    MW_ERR_PARSE,
    MW_ERR_RANGE,
    MW_ERR_NOTFOUND,
    MW_ERR_TIMEOUT,
    MW_ERR_HTTP,
    MW_ERR_BUSY
} mw_err;

/* Human-readable text for a code. Never NULL. */
const char *mw_strerror(mw_err err);

#endif /* MW_ERR_H */
