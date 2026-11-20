/* GemX -- Pure C's <ext.h>: its extras to the C library (C9b6d; the bare-metal edition's
 * without its DOS headers: GemX has no DOS) -- max and min, the
 * case-blind compares, numbers to text, a file's length, delay and sleep.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _COMPAT_PUREC_EXT_H
#define _COMPAT_PUREC_EXT_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define FA_RDONLY   0x01
#define FA_ARCH     0x20

#ifndef max
#define max(a, b)   (((a) > (b)) ? (a) : (b))
#define min(a, b)   (((a) < (b)) ? (a) : (b))
#endif
#define stricmp     strcasecmp
#define strnicmp    strncasecmp
#define strcmpi     strcasecmp

static inline char *__pc_ultoa(unsigned long v, char *buf, int radix)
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
#define ultoa(v, b, r)  __pc_ultoa((v), (b), (r))
#define ltoa(v, b, r)   ((long)(v) < 0 && (r) == 10 ? (*(b) = '-', __pc_ultoa(-(unsigned long)(v), (b) + 1, 10), (b)) \
                                                    : __pc_ultoa((unsigned long)(v), (b), (r)))
#define itoa(v, b, r)   ltoa((long)(v), (b), (r))

static inline long filelength(int fd)
{
    struct stat st;
    return fstat(fd, &st) ? -1L : (long)st.st_size;
}

/* delay: milliseconds -- libgemx's, <conio.h>'s too (C9b6e) */
void delay(unsigned ms);

#endif
