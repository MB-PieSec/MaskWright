#include <mw/mem.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int mw_size_mul(size_t a, size_t b, size_t *out)
{
    if (a != 0 && b > SIZE_MAX / a)
        return -1;
    *out = a * b;
    return 0;
}

void *mw_calloc(size_t count, size_t size)
{
    size_t total;

    if (mw_size_mul(count, size, &total) != 0)
        return NULL;
    if (total == 0)
        total = 1; /* keep a non-NULL result for zero requests */
    return calloc(1, total);
}

void *mw_realloc_array(void *ptr, size_t count, size_t size)
{
    size_t total;

    if (mw_size_mul(count, size, &total) != 0)
        return NULL;
    if (total == 0)
        total = 1;
    return realloc(ptr, total);
}

char *mw_strdup(const char *s)
{
    size_t len;
    char *copy;

    if (!s)
        return NULL;
    len = strlen(s) + 1;
    copy = mw_calloc(len, 1);
    if (!copy)
        return NULL;
    memcpy(copy, s, len);
    return copy;
}

/* The volatile loop keeps the compiler from eliding the wipe. This is the
 * tree's shared zeroing helper, including for secret buffers today; libsodium
 * is present for its crypto APIs, while this helper stays dependency-free for
 * callers outside libsodium-linked code. */
void mw_memzero(void *ptr, size_t len)
{
    volatile unsigned char *p = (volatile unsigned char *)ptr;

    while (len--)
        *p++ = 0;
}
