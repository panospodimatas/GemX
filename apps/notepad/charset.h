/*
 * charset.h - NOTEPAD.PRG's encodings (charset.c): UTF-8, GemX's PC code pages and the Atari programs' sets
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */
#ifndef CHARSET_H
#define CHARSET_H

#include <stddef.h>

#define CS_UTF8         0               /* the first: UTF-8 */

/* the regions the sets are named for (the menu's words, notepad.c's) */
enum { CSR_NONE, CSR_WESTERN, CSR_US, CSR_GREEK, CSR_RUSSIAN, CSR_CENTRAL, CSR_TURKISH, CSR_ARABIC, CSR_LATIN2,
       CSR_BALTIC, CSR_SOUTH, CSR_CYRILLIC, CSR_ICELANDIC, CSR_HEBREW, CSR_UKRAINIAN, CSR_BELARUSIAN };

/* how many encodings; k's id ("UTF-8", "CP737", "ATARI-GR"), its PC page (0 none), its Atari set ("GR", NULL
 * none) and its region; an id's k, -1 none */
int charset_count(void);
const char *charset_id(int k);
unsigned charset_pc(int k);
const char *charset_atari(int k);
int charset_region(int k);
int charset_of_id(const char *id);

/* a file's that is not UTF-8 (D75): one in ~/Atari, the Atari C:, the Atari programs' set (ATARICP); any
 * other GemX's PC code page (CODEPAGE) */
int charset_default(const char *path);

/* whether text is UTF-8 throughout */
int charset_is_utf8(const char *text, size_t len);

/* text in encoding k as UTF-8, malloc'd, its length in *outlen; NULL when memory is short */
char *charset_decode(int k, const char *text, size_t len, size_t *outlen);

/* UTF-8 text in encoding k, malloc'd, its length in *outlen; *lost the characters k has not (written ?);
 * NULL when memory is short */
char *charset_encode(int k, const char *utf8, size_t len, size_t *outlen, long *lost);

#endif
