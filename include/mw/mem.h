#ifndef MW_MEM_H
#define MW_MEM_H

#include <stddef.h>

/* Overflow-checked allocation helpers. All return NULL on failure. */
void *mw_calloc(size_t count, size_t size);
void *mw_realloc_array(void *ptr, size_t count, size_t size);

/* Returns 0 on success, -1 if a * b overflows size_t. */
int mw_size_mul(size_t a, size_t b, size_t *out);

/* Duplicate a C string into a new allocation. */
char *mw_strdup(const char *s);

/* Zero memory in a way the optimizer will not remove. */
void mw_memzero(void *ptr, size_t len);

#endif /* MW_MEM_H */
