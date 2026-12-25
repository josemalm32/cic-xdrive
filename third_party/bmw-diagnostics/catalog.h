/* Compact ECU/fault catalog written by tools/bmw_catalog.py (E and F series).
 *   <dir>/catalog/ecus.tsv      series proto addr var diag sgbd group name
 *   <dir>/catalog/dtc/<SGBD>.txt  CODE6HEX<TAB>text (German for now) */
#ifndef BD_CATALOG_H
#define BD_CATALOG_H
#include "detail.h"
typedef struct {
    char series[6], proto, var[5], sgbd[16], group[12], name[56];
    unsigned addr, diag;       /* diag: KWP 16-bit index, UDS 24-bit index */
} BdEcuDef;
typedef struct { BdEcuDef *row; unsigned count; char dir[320]; } BdCatalog;

int bd_catalog_load(BdCatalog *c, const char *dir);   /* 0 ok, -1 missing/empty */
void bd_catalog_free(BdCatalog *c);
/* Exact match; KWP var "*" in the catalog matches anything. NULL if unknown.
 * `exclude`/`set` narrow by series: a row is eligible when its series is in
 * the NUL-separated list `allowed` (NULL = all). */
const BdEcuDef *bd_catalog_find(const BdCatalog *c, char proto, unsigned addr,
                                unsigned diag, const char *var, const char *allowed);
/* Unique probe addresses for a protocol, ascending, restricted to `allowed`
 * series (NULL = all). Returns count written (<= max). */
unsigned bd_catalog_addresses(const BdCatalog *c, char proto, const char *allowed,
                              unsigned *out, unsigned max);
/* Fault text for sgbd/code; 0 found, -1 unknown. */
int bd_catalog_text(const BdCatalog *c, const char *sgbd, unsigned long code, char *out, unsigned cap);
/* Extended-data layout and environment list for one fault (KWP). 0 found,
 * -1 when the SGBD has no verified detail file or the fault has no entry. */
int bd_catalog_detail(const BdCatalog *c, const char *sgbd, unsigned long code, BdDetail *d);
/* Series list helpers: `list` is "E90\0E91\0\0". */
int bd_series_has(const char *list, const char *series);
#endif
