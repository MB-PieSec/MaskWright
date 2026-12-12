#ifndef MW_LOG_H
#define MW_LOG_H

/* printf-style format checking where the compiler supports it. */
#if defined(__GNUC__)
#define MW_PRINTF(fmt_idx, arg_idx) __attribute__((format(printf, fmt_idx, arg_idx)))
#else
#define MW_PRINTF(fmt_idx, arg_idx)
#endif

typedef enum mw_log_level {
    MW_LOG_ERROR = 0,
    MW_LOG_WARN,
    MW_LOG_INFO,
    MW_LOG_DEBUG
} mw_log_level;

/* Process-wide level; messages above it are dropped. Default: MW_LOG_INFO. */
void mw_log_set_level(mw_log_level level);
mw_log_level mw_log_get_level(void);

/* Writes one line to stderr. Never log secrets. */
void mw_log(mw_log_level level, const char *fmt, ...) MW_PRINTF(2, 3);

#endif /* MW_LOG_H */
