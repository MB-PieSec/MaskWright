#ifndef MW_GEODB_H
#define MW_GEODB_H

#include <mw/err.h>
#include <mw/geo.h>

/* Offline geo source: a MaxMind DB file the user downloaded (GeoLite2-City
 * has IANA timezones; Country-only files leave the field empty). The file is
 * memory-mapped and never bundled with the app. */
typedef struct mw_geodb mw_geodb;

/* Opens path for lookups. MW_ERR_IO when the file is missing or not a valid
 * MaxMind DB. */
mw_err mw_geodb_open(const char *path, mw_geodb **out);

/* Safe on NULL. */
void mw_geodb_close(mw_geodb *db);

/* Fills out from the database. MW_ERR_INVALID for a malformed IP,
 * MW_ERR_NOTFOUND when the IP has no entry or the entry has no usable field. */
mw_err mw_geodb_lookup(const mw_geodb *db, const char *ip, mw_geo *out);

#endif /* MW_GEODB_H */
