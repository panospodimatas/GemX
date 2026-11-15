/*
 * charset.h - NOTEPAD.PRG's eight-bit files (charset.c)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */
#ifndef CHARSET_H
#define CHARSET_H

#include <stddef.h>

/* whether text is UTF-8 throughout */
int charset_is_utf8(const char *text, size_t len);

/* eight-bit text in the language's Atari charset as UTF-8, malloc'd, its
 * length in *outlen; NULL when memory is short */
char *charset_to_utf8(const char *text, size_t len, size_t *outlen);

/* that charset's name ("Greek", ...) */
const char *charset_name(void);

#endif
