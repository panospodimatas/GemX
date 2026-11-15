/* OpenTOS -- <compiler.h>, MiNT's library's compiler words, for programs
 * and libraries written for gemlib (D86): the C library's <sys/cdefs.h>
 * and the few names it does not give.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _COMPILER_H
#define _COMPILER_H

#include <sys/cdefs.h>

#ifndef __CDECL
#define __CDECL
#endif
#ifndef __EXTERN
#define __EXTERN extern
#endif
#ifndef __PROTO
#define __PROTO(x) x
#endif
#ifndef __EXITING
#define __EXITING void
#endif
#ifndef __NORETURN
#define __NORETURN __attribute__((__noreturn__))
#endif
#ifndef __CLOBBER_RETURN
#define __CLOBBER_RETURN(a)
#endif
#ifndef AND_MEMORY
#define AND_MEMORY , "memory"
#endif

#endif
