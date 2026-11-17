/* OpenTOS -- what CF-Lib takes from MiNT's library beyond the headers of
 * <gem.h> (D86): <support.h>'s number and path helpers and its DTA, each
 * file of CF-Lib built with this first (build.py's cflib()).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _CFLIB_OPENTOS_H
#define _CFLIB_OPENTOS_H

#include <stdio.h>
#include <mint/osbind.h>

#define DTA _DTA

static __inline__ char *ltoa(long n, char *buf, int radix)
{
    if (radix == 10) {
        sprintf(buf, "%ld", n);
        return buf;
    }
    char t[72];
    int i = 0, neg = n < 0;
    unsigned long u = neg ? 0UL - (unsigned long)n : (unsigned long)n;
    do
        t[i++] = "0123456789abcdefghijklmnopqrstuvwxyz"[u % (unsigned)radix];
    while ((u /= (unsigned)radix) != 0);
    char *p = buf;
    if (neg)
        *p++ = '-';
    while (i)
        *p++ = t[--i];
    *p = 0;
    return buf;
}

static __inline__ char *ultoa(unsigned long u, char *buf, int radix)
{
    char t[72];
    int i = 0;
    do
        t[i++] = "0123456789abcdefghijklmnopqrstuvwxyz"[u % (unsigned)radix];
    while ((u /= (unsigned)radix) != 0);
    char *p = buf;
    while (i)
        *p++ = t[--i];
    *p = 0;
    return buf;
}

/* a Unix path as a DOS one: the separators turned */
static __inline__ int unx2dos(const char *u, char *d)
{
    for (; *u; u++)
        *d++ = *u == '/' ? '\\' : *u;
    *d = 0;
    return 0;
}

#endif
