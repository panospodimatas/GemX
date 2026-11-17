/* pimint.h - libpim's own helpers, shared by pim.c and vcard.c (X11d1)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_PIMINT_H
#define GEMX_PIMINT_H
#include <stddef.h>

void pim_file_of(const char *kind, const char *uid, const char *ext, char *path, size_t n);
char *pim_read_file(const char *path, size_t *len);
int pim_write_file(const char *path, const char *data, size_t len);
char **pim_files(const char *kind, const char *ext);
void pim_files_free(char **v);
int strcmp_ptr(const char **a, const char **b);

#endif
