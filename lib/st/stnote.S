/*	stnote.S - Gem-X's ST note (D17; GemBSD's lib/st/stnote.S): linked into a program built in
 *	ST mode (tools/gemx.py program(..., st=FLAGS))
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	The kernel (patches/linux/gemx-st-mode.patch) keeps a program with this note below 2 GB:
 *	name "Gem-X", type 1, a word of flags -- 1 below 2 GB, 2 plain Malloc from global memory as
 *	well (libtos reads them too).  ST_FLAGS is set by the build.
 */
#ifndef ST_FLAGS
#define	ST_FLAGS	1
#endif

	.section .note.gemx.st, "a", @note
	.p2align 2
	.long	6			/* the name's size, with its NUL */
	.long	4			/* the description's: the flags */
	.long	1			/* the type: ST mode */
	.asciz	"Gem-X"
	.p2align 2
	.long	ST_FLAGS

	.section .note.GNU-stack, "", @progbits
