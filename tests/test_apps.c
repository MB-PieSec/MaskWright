#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/apps.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char test_file[512];
#define TEST_FILE test_file

static const char good_text[] =
    "# apps\n"
    "\n"
    "browser|/usr/bin/firefox|--new-instance --profile work|home|0\n"
    "terminal|/usr/bin/kitty||work|1\r\n";

/* A rejected text must leave the set untouched. */
static int rejects(const char *text, mw_app_set *set)
{
    char before[MW_APP_TEXT_MAX];
    char after[MW_APP_TEXT_MAX];
    size_t b = 0;
    size_t a = 0;

    if (mw_apps_format(set, before, sizeof before, &b) != MW_OK)
        return 0;
    if (mw_apps_parse(set, text, strlen(text)) == MW_OK)
        return 0;
    if (mw_apps_format(set, after, sizeof after, &a) != MW_OK)
        return 0;
    return b == a && memcmp(before, after, b) == 0;
}

int main(void)
{
    mw_app_set set;
    mw_app_set guard;
    char text[MW_APP_TEXT_MAX];
    char small[16];
    char args[MW_APP_ARGS_MAX];
    char *argv[MW_APP_MAX_ARGS];
    size_t used = 0;
    struct stat st;
    FILE *fp;
    int i;

    MW_CHECK(mw_apps_parse(&set, good_text, sizeof good_text - 1) == MW_OK);
    MW_CHECK(set.count == 2);
    MW_CHECK_STR(set.items[0].name, "browser");
    MW_CHECK_STR(set.items[0].command, "/usr/bin/firefox");
    MW_CHECK_STR(set.items[0].args, "--new-instance --profile work");
    MW_CHECK_STR(set.items[0].profile, "home");
    MW_CHECK(set.items[0].netns == 0);
    MW_CHECK(set.items[1].netns == 1);

    MW_CHECK(mw_apps_format(&set, text, sizeof text, &used) == MW_OK);
    MW_CHECK_STR(text,
                 "browser|/usr/bin/firefox|--new-instance --profile work|home|0\n"
                 "terminal|/usr/bin/kitty||work|1\n");
    MW_CHECK(used == strlen(text));

    MW_CHECK(mw_apps_parse(&guard, text, used) == MW_OK);
    MW_CHECK(guard.count == set.count);
    MW_CHECK_STR(guard.items[1].name, "terminal");

    /* Args split in place on runs of spaces. */
    (void)snprintf(args, sizeof args, "%s", "  --new-instance   --profile=x  ");
    MW_CHECK(mw_app_split_args(args, argv, MW_APP_MAX_ARGS) == 2);
    MW_CHECK_STR(argv[0], "--new-instance");
    MW_CHECK_STR(argv[1], "--profile=x");
    (void)snprintf(args, sizeof args, "%s", "--one --two");
    MW_CHECK(mw_app_split_args(args, argv, 1) == (size_t)-1);
    (void)snprintf(args, sizeof args, "%s", "a\tb c");
    MW_CHECK(mw_app_split_args(args, argv, MW_APP_MAX_ARGS) == 2);
    MW_CHECK_STR(argv[0], "a\tb");
    MW_CHECK_STR(argv[1], "c");
    MW_CHECK(mw_app_split_args(NULL, argv, MW_APP_MAX_ARGS) == (size_t)-1);
    MW_CHECK(mw_app_split_args(args, NULL, MW_APP_MAX_ARGS) == (size_t)-1);
    args[0] = '\0';
    MW_CHECK(mw_app_split_args(args, argv, MW_APP_MAX_ARGS) == 0);

    /* Invalid text is refused and changes nothing. */
#define CHECK_BAD(t)                                                        \
    do {                                                                    \
        if (!rejects(t, &guard)) {                                          \
            fprintf(stderr, "%s:%d: accepted \"%s\"\n", __FILE__, __LINE__, \
                    t);                                                     \
            mw_test_failures++;                                             \
        }                                                                   \
    } while (0)

    CHECK_BAD("browser|/usr/bin/firefox|arg|home\n");       /* 4 fields */
    CHECK_BAD("browser|/usr/bin/firefox|arg|home|0|x\n");   /* 6 fields */
    CHECK_BAD("|/usr/bin/firefox||home|0\n");               /* no name */
    CHECK_BAD("browser|||home|0\n");                        /* no command */
    CHECK_BAD("browser|/usr/bin/firefox|||0\n");            /* no profile */
    CHECK_BAD("browser|/usr/bin/firefox||home|2\n");        /* bad netns */
    CHECK_BAD("browser|/usr/bin/firefox||home|yes\n");
    CHECK_BAD("bro\"wser|/usr/bin/firefox||home|0\n");
    CHECK_BAD("browser|/usr/bin/fire\\fox||home|0\n");
    CHECK_BAD("a\tname|cmd||home|0\n");            /* control char */
    CHECK_BAD("a|cmd||home|0\na|cmd||work|0\n");  /* duplicate name */
#undef CHECK_BAD
    MW_CHECK(guard.count == 2);

    /* Too many apps. */
    {
        char many[MW_APP_TEXT_MAX];
        size_t off = 0;

        for (i = 0; i <= MW_APP_MAX; i++) {
            int n = snprintf(many + off, sizeof many - off,
                             "app%d|/bin/true||home|0\n", i);

            MW_CHECK(n > 0 && (size_t)n < sizeof many - off);
            off += (size_t)n;
        }
        MW_CHECK(mw_apps_parse(&set, many, off) == MW_ERR_RANGE);
    }

    /* Buffer too small. */
    MW_CHECK(mw_apps_parse(&set, good_text, sizeof good_text - 1) == MW_OK);
    MW_CHECK(mw_apps_format(&set, small, sizeof small, &used) == MW_ERR_RANGE);

    /* Empty list and empty args field are valid. */
    MW_CHECK(mw_apps_parse(&set, "a|/bin/true||home|0\n", 20) == MW_OK);
    MW_CHECK(set.items[0].args[0] == '\0');
    MW_CHECK(mw_apps_parse(&set, "", 0) == MW_OK);
    MW_CHECK(set.count == 0);
    MW_CHECK(mw_apps_format(&set, text, sizeof text, &used) == MW_OK);
    MW_CHECK(used == 0 && text[0] == '\0');

    /* Missing file is an empty set. */
    if (snprintf(test_file, sizeof test_file, "%s/apps_test-%ld.conf",
                 MW_TEST_TMP_DIR, (long)getpid()) >= (int)sizeof test_file)
        return 1;
    unlink(TEST_FILE);
    MW_CHECK(mw_apps_load(TEST_FILE, &set) == MW_OK);
    MW_CHECK(set.count == 0);

    /* Save, mode, load round-trip. */
    MW_CHECK(mw_apps_parse(&set, good_text, sizeof good_text - 1) == MW_OK);
    MW_CHECK(mw_apps_save(TEST_FILE, &set) == MW_OK);
    MW_CHECK(stat(TEST_FILE, &st) == 0 && (st.st_mode & 0777) == 0600);
    MW_CHECK(mw_apps_load(TEST_FILE, &guard) == MW_OK);
    MW_CHECK(guard.count == 2);
    MW_CHECK_STR(guard.items[0].name, "browser");
    MW_CHECK_STR(guard.items[0].profile, "home");
    MW_CHECK(guard.items[1].netns == 1);

    MW_CHECK(mw_apps_save(MW_TEST_TMP_DIR "/no-such-dir/a.conf", &set) ==
             MW_ERR_IO);

    fp = fopen(TEST_FILE, "w");
    MW_CHECK(fp != NULL);
    if (fp) {
        for (i = 0; i < MW_APP_TEXT_MAX + 16; i++)
            fputc('#', fp);
        fclose(fp);
        MW_CHECK(mw_apps_load(TEST_FILE, &guard) == MW_ERR_RANGE);
    }

    fp = fopen(TEST_FILE, "w");
    MW_CHECK(fp != NULL);
    if (fp) {
        fputs("a|/bin/true||home|0\nbroken\n", fp);
        fclose(fp);
        MW_CHECK(mw_apps_load(TEST_FILE, &guard) == MW_ERR_PARSE);
    }

    unlink(TEST_FILE);
    return mw_test_failures ? 1 : 0;
}
