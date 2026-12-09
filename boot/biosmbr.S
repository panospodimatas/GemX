/*
 * biosmbr.S - GemX's MBR boot code, for PCs without UEFI (X24e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The first 440 bytes of a GemX stick (the ISO written whole: tools/mkiso.py) -- before the disk signature and
 * the protective MBR's partition table, which stay as they are (UEFI reads the GPT and never runs this).  A BIOS
 * loads it at 0000:7C00 with the disk's number in DL.  It moves itself to 0000:0600, reads GemX's BIOS loader
 * (boot/gemxbios.S) from the disk to 0000:7C00 by LBA (INT 13h's extensions) and enters it at its disk entry,
 * 0000:7C03, with DL as it was.  The loader's place, its first sector and its count, are in the DAP below:
 * tools/biosboot.py writes them there (after the "GXMBR1" mark).  A BIOS without the extensions, or a loader
 * that cannot be read, gets a line on the screen; a key then hands the machine back to the BIOS (INT 18h), which
 * tries its next boot device.
 *
 * Built by tools/biosboot.py: llvm-mingw's clang (i386, .code16), lld linked at 0x0600, a flat binary.
 */
	.code16
	.text
	.globl	_start
_start:
	jmp	start
	.ascii	"GXMBR1"
dap:					/* INT 13h AH=42h's disk address packet */
	.byte	16, 0
	.word	8			/* sectors: the loader's 4 KiB (tools/biosboot.py, init/update.c) */
	.word	0x7c00, 0		/* to 0000:7C00 */
	.quad	0			/* from this sector (tools/biosboot.py) */

start:
	cli
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7c00, %sp
	sti
	cld
	movw	$0x7c00, %si		/* out of the loader's way */
	movw	$0x0600, %di
	movw	$256, %cx
	rep movsw
	ljmp	$0, $moved

moved:
	movb	%dl, drive
	movb	$0x41, %ah		/* the extensions there? */
	movw	$0x55aa, %bx
	int	$0x13
	jc	noext
	cmpw	$0xaa55, %bx
	jne	noext
	movw	$3, %bp			/* three tries (a stick's first read can fail) */
read:
	movw	$dap, %si
	movb	$0x42, %ah
	movb	drive, %dl
	int	$0x13
	jnc	readok
	xorb	%ah, %ah		/* reset the disk, again */
	movb	drive, %dl
	int	$0x13
	decw	%bp
	jnz	read
	jmp	readerr
readok:
	cmpl	$0x49425847, 0x7c08	/* "GXBI": the loader's mark, "GXBIOS1" */
	jne	readerr
	movb	drive, %dl
	ljmp	$0, $0x7c03		/* the loader's disk entry */

noext:
	movw	$msg_ext, %si
	jmp	fail
readerr:
	movw	$msg_read, %si
fail:
	lodsb
	testb	%al, %al
	jz	1f
	movb	$0x0e, %ah
	movw	$7, %bx
	int	$0x10
	jmp	fail
1:	xorb	%ah, %ah		/* a key, then the BIOS's next boot device */
	int	$0x16
	int	$0x18
2:	hlt
	jmp	2b

drive:	.byte	0x80
msg_ext:
	.asciz	"GemX: this BIOS cannot read the disk by LBA. Press a key."
msg_read:
	.asciz	"GemX: the boot loader cannot be read. Press a key."
