#ifndef MW_GEO_INTERNAL_H
#define MW_GEO_INTERNAL_H

#include <stddef.h>

/* Copies third-party display text of a known length into a fixed field,
 * dropping bytes that would need JSON escaping. Shared by the online parser
 * and the offline database reader (whose strings are not NUL-terminated). */
void mw_geo_text_copy_n(char *dst, size_t cap, const char *src, size_t len);

#endif /* MW_GEO_INTERNAL_H */
