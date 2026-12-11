/* gemxsys.h - the system's own calls for programs, on GemX (libtos; X3)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bare-metal edition's header of the same name (its C12): the system's version, the running
 * program's path, name and data folder, and the one .INF reader.  The NetBSD edition
 * kept the interface so that the bare-metal edition's programs build unchanged (plan,
 * section 2), with GemX's answers: paths are the system's, an
 * application's data folder is ~/.local/share/NAME.
 */
#ifndef GEMXSYS_H
#define GEMXSYS_H

#include <stddef.h>

#define GEMX_VERSION    "0.3"       /* the version libtos was built as: ot_version's when SystemVersion is not there */
#define GEMX_REVISION   "X3"
#define GEMX_VERSION_FILE "/System/GEM/share/SystemVersion"  /* the installed system's (tools/mkdisk.py, update) */

/* the installed system's version, GEMX_VERSION_FILE's first line ("0.8.0"), as a bundle's NAME.INF's min_os is
 * compared with it -- GEMX_VERSION when the file is not there; and the revision libtos was built as */
const char *ot_version(void);
const char *ot_revision(void);

/* the running program's path, "/Applications/Notepad.axf/Notepad.prg"; "" when not known */
const char *ot_progpath(void);

/* the running program's NAME (its bundle's, NAME.axf, else its file's without its type) into buf */
int ot_appname(char *buf, size_t n);

/* its settings and data folder, ~/.local/share/NAME, into buf, made if missing: 0, -1 */
int ot_appdata(char *buf, size_t n);

/* ---- .INF files: the system's one reader ----
 * one entry: its section ("" before the first), key and value, and its line -- or, with key and
 * value NULL, a section's start; non-zero stops the reading */
typedef int (*ot_inf_fn)(void *ctx, const char *section, const char *key, const char *value, int line);

/* text (len bytes) read through fn: 0; fn's answer if it stopped; or, if a line is neither an entry,
 * a section, a comment nor blank, minus the first such line's number */
int ot_inf_parse(const char *text, size_t len, ot_inf_fn fn, void *ctx);

/* the file at path read the same way (up to 64 KiB): ot_inf_parse's answer, or -1 if it is not there */
int ot_inf_load(const char *path, ot_inf_fn fn, void *ctx);

/* GemX (X5): a block of global memory of this program's (Mxalloc's global flag) kept for seconds after
 * the program ends, so that a message's data it points to outlives a sender that ends at once (libaes's
 * copies, D17); 0, or -1 when addr is no such block */
int ot_global_linger(void *addr, int seconds);

#endif
