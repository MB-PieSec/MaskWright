#ifndef MW_PSL_H
#define MW_PSL_H

#include <stddef.h>

/* Registrable domain lookup with the bundled Public Suffix List (F6, M7.2).
 *
 * A registrable domain is the public suffix plus one label: "a.b.co.uk" ->
 * "b.co.uk", "a.github.io" -> "a.github.io". Site history, mismatch detection
 * (M7.3) and rules matching key on it, so "login.example.co.uk" and
 * "shop.example.co.uk" are remembered as one site.
 *
 * The list ships as data/public_suffix_list.dat (MPL-2.0) and is compiled in
 * by scripts/gen_psl.py; the ICANN and PRIVATE sections are both used, so
 * "a.github.io" does not collapse to "github.io". IDN names must arrive as
 * A-labels ("xn--..."), which is what DNS wire names and this project's
 * hostname paths already produce; U-labels are rejected, not punycoded here.
 */

#define MW_PSL_OK  0
#define MW_PSL_ERR (-1)

/* Writes the registrable domain of hostname (lower case, no trailing dot)
 * into out, NUL-terminated, and returns MW_PSL_OK. MW_PSL_ERR when hostname
 * is empty, too long, malformed (empty or over-long label, a label starting
 * or ending with '-', a non-printable or non-ASCII byte), is itself a public
 * suffix, or out is too small. Underscore labels are accepted (DNS query
 * names carry them for SRV/DKIM). out is untouched on failure. */
int mw_psl_registrable(const char *hostname, char *out, size_t cap);

/* Version string of the compiled-in list (from the data file header). */
const char *mw_psl_version(void);

/* Number of rules compiled in. */
size_t mw_psl_rule_count(void);

#endif /* MW_PSL_H */
