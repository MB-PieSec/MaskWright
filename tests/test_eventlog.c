#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/eventlog.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define TEST_LOG MW_TEST_TMP_DIR "/eventlog_test.log"

int main(void)
{
    mw_eventlog *log = NULL;
    struct stat st;
    char line[1024];
    char big[600];
    int lines = 0;
    int found_info = 0;
    int found_error = 0;
    int found_third = 0;
    FILE *fp;

    unlink(TEST_LOG);

    /* Argument checks and a missing directory. */
    MW_CHECK(mw_eventlog_open(NULL, &log) == MW_ERR_INVALID);
    MW_CHECK(mw_eventlog_open(TEST_LOG, NULL) == MW_ERR_INVALID);
    MW_CHECK(mw_eventlog_open(MW_TEST_TMP_DIR "/no-such-dir/x.log", &log) ==
             MW_ERR_IO);
    MW_CHECK(mw_eventlog_write(NULL, MW_LOG_INFO, "x") == MW_ERR_INVALID);

    MW_CHECK(mw_eventlog_open(TEST_LOG, &log) == MW_OK);
    MW_CHECK(mw_eventlog_write(log, MW_LOG_INFO, "hello %s", "world") == MW_OK);
    MW_CHECK(mw_eventlog_write(log, MW_LOG_ERROR, "bad %d", 7) == MW_OK);

    /* Overlong entries are refused instead of silently truncated. */
    memset(big, 'x', sizeof big - 1);
    big[sizeof big - 1] = '\0';
    MW_CHECK(mw_eventlog_write(log, MW_LOG_INFO, "%s", big) == MW_ERR_RANGE);
    mw_eventlog_close(log);
    mw_eventlog_close(NULL);

    MW_CHECK(stat(TEST_LOG, &st) == 0);
    MW_CHECK((st.st_mode & 0777) == 0600);

    fp = fopen(TEST_LOG, "r");
    MW_CHECK(fp != NULL);
    if (fp) {
        while (fgets(line, sizeof line, fp)) {
            lines++;
            /* YYYY-MM-DDTHH:MM:SSZ LEVEL message */
            MW_CHECK(strlen(line) > 21 && line[10] == 'T' && line[19] == 'Z' &&
                     line[20] == ' ');
            if (strstr(line, " INFO  hello world\n"))
                found_info = 1;
            if (strstr(line, " ERROR bad 7\n"))
                found_error = 1;
        }
        fclose(fp);
    }
    MW_CHECK(lines == 2);
    MW_CHECK(found_info);
    MW_CHECK(found_error);

    /* Reopening appends rather than truncates. */
    MW_CHECK(mw_eventlog_open(TEST_LOG, &log) == MW_OK);
    MW_CHECK(mw_eventlog_write(log, MW_LOG_WARN, "third") == MW_OK);
    mw_eventlog_close(log);

    fp = fopen(TEST_LOG, "r");
    MW_CHECK(fp != NULL);
    lines = 0;
    if (fp) {
        while (fgets(line, sizeof line, fp)) {
            lines++;
            if (strstr(line, " WARN  third\n"))
                found_third = 1;
        }
        fclose(fp);
    }
    MW_CHECK(lines == 3);
    MW_CHECK(found_third);

    /* Tail returns complete newest lines only. */
    MW_CHECK(mw_eventlog_open(TEST_LOG, &log) == MW_OK);
    {
        static char tail[256];
        static char full[256];
        size_t used = 0;
        size_t full_len;

        MW_CHECK(mw_eventlog_tail(NULL, tail, sizeof tail, &used) ==
                 MW_ERR_INVALID);
        MW_CHECK(mw_eventlog_tail(log, NULL, sizeof tail, &used) ==
                 MW_ERR_INVALID);
        MW_CHECK(mw_eventlog_tail(log, tail, 0, &used) == MW_ERR_RANGE);

        MW_CHECK(mw_eventlog_tail(log, full, sizeof full, &full_len) == MW_OK);
        MW_CHECK(full_len > 0 && full_len == strlen(full));
        MW_CHECK(strstr(full, "hello world") != NULL);
        MW_CHECK(strstr(full, "bad 7") != NULL);
        MW_CHECK(strstr(full, "third") != NULL);

        /* Start inside the oldest line: that partial line is dropped. */
        MW_CHECK(mw_eventlog_tail(log, tail, full_len - 20, &used) == MW_OK);
        MW_CHECK(used > 0 && tail[used - 1] == '\n');
        MW_CHECK(strstr(tail, "hello world") == NULL);
        MW_CHECK(strstr(tail, "bad 7") != NULL);
        MW_CHECK(strstr(tail, "third") != NULL);
    }
    mw_eventlog_close(log);

    unlink(TEST_LOG);
    return mw_test_failures ? 1 : 0;
}
