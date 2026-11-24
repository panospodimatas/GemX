/*	stnote.S - GemX's ST note (D17; the NetBSD edition's lib/st/stnote.S): linked into a program built in
 *	ST mode (tools/gemx.py program(..., st=FLAGS))
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	The kernel (patches/linux/gemx-st-mode.patch) keeps a program with this note below 2 GB:
 *	name "GemX", type 1, a word of flags -- 1 below 2 GB, 2 plain Malloc from global memory as
 *	well (libtos reads them too).  ST_FLAGS is set by the build.
 */
#ifndef ST_FLAGS
#define	ST_FLAGS	1
#endif

	.section .note.gemx.st, "a", %note	/* (%: ARM's assembler reads @ as a comment) */
	.p2align 2
	.long	5			/* the name's size, with its NUL */
	.long	4			/* the description's: the flags */
	.long	1			/* the type: ST mode */
	.asciz	"GemX"
	.p2align 2
	.long	ST_FLAGS

	.section .note.GNU-stack, "", %progbits
