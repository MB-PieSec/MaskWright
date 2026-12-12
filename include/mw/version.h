#ifndef MW_VERSION_H
#define MW_VERSION_H

/* Returns the product version string, for example "0.1.0".
 * The value comes from the build (see branding.h), never from a literal. */
const char *mw_version(void);

#endif /* MW_VERSION_H */
