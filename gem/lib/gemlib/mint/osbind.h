/* OpenTOS -- <mint/osbind.h>, for programs written for MiNT's library: OpenTOS's
 * (D86), on OpenTOS's <osbind.h> (C9b6a).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * <osbind.h>'s calls with the library's types where it gives them: Fgetdta()
 * a _DTA * (OpenTOS's already), Keytbl() a _KEYTAB * of unshift, shift and
 * caps.  OpenTOS's trap macros take four arguments after the function's
 * number (OpenTOS's took any number).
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
