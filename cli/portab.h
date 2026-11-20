/*
 * portab.h - the Atari and PC GEM portable types: the bare-metal edition's (C9b6c)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * Legacy GEM sources size their data with these names (CF-Lib's
 * resources among them).  They keep the widths those sources were written
 * for, which is why LONG is 32 bits though C's long is 64 bits here.
 */

#ifndef _PORTAB_H
#define _PORTAB_H

#include <stdint.h>

typedef int8_t      BYTE;
typedef uint8_t     UBYTE;
typedef int16_t     WORD;
typedef uint16_t    UWORD;
typedef int32_t     LONG;
typedef uint32_t    ULONG;
typedef int16_t     BOOLEAN;
typedef void        VOID;

#ifndef TRUE
#define TRUE    1
#define FALSE   0
#endif
#ifndef NULL
#define NULL    ((void *)0)
#endif

#define GLOBAL
#define LOCAL   static
#define EXTERN  extern
#define REG     register

/* EmuCon (GemX): what OpenCon takes from EmuTOS's own portab.h */
#define NORETURN    __attribute__ ((__noreturn__))
#define UNUSED(x)   (void)(x)
#define MAKE_UWORD(hi,lo) (((UWORD)(UBYTE)(hi) << 8) | (UBYTE)(lo))
#define MAKE_ULONG(hi,lo) (((ULONG)(UWORD)(hi) << 16) | (UWORD)(lo))
#define LOWORD(x)   ((UWORD)(unsigned long)(x))
#define HIWORD(x)   ((UWORD)((unsigned long)(x) >> 16))
#define LOBYTE(x)   ((UBYTE)(UWORD)(x))
#define HIBYTE(x)   ((UBYTE)((UWORD)(x) >> 8))
#define FALLTHROUGH __attribute__ ((fallthrough))

#endif
