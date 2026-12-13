#define _GNU_SOURCE /* O_CLOEXEC, PATH_MAX */

#include <mw/config.h>
#include <mw/mem.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MW_CONFIG_MAX_ENTRIES 256
#define MW_CONFIG_MAX_LINE    1024
#define MW_CONFIG_MAX_KEY     128
#define MW_CONFIG_MAX_VALUE   1024

struct mw_config_entry {
    char *key;
    char *value;
};

struct mw_config {
    struct mw_config_entry *entries;
    size_t count;
};

/* Trims ASCII whitespace in place and returns the new start. */
static char *trim(char *s)
{
    char *end;

    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n')
        s++;
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' ||
                       end[-1] == '\r' || end[-1] == '\n'))
        *--end = '\0';
    return s;
}

static mw_err set_entry(mw_config *config, const char *key, const char *value)
{
    size_t i;
    char *k;
    char *v;
    struct mw_config_entry *grown;

    for (i = 0; i < config->count; i++) {
        if (strcmp(config->entries[i].key, key) == 0) {
            v = mw_strdup(value);
            if (!v)
                return MW_ERR_NOMEM;
            free(config->entries[i].value);
            config->entries[i].value = v;
            return MW_OK;
        }
    }

    if (config->count >= MW_CONFIG_MAX_ENTRIES)
        return MW_ERR_RANGE;

    k = mw_strdup(key);
    v = mw_strdup(value);
    if (!k || !v) {
        free(k);
        free(v);
        return MW_ERR_NOMEM;
    }
    grown = mw_realloc_array(config->entries, config->count + 1, sizeof *grown);
    if (!grown) {
        free(k);
        free(v);
        return MW_ERR_NOMEM;
    }
    config->entries = grown;
    config->entries[config->count].key = k;
    config->entries[config->count].value = v;
    config->count++;
    return MW_OK;
}

mw_err mw_config_load(const char *path, mw_config **out)
{
    FILE *f;
    mw_config *config;
    mw_err rc = MW_OK;
    char line[MW_CONFIG_MAX_LINE];

    if (!path || !out)
        return MW_ERR_INVALID;
    *out = NULL;

    f = fopen(path, "r");
    if (!f)
        return errno == ENOENT ? MW_ERR_NOTFOUND : MW_ERR_IO;

    config = mw_calloc(1, sizeof *config);
    if (!config) {
        fclose(f);
        return MW_ERR_NOMEM;
    }

    while (fgets(line, sizeof line, f)) {
        size_t len = strlen(line);
        char *text;
        char *eq;
        char *key;
        char *value;

        /* A full buffer without a newline means the line is too long. */
        if (len == sizeof line - 1 && line[len - 1] != '\n') {
            rc = MW_ERR_RANGE;
            break;
        }

        text = trim(line);
        if (*text == '\0' || *text == '#')
            continue;

        eq = strchr(text, '=');
        if (!eq) {
            rc = MW_ERR_PARSE;
            break;
        }
        *eq = '\0';
        key = trim(text);
        value = trim(eq + 1);
        if (*key == '\0' ||
            strlen(key) > MW_CONFIG_MAX_KEY ||
            strlen(value) > MW_CONFIG_MAX_VALUE) {
            rc = *key == '\0' ? MW_ERR_PARSE : MW_ERR_RANGE;
            break;
        }

        rc = set_entry(config, key, value);
        if (rc != MW_OK)
            break;
    }

    if (rc == MW_OK && ferror(f))
        rc = MW_ERR_IO;
    fclose(f);

    if (rc != MW_OK) {
        mw_config_free(config);
        return rc;
    }
    *out = config;
    return MW_OK;
}

mw_err mw_config_new(mw_config **out)
{
    mw_config *config;

    if (!out)
        return MW_ERR_INVALID;
    *out = NULL;
    config = mw_calloc(1, sizeof *config);
    if (!config)
        return MW_ERR_NOMEM;
    *out = config;
    return MW_OK;
}

mw_err mw_config_set(mw_config *config, const char *key, const char *value)
{
    if (!config || !key || !value || *key == '\0' ||
        strlen(key) > MW_CONFIG_MAX_KEY ||
        strlen(value) > MW_CONFIG_MAX_VALUE)
        return MW_ERR_INVALID;
    return set_entry(config, key, value);
}

void mw_config_free(mw_config *config)
{
    size_t i;

    if (!config)
        return;
    for (i = 0; i < config->count; i++) {
        free(config->entries[i].key);
        free(config->entries[i].value);
    }
    free(config->entries);
    mw_memzero(config, sizeof *config);
    free(config);
}

const char *mw_config_get(const mw_config *config, const char *key)
{
    size_t i;

    if (!config || !key)
        return NULL;
    for (i = 0; i < config->count; i++) {
        if (strcmp(config->entries[i].key, key) == 0)
            return config->entries[i].value;
    }
    return NULL;
}

/* Writes the entries as "key = value" lines, atomically: temp file + fsync +
 * rename, mode 0600. An existing file at path is replaced. */
mw_err mw_config_save(const char *path, const mw_config *config)
{
    char tmp[PATH_MAX];
    int fd = -1;
    size_t i;
    int n;

    if (!path || !config)
        return MW_ERR_INVALID;

    n = snprintf(tmp, sizeof tmp, "%s.tmp.%ld", path, (long)getpid());
    if (n < 0 || (size_t)n >= sizeof tmp)
        return MW_ERR_RANGE;
    (void)unlink(tmp);

    fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (fd < 0)
        return MW_ERR_IO;

    for (i = 0; i < config->count; i++) {
        size_t len = strlen(config->entries[i].key);
        const char *val = config->entries[i].value ? config->entries[i].value : "";
        size_t vlen = strlen(val);

        if (write(fd, config->entries[i].key, len) != (ssize_t)len ||
            write(fd, " = ", 3) != 3 ||
            write(fd, val, vlen) != (ssize_t)vlen ||
            write(fd, "\n", 1) != 1) {
            (void)unlink(tmp);
            (void)close(fd);
            return MW_ERR_IO;
        }
    }
    if (fsync(fd) != 0 || close(fd) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    if (rename(tmp, path) != 0) {
        (void)unlink(tmp);
        return MW_ERR_IO;
    }
    return MW_OK;
}
