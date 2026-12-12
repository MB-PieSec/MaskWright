#include <mw/json.h>
#include <string.h>

typedef struct cursor {
    const char *p;
    const char *end;
} cursor;

static void skip_ws(cursor *c)
{
    while (c->p < c->end) {
        char ch = *c->p;

        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r')
            break;
        c->p++;
    }
}

static mw_err parse_str(cursor *c, char *out, size_t cap)
{
    size_t n = 0;

    if (c->p >= c->end || *c->p != '"')
        return MW_ERR_PARSE;
    c->p++;
    while (c->p < c->end) {
        unsigned char ch = (unsigned char)*c->p++;

        if (ch == '"') {
            if (n >= cap)
                return MW_ERR_RANGE;
            out[n] = '\0';
            return MW_OK;
        }
        if (ch < 0x20)
            return MW_ERR_PARSE;
        if (ch == '\\') {
            if (c->p >= c->end)
                return MW_ERR_PARSE;
            ch = (unsigned char)*c->p++;
            switch (ch) {
            case '"':
            case '\\':
            case '/':
                break;
            case 'b': ch = '\b'; break;
            case 'f': ch = '\f'; break;
            case 'n': ch = '\n'; break;
            case 'r': ch = '\r'; break;
            case 't': ch = '\t'; break;
            default:
                return MW_ERR_PARSE; /* \u and unknown escapes unsupported */
            }
        }
        if (n + 1 >= cap)
            return MW_ERR_RANGE;
        out[n++] = (char)ch;
    }
    return MW_ERR_PARSE; /* unterminated */
}

static mw_err parse_num(cursor *c, uint64_t *out)
{
    uint64_t v = 0;

    if (c->p >= c->end || *c->p < '0' || *c->p > '9')
        return MW_ERR_PARSE;
    if (*c->p == '0' && c->p + 1 < c->end &&
        c->p[1] >= '0' && c->p[1] <= '9')
        return MW_ERR_PARSE; /* JSON forbids leading zeros */
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        unsigned digit = (unsigned)(*c->p - '0');

        if (v > (UINT64_MAX - digit) / 10)
            return MW_ERR_RANGE;
        v = v * 10 + digit;
        c->p++;
    }
    if (c->p < c->end && (*c->p == '.' || *c->p == 'e' || *c->p == 'E'))
        return MW_ERR_PARSE; /* floats unsupported */
    *out = v;
    return MW_OK;
}

static int has_key(const mw_json_obj *obj, const char *key)
{
    size_t i;

    for (i = 0; i < obj->count; i++) {
        if (strcmp(obj->items[i].key, key) == 0)
            return 1;
    }
    return 0;
}

mw_err mw_json_parse(const char *buf, size_t len, mw_json_obj *out)
{
    cursor c;
    mw_err rc;

    if (!buf || !out)
        return MW_ERR_INVALID;
    out->count = 0;
    c.p = buf;
    c.end = buf + len;

    skip_ws(&c);
    if (c.p >= c.end || *c.p != '{')
        return MW_ERR_PARSE;
    c.p++;
    skip_ws(&c);
    if (c.p < c.end && *c.p == '}') {
        c.p++;
    } else {
        for (;;) {
            mw_json_member *m;

            if (out->count >= MW_JSON_MAX_MEMBERS)
                return MW_ERR_RANGE;
            m = &out->items[out->count];
            rc = parse_str(&c, m->key, sizeof m->key);
            if (rc != MW_OK)
                return rc;
            if (has_key(out, m->key))
                return MW_ERR_PARSE;
            skip_ws(&c);
            if (c.p >= c.end || *c.p != ':')
                return MW_ERR_PARSE;
            c.p++;
            skip_ws(&c);
            if (c.p < c.end && *c.p == '"') {
                m->type = MW_JSON_STR;
                rc = parse_str(&c, m->str, sizeof m->str);
            } else {
                m->type = MW_JSON_NUM;
                rc = parse_num(&c, &m->num);
            }
            if (rc != MW_OK)
                return rc;
            out->count++;
            skip_ws(&c);
            if (c.p >= c.end)
                return MW_ERR_PARSE;
            if (*c.p == ',') {
                c.p++;
                skip_ws(&c);
                continue;
            }
            if (*c.p == '}')
                break;
            return MW_ERR_PARSE;
        }
        c.p++;
    }

    skip_ws(&c);
    if (c.p != c.end)
        return MW_ERR_PARSE; /* trailing data */
    return MW_OK;
}

const char *mw_json_str(const mw_json_obj *obj, const char *key)
{
    size_t i;

    if (!obj || !key)
        return NULL;
    for (i = 0; i < obj->count; i++) {
        if (obj->items[i].type == MW_JSON_STR &&
            strcmp(obj->items[i].key, key) == 0)
            return obj->items[i].str;
    }
    return NULL;
}

int mw_json_uint(const mw_json_obj *obj, const char *key, uint64_t *out)
{
    size_t i;

    if (!obj || !key || !out)
        return 0;
    for (i = 0; i < obj->count; i++) {
        if (obj->items[i].type == MW_JSON_NUM &&
            strcmp(obj->items[i].key, key) == 0) {
            *out = obj->items[i].num;
            return 1;
        }
    }
    return 0;
}
