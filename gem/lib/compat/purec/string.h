/* GemX -- Pure C's <string.h>: newlib's, and Pure C's names for the
 * comparisons that ignore case (C9b6g, found with BIG2).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _COMPAT_PUREC_STRING_H
#define _COMPAT_PUREC_STRING_H

#include_next <string.h>
#include <strings.h>

static inline int stricmp(const char *a, const char *b)
{
    return strcasecmp(a, b);
}

static inline int strnicmp(const char *a, const char *b, size_t n)
{
    return strncasecmp(a, b, n);
}

#ifndef __NEWLIB__
/* GemX: musl has no strupr and strlwr, which newlib gave the bare-metal edition */
#include <ctype.h>

static inline char *strupr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)toupper((unsigned char)*p);
    return s;
}

static inline char *strlwr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    return s;
}
#endif

#endif
