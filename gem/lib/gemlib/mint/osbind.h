/* GemX -- <mint/osbind.h>, for programs written for MiNT's library: GemX's
 * (D86), on its <osbind.h> (C9b6a).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * <osbind.h>'s calls with the library's types where it gives them: Fgetdta()
 * a _DTA * (GemX's already), Keytbl() a _KEYTAB * of unshift, shift and
 * caps.  GemX's trap macros take four arguments after the function's
 * number (the bare-metal edition's took any number).
 */
#ifndef _MINT_OSBIND_H
#define _MINT_OSBIND_H

#include <osbind.h>

typedef struct {
    char *unshift;
    char *shift;
    char *caps;
} _KEYTAB;

#undef Keytbl                           /* <osbind.h>'s a void * */
#define Keytbl(u, s, c) ((_KEYTAB *)xbios(0x10, (long)(u), (long)(s), (long)(c), 0))

#ifndef FA_CHANGED
#define FA_CHANGED  FA_ARCHIVE
#endif

#endif
