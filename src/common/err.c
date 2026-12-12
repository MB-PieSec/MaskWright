#include <mw/err.h>

const char *mw_strerror(mw_err err)
{
    switch (err) {
    case MW_OK:          return "ok";
    case MW_ERR_INVALID: return "invalid argument";
    case MW_ERR_NOMEM:   return "out of memory";
    case MW_ERR_IO:      return "i/o error";
    case MW_ERR_PARSE:   return "parse error";
    case MW_ERR_RANGE:   return "value out of range";
    case MW_ERR_NOTFOUND: return "not found";
    case MW_ERR_TIMEOUT: return "timed out";
    }
    return "unknown error";
}
