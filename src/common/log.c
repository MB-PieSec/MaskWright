#include <mw/log.h>
#include <stdarg.h>
#include <stdio.h>

/* singleton: process-wide log level */
static mw_log_level g_level = MW_LOG_INFO;

static const char *level_name(mw_log_level level)
{
    switch (level) {
    case MW_LOG_ERROR: return "ERROR";
    case MW_LOG_WARN:  return "WARN";
    case MW_LOG_INFO:  return "INFO";
    case MW_LOG_DEBUG: return "DEBUG";
    }
    return "?";
}

void mw_log_set_level(mw_log_level level)
{
    g_level = level;
}

mw_log_level mw_log_get_level(void)
{
    return g_level;
}

void mw_log(mw_log_level level, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    int n;

    if ((int)level > (int)g_level)
        return;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0)
        return;
    fprintf(stderr, "%s: %s\n", level_name(level), buf);
}
