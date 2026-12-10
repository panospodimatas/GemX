/* pimint.h - libpim's own helpers, shared by its files (X11d1; X25a: the items in pim.db, store.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_PIMINT_H
#define GEMX_PIMINT_H
#include "pim.h"
#include <stddef.h>

typedef struct sqlite3 sqlite3;

/* a file outside pim.db (a .ics or .vcf imported or exported): read whole (malloc'd), written whole (fsync'd) */
char *pim_read_file(const char *path, size_t *len);
int pim_write_file(const char *path, const char *data, size_t len);
int strcmp_ptr(const char **a, const char **b);

/* an item's text read as an event (its first VEVENT that overrides none) or a to-do: 0 (pim_event_clear,
 * pim_todo_clear after), or -1 (E, T not set) */
int pim_event_parse(const char *text, PimEvent *e);
int pim_todo_parse(const char *text, PimTodo *t);

/* ---- pim.db (store.c) ---- */

/* ~/.local/share/gemx/pim ($XDG_DATA_HOME/gemx/pim), where pim.db is; static storage */
const char *pim_base(void);
/* the open database (made, and the old folders read in, at the first call); NULL when it cannot be opened */
sqlite3 *pim_db(void);
/* 1 BEGIN IMMEDIATE, 0 COMMIT, -1 ROLLBACK: 0, or -1 */
int pim_tx(int begin);
/* an item's name from its UID: letters, digits, . _ - @ kept, the rest _; then EXT (".ics") */
void pim_name_of(const char *uid, const char *ext, char *name, size_t n);
/* KIND's item NAME's text (malloc'd), or NULL */
char *pim_item_get(const char *kind, const char *name, size_t *len);
/* written (made or replaced): 0, or -1 */
int pim_item_put(const char *kind, const char *name, const char *text, size_t len);
/* 0 when it was there and is gone, -1 */
int pim_item_delete(const char *kind, const char *name);
/* FN for each of KIND's items whose name ends in EXT (not a sync's NAME.EXT.conflict), by name: their number */
int pim_items_each(const char *kind, const char *ext,
                   void (*fn)(const char *name, const char *text, size_t len, void *data), void *data);
/* their names (malloc'd, NULL-ended; pim_files_free) */
char **pim_items(const char *kind, const char *ext);
void pim_files_free(char **v);

/* ---- the search's index (search.c, X25b) ---- */

/* KIND's item NAME (its TEXT) indexed again: 0, or -1; a sync's NAME.conflict not */
int pim_index_item(const char *kind, const char *name, const char *text);
/* its doc and index rows gone */
void pim_unindex(const char *kind, const char *name);
/* every item indexed (pim.db made version 2) */
void pim_index_all(void);

#endif
