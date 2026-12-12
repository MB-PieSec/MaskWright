#ifndef MW_EVENTLOG_H
#define MW_EVENTLOG_H

#include <mw/err.h>
#include <mw/log.h>
#include <stddef.h>

/* Append-only local event log, one timestamped line per entry. The file is
 * created 0600 and appended to. Callers must not pass newlines in messages. */
typedef struct mw_eventlog mw_eventlog;

mw_err mw_eventlog_open(const char *path, mw_eventlog **out);
mw_err mw_eventlog_write(mw_eventlog *log, mw_log_level level,
                         const char *fmt, ...) MW_PRINTF(3, 4);
void mw_eventlog_close(mw_eventlog *log);

#endif /* MW_EVENTLOG_H */
