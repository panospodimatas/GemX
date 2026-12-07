/* GemX -- the Turbo C profile's header, included ahead of every source
 * by -include compat/turboc.h (tools/gemlibs.py; C9b6e, the bare-metal edition's, its D30).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What Turbo C 2.01 gave a program before its first line: its keywords
 * (far, near, huge, cdecl, pascal, interrupt -- empty here), __TURBOC__,
 * and the names of its <stdlib.h> and <string.h> that newlib lacks or
 * means otherwise: random(n), randomize(), max(), min(), stricmp, ltoa,
 * strrev and the rest.  Not __MSDOS__: GemX has no DOS, and a source's
 * DOS parts (int86, <dos.h>) are not built.  Its console is <conio.h>, its
 * graphics <graphics.h> (BGI over GEM, -lgraphics).
 */
#ifndef _COMPAT_TURBOC_H
#define _COMPAT_TURBOC_H

#define __TURBOC__  0x0201
#define __LARGE__   1                       /* far data: one heap, whole pointers */
#define __CDECL__   1

#define far
#define near
#define huge
#define _far
#define _near
#define _huge
#define cdecl
#define _cdecl
#define pascal
#define _pascal
#define interrupt
#define _interrupt
#define _export
#define _loadds
#define _saveregs

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

/* <stdlib.h>'s */
#define random(n)       ((int)(rand() % (n)))
#define randomize()     srand((unsigned)time(NULL))
#ifndef max
#define max(a, b)       (((a) > (b)) ? (a) : (b))
#define min(a, b)       (((a) < (b)) ? (a) : (b))
#endif
static inline char *__tc_ultoa(unsigned long v, char *buf, int radix)
{
    char t[72];
    int n = 0, k;                           /* C89: the profiles are gnu89 */
    do
        t[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % (unsigned)radix];
    while ((v /= (unsigned)radix) && n < 70);
    for (k = 0; k < n; k++)
        buf[k] = t[n - 1 - k];
    buf[n] = 0;
    return buf;
}
static inline char *__tc_ltoa(long v, char *buf, int radix)
{
    if (v < 0 && radix == 10) {
        buf[0] = '-';
        __tc_ultoa(-(unsigned long)v, buf + 1, 10);
        return buf;
    }
    return __tc_ultoa((unsigned long)v, buf, radix);
}
#define ltoa            __tc_ltoa
#define ultoa           __tc_ultoa
#define _itoa           itoa
#define _ltoa           ltoa
#define _ultoa          ultoa
#define _rotl(v, n)     ((unsigned)(((unsigned)(v) << ((n) & 15) | (unsigned)(v) >> (16 - ((n) & 15))) & 0xFFFF))
#define _rotr(v, n)     ((unsigned)(((unsigned)(v) >> ((n) & 15) | (unsigned)(v) << (16 - ((n) & 15))) & 0xFFFF))

/* <string.h>'s */
#define stricmp         strcasecmp
#define strcmpi         strcasecmp
#define strnicmp        strncasecmp
#define strncmpi        strncasecmp
#define _stricmp        strcasecmp
#define _strnicmp       strncasecmp
#define _strupr         strupr
#define _strlwr         strlwr
#define _strdup         strdup
#ifndef __NEWLIB__
/* GemX: musl has no strupr and strlwr, which newlib gave the bare-metal edition */
#include <ctype.h>
static inline char *__tc_strupr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)toupper((unsigned char)*p);
    return s;
}
static inline char *__tc_strlwr(char *s)
{
    for (char *p = s; *p; p++)
        *p = (char)tolower((unsigned char)*p);
    return s;
}
#define strupr          __tc_strupr
#define strlwr          __tc_strlwr
#endif
static inline char *__tc_strrev(char *s)
{
    size_t i, j;
    for (i = 0, j = strlen(s); j > i + 1; i++, j--) {
        char c = s[i];
        s[i] = s[j - 1];
        s[j - 1] = c;
    }
    return s;
}
static inline char *__tc_strnset(char *s, int c, size_t n)
{
    size_t i;
    for (i = 0; s[i] && i < n; i++)
        s[i] = (char)c;
    return s;
}
static inline int __tc_memicmp(const void *a, const void *b, size_t n)
{
    const unsigned char *p = a, *q = b;
    size_t i;
    for (i = 0; i < n; i++)
        if (tolower(p[i]) != tolower(q[i]))
            return tolower(p[i]) - tolower(q[i]);
    return 0;
}
#define strrev          __tc_strrev
#define _strrev         __tc_strrev
#define strnset         __tc_strnset
#define strset(s, c)    __tc_strnset((s), (c), (size_t)-1)
#define memicmp         __tc_memicmp

#endif
