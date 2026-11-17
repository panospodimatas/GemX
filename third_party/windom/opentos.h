/* OpenTOS -- what WinDom takes from its compilers' libraries beyond
 * <gem.h> (D86), each file of WinDom built with this first (build.py's
 * windom()).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _WINDOM_OPENTOS_H
#define _WINDOM_OPENTOS_H

#include <strings.h>

#define stricmp strcasecmp
#define strnicmp strncasecmp

#ifndef __NEWLIB__
/* Gem-X: musl has no strupr and strlwr, which newlib gave OpenTOS */
#include <ctype.h>

static __inline__ char *strupr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)toupper((unsigned char)*p);
    return s;
}

static __inline__ char *strlwr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    return s;
}
#endif

#endif
