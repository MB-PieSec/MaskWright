#define _POSIX_C_SOURCE 200809L

#include "mw_test.h"
#include <mw/profile.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char test_file[512];
#define TEST_FILE test_file

static const char good_text[] =
    "# profiles\n"
    "\n"
    "home|203.0.113.7|DE|follow-ip||de_DE.UTF-8\n"
    "work||US|custom|America/New_York|en_US.UTF-8\r\n";

/* A rejected text must leave the set untouched, so the test keeps one
 * populated set around and checks that a bad line changes nothing. */
static int rejects(const char *text, mw_profile_set *set)
{
    char before[MW_PROFILE_TEXT_MAX];
    char after[MW_PROFILE_TEXT_MAX];
    size_t b = 0;
    size_t a = 0;

    if (mw_profiles_format(set, before, sizeof before, &b) != MW_OK)
        return 0;
    if (mw_profiles_parse(set, text, strlen(text)) == MW_OK)
        return 0;
    if (mw_profiles_format(set, after, sizeof after, &a) != MW_OK)
        return 0;
    return b == a && memcmp(before, after, b) == 0;
}

int main(void)
{
    mw_profile_set set;
    mw_profile_set guard;
    char text[MW_PROFILE_TEXT_MAX];
    char small[16];
    size_t used = 0;
    struct stat st;
    FILE *fp;
    int i;

    /* Good input, comments, blank line and a CRLF line. */
    MW_CHECK(mw_profiles_parse(&set, good_text, sizeof good_text - 1) ==
             MW_OK);
    MW_CHECK(mw_profiles_format(&set, text, sizeof text, &used) == MW_OK);
    MW_CHECK_STR(text,
                 "home|203.0.113.7|DE|follow-ip||de_DE.UTF-8\n"
                 "work||US|custom|America/New_York|en_US.UTF-8\n");
    MW_CHECK(used == strlen(text));

    /* Format -> parse round-trips. */
    MW_CHECK(mw_profiles_parse(&guard, text, used) == MW_OK);
    MW_CHECK(guard.count == set.count);
    MW_CHECK_STR(guard.items[1].name, "work");
    MW_CHECK(guard.items[1].tz_mode == MW_TZ_CUSTOM);
    MW_CHECK_STR(guard.items[1].tz, "America/New_York");

    /* Matching (M8.3): first profile whose expect_ip/country accept the
     * identity; unknown ip/country match only empty fields. */
    {
        const mw_profile *p;

        p = mw_profile_match(&set, "203.0.113.7", "DE");
        MW_CHECK(p && strcmp(p->name, "home") == 0);
        p = mw_profile_match(&set, "203.0.113.7", "US");
        MW_CHECK(p && strcmp(p->name, "work") == 0);
        p = mw_profile_match(&set, "198.51.100.9", "US");
        MW_CHECK(p && strcmp(p->name, "work") == 0);
        MW_CHECK(mw_profile_match(&set, "198.51.100.9", "FR") == NULL);
        MW_CHECK(mw_profile_match(&set, "", "") == NULL);
        MW_CHECK(mw_profile_match(&set, NULL, NULL) == NULL);
        MW_CHECK(mw_profile_match(NULL, "203.0.113.7", "DE") == NULL);
        {
            mw_profile_set any;

            MW_CHECK(mw_profiles_parse(&any,
                                       "a|||system||\n"
                                       "b|||custom|Europe/Berlin|\n",
                                       strlen("a|||system||\n"
                                              "b|||custom|Europe/Berlin|\n")) ==
                         MW_OK);
            p = mw_profile_match(&any, "", "");
            MW_CHECK(p && strcmp(p->name, "a") == 0); /* first match wins */
        }
    }

    /* Invalid text is refused and changes nothing. */
#define CHECK_BAD(t)                                                        \
    do {                                                                    \
        if (!rejects(t, &guard)) {                                          \
            fprintf(stderr, "%s:%d: accepted \"%s\"\n", __FILE__, __LINE__, \
                    t);                                                     \
            mw_test_failures++;                                             \
        }                                                                   \
    } while (0)

    CHECK_BAD("home|203.0.113.7|DE|follow-ip|Europe/Berlin|\n"); /* tz set */
    CHECK_BAD("home|203.0.113.7|DE|follow-ip\n");                /* 5 fields */
    CHECK_BAD("home|203.0.113.7|DE|follow-ip||x|y\n");           /* 7 fields */
    CHECK_BAD("home|203.0.113.7|DE|bogus||\n");
    CHECK_BAD("home|203.0.113.7|DE|custom||\n");                 /* no tz id */
    CHECK_BAD("home|203.0.113.7|DE|custom|Europe/Berlin;rm|\n");
    CHECK_BAD("home|999.0.113.7|DE|follow-ip||\n");
    CHECK_BAD("home|203.0.113.7|deu|follow-ip||\n");
    CHECK_BAD("home|203.0.113.7|de|follow-ip||\n");
    CHECK_BAD("|203.0.113.7|DE|follow-ip||\n");
    CHECK_BAD("ho\"me||DE|follow-ip||\n");
    CHECK_BAD("ho\\me||DE|follow-ip||\n");
    CHECK_BAD("home|203.0.113.7|DE|follow-ip||de_DE.UTF-8 extra\n");
    CHECK_BAD("home|203.0.113.7|DE|follow-ip||en_US;rm\n");
#undef CHECK_BAD

    /* A rejected line leaves the two stored profiles alone. */
    MW_CHECK(guard.count == 2);
    MW_CHECK_STR(guard.items[0].name, "home");

    /* Duplicate names are refused: rules refer to profiles by name. */
    MW_CHECK(mw_profiles_parse(&set, "a||DE|follow-ip||\na||DE|follow-ip||\n",
                               36) == MW_ERR_PARSE);

    /* Too many profiles. */
    {
        char many[MW_PROFILE_TEXT_MAX];
        size_t off = 0;

        for (i = 0; i <= MW_PROFILE_MAX; i++) {
            int n = snprintf(many + off, sizeof many - off,
                             "p%d||DE|follow-ip||\n", i);

            MW_CHECK(n > 0 && (size_t)n < sizeof many - off);
            off += (size_t)n;
        }
        MW_CHECK(mw_profiles_parse(&set, many, off) == MW_ERR_RANGE);
    }

    /* A buffer that cannot hold the formatted set is refused. */
    MW_CHECK(mw_profiles_parse(&set, good_text, sizeof good_text - 1) ==
             MW_OK);
    MW_CHECK(mw_profiles_format(&set, small, sizeof small, &used) ==
             MW_ERR_RANGE);

    /* An empty country and an empty list are both valid. */
    MW_CHECK(mw_profiles_parse(&set, "a|||follow-ip||\n", 16) == MW_OK);
    MW_CHECK(set.count == 1 && set.items[0].country[0] == '\0');
    MW_CHECK(mw_profiles_parse(&set, "", 0) == MW_OK);
    MW_CHECK(set.count == 0);
    MW_CHECK(mw_profiles_format(&set, text, sizeof text, &used) == MW_OK);
    MW_CHECK(used == 0 && text[0] == '\0');

    /* Missing file: an empty set, not an error. */
    if (snprintf(test_file, sizeof test_file, "%s/profile_test-%ld.conf",
                 MW_TEST_TMP_DIR, (long)getpid()) >= (int)sizeof test_file)
        return 1;
    unlink(TEST_FILE);
    MW_CHECK(mw_profiles_load(TEST_FILE, &set) == MW_OK);
    MW_CHECK(set.count == 0);

    /* Save, mode, and round-trip through the file. */
    MW_CHECK(mw_profiles_parse(&set, good_text, sizeof good_text - 1) ==
             MW_OK);
    MW_CHECK(mw_profiles_save(TEST_FILE, &set) == MW_OK);
    MW_CHECK(stat(TEST_FILE, &st) == 0);
    MW_CHECK((st.st_mode & 0777) == 0600);
    MW_CHECK(mw_profiles_load(TEST_FILE, &guard) == MW_OK);
    MW_CHECK(guard.count == 2);
    MW_CHECK_STR(guard.items[0].name, "home");
    MW_CHECK_STR(guard.items[0].expect_ip, "203.0.113.7");
    MW_CHECK_STR(guard.items[0].locale, "de_DE.UTF-8");

    /* Saving into a directory that does not exist fails cleanly. */
    MW_CHECK(mw_profiles_save(MW_TEST_TMP_DIR "/no-such-dir/p.conf", &set) ==
             MW_ERR_IO);

    /* A file larger than the supported size is refused. */
    fp = fopen(TEST_FILE, "w");
    MW_CHECK(fp != NULL);
    if (fp) {
        for (i = 0; i < MW_PROFILE_TEXT_MAX + 16; i++)
            fputc('#', fp);
        fclose(fp);
        MW_CHECK(mw_profiles_load(TEST_FILE, &guard) == MW_ERR_RANGE);
    }

    /* A bad line in an existing file is reported, not silently ignored. */
    fp = fopen(TEST_FILE, "w");
    MW_CHECK(fp != NULL);
    if (fp) {
        fputs("home||DE|follow-ip||\nbroken\n", fp);
        fclose(fp);
        MW_CHECK(mw_profiles_load(TEST_FILE, &guard) == MW_ERR_PARSE);
    }

    unlink(TEST_FILE);
    return mw_test_failures ? 1 : 0;
}
