/*
 * gemxbios.S - GemX's BIOS loader: the live system's kernel started on a PC without UEFI (X24e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * UEFI machines start gemxboot (boot/gemxboot.c); a PC with a BIOS only starts this, 2 KiB at most, at 0000:7C00:
 *   - from a CD, as El Torito's BIOS boot image (no emulation; DL the CD drive, 2048-byte sectors): at offset 0;
 *   - from a stick or a disk, read there by GemX's MBR (boot/biosmbr.S; DL the disk, 512-byte sectors): at
 *     offset 3.
 * Each entry has its kernel: the same files gemxboot starts, KERNELCD.EFI on a CD (the live slot on /dev/sr0)
 * and KERNEL.EFI on a stick (by PARTLABEL) -- an EFI-stub kernel is a bzImage too, started here through Linux's
 * 16-bit boot protocol (Documentation/arch/x86/boot.rst).  Their places in the medium (a byte offset and a size:
 * the files are contiguous in the ESP's FAT, tools/fat.py) are in the table after the "GXBIOS1" mark, written by
 * tools/biosboot.py.  The kernel's command line is built in (CMDLINE_OVERRIDE): the loader passes an empty one.
 *
 * It reads the kernel's setup to 2000:0000 and the rest to 1 MiB (INT 13h's extensions into a buffer at
 * 3000:0000, copied up in "unreal" mode: 4 GiB segment limits from a moment in protected mode), chooses a VESA
 * mode for the kernel to set (vid_mode: the largest 32-bit linear mode that fits the display's preferred size from
 * its EDID, or 1920x1200; the kernel's sysfb hands it to simpledrm as the UEFI's GOP frame buffer is), fills in
 * the setup header and jumps to the setup's code.  A read or a kernel that is not there: a line on the screen,
 * a key, and the BIOS's next boot device (INT 18h).
 *
 * Built by tools/biosboot.py: llvm-mingw's clang (i386, .code16), lld linked at 0x7C00, a flat binary.
 */
	.code16
	.text
	.globl	_start

	.set	SETUP, 0x20000		/* the kernel's real-mode part, 2000:0000; its heap and stack to 2000:E000 */
	.set	CMDLINE, 0x2e000
	.set	BOUNCE_SEG, 0x3000	/* INT 13h's buffer, 3000:0000 */
	.set	BOUNCE, 0x30000
	.set	CHUNK, 0x8000		/* 32 KiB a read: 64 or 16 sectors */
	.set	HIGH, 0x100000		/* the protected-mode part */
	.set	VBEINFO, 0x1000
	.set	MODEINFO, 0x1200
	.set	EDID, 0x1400

_start:
	jmp	cd_entry		/* 0: El Torito */
	nop
	jmp	disk_entry		/* 3: GemX's MBR */
	.org	8
	.ascii	"GXBIOS1\0"
cd_off:	.long	0			/* tools/biosboot.py: KERNELCD.EFI's byte offset in the medium, its size */
cd_size:
	.long	0
disk_off:
	.long	0			/* KERNEL.EFI's */
disk_size:
	.long	0

cd_entry:
	cli
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7c00, %sp
	ljmp	$0, $1f			/* (a BIOS may start it as 07C0:0000) */
1:	movb	$11, shift
	movl	cd_off, %eax
	movl	cd_size, %ecx
	jmp	main

disk_entry:
	cli
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7c00, %sp
	ljmp	$0, $1f
1:	movb	$9, shift
	movl	disk_off, %eax
	movl	disk_size, %ecx

main:
	sti
	cld
	movb	%dl, drive
	movl	%eax, k_off
	movl	%ecx, k_size
	movw	$msg_hello, %si
	call	puts
	cmpl	$0, k_size
	je	nokernel
	call	a20
	/* the setup's first two sectors: its size, and that it is Linux's ("HdrS" at 202h) */
	movl	$SETUP, rd_dest
	movl	k_off, %eax
	movl	%eax, rd_off
	movl	$1024, rd_len
	call	read_bytes
	call	unreal
	movl	$SETUP, %ebx
	cmpl	$0x53726448, 0x202(%ebx)	/* "HdrS" */
	jne	nokernel
	movzbl	0x1f1(%ebx), %eax		/* setup_sects, 0 meaning 4 */
	testl	%eax, %eax
	jnz	1f
	movl	$4, %eax
1:	incl	%eax
	shll	$9, %eax
	movl	%eax, setup_len
	/* all of the setup, then the rest at 1 MiB */
	movl	$SETUP, rd_dest
	movl	k_off, %eax
	movl	%eax, rd_off
	movl	setup_len, %eax
	movl	%eax, rd_len
	call	read_bytes
	movl	$HIGH, rd_dest
	movl	k_off, %eax
	addl	setup_len, %eax
	movl	%eax, rd_off
	movl	k_size, %eax
	subl	setup_len, %eax
	movl	%eax, rd_len
	call	read_bytes
	call	choose_mode
	/* the setup header (boot.rst): a loader of no listed type, the heap, an empty command line */
	call	unreal
	movl	$SETUP, %ebx
	movw	vid_mode, %ax
	movw	%ax, 0x1fa(%ebx)
	movb	$0xff, 0x210(%ebx)		/* type_of_loader */
	orb	$0x80, 0x211(%ebx)		/* loadflags: CAN_USE_HEAP */
	movw	$0xde00, 0x224(%ebx)		/* heap_end_ptr */
	movl	$CMDLINE, 0x228(%ebx)		/* cmd_line_ptr */
	movl	$CMDLINE, %edi
	movb	$0, (%edi)
	cli
	movw	$SETUP >> 4, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	movw	%ax, %ss
	movw	$0xe000, %sp
	ljmp	$(SETUP >> 4) + 0x20, $0

nokernel:
	movw	$msg_kernel, %si
	jmp	fail
readerr:
	movw	$msg_read, %si
fail:
	call	puts
	xorb	%ah, %ah
	int	$0x16
	int	$0x18
1:	hlt
	jmp	1b

/* rd_len bytes from byte rd_off of the medium to the 32-bit address rd_dest */
read_bytes:
	cmpl	$0, rd_len
	je	9f
	movb	shift, %cl
	movl	rd_off, %eax
	movl	%eax, %edx
	shrl	%cl, %eax
	movl	%eax, dap_lba
	movl	$1, %ebx
	shll	%cl, %ebx
	decl	%ebx			/* the sector's size less one */
	andl	%ebx, %edx		/* skip: where the bytes start in the first sector */
	movl	%edx, skip
	movl	$CHUNK, %eax
	subl	%edx, %eax
	cmpl	rd_len, %eax
	jbe	1f
	movl	rd_len, %eax
1:	movl	%eax, rd_n
	addl	%edx, %eax
	addl	%ebx, %eax
	shrl	%cl, %eax
	movw	%ax, dap_count
	movw	$3, %bp
2:	movw	$dap, %si
	movb	$0x42, %ah
	movb	drive, %dl
	int	$0x13
	jnc	3f
	xorb	%ah, %ah
	movb	drive, %dl
	int	$0x13
	decw	%bp
	jnz	2b
	jmp	readerr
3:	call	unreal
	movl	$BOUNCE, %esi
	addl	skip, %esi
	movl	rd_dest, %edi
	movl	rd_n, %ecx
	.byte	0x67			/* addr32: ESI, EDI and ECX */
	rep movsb
	movl	rd_n, %eax
	addl	%eax, rd_dest
	addl	%eax, rd_off
	subl	%eax, rd_len
	jmp	read_bytes
9:	ret

/* 4 GiB limits on DS, ES, FS and GS, their bases 0, back in real mode (a BIOS call may undo it: called again) */
unreal:
	pushl	%eax
	cli
	lgdt	gdtr
	movl	%cr0, %eax
	orb	$1, %al
	movl	%eax, %cr0
	jmp	1f
1:	movw	$8, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	movl	%cr0, %eax
	andb	$0xfe, %al
	movl	%eax, %cr0
	jmp	2f
2:	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %fs
	movw	%ax, %gs
	sti
	popl	%eax
	ret

/* the A20 line on: the BIOS's call, then port 92h's fast gate */
a20:
	movw	$0x2401, %ax
	int	$0x15
	inb	$0x92, %al
	testb	$2, %al
	jnz	1f
	orb	$2, %al
	andb	$0xfe, %al
	outb	%al, $0x92
1:	ret

/* vid_mode: the largest 32-bit linear VESA mode within the display's preferred size (EDID) or 1920x1200 */
choose_mode:
	movw	$1920, limx
	movw	$1200, limy
	movw	$0x4f15, %ax		/* VBE/DDC: the EDID's first block */
	movb	$1, %bl
	xorw	%cx, %cx
	xorw	%dx, %dx
	movw	$EDID, %di
	int	$0x10
	cmpw	$0x004f, %ax
	jne	1f
	cmpw	$0xff00, EDID		/* its header: 00 FF ... */
	jne	1f
	movzbw	EDID + 58, %ax		/* the first detailed timing: its active pixels */
	andw	$0xf0, %ax
	shlw	$4, %ax
	movb	EDID + 56, %al
	cmpw	$640, %ax
	jb	1f
	movzbw	EDID + 61, %dx
	andw	$0xf0, %dx
	shlw	$4, %dx
	movb	EDID + 59, %dl
	cmpw	$480, %dx
	jb	1f
	movw	%ax, limx
	movw	%dx, limy
1:	movl	$0x32454256, VBEINFO	/* "VBE2" */
	movw	$0x4f00, %ax
	movw	$VBEINFO, %di
	int	$0x10
	cmpw	$0x004f, %ax
	jne	9f
	cmpl	$0x41534556, VBEINFO	/* "VESA" */
	jne	9f
	movw	VBEINFO + 16, %ax	/* the mode list's far pointer */
	movw	%ax, %gs
	movw	VBEINFO + 14, %si
2:	movw	%gs:(%si), %cx
	addw	$2, %si
	cmpw	$0xffff, %cx
	je	9f
	testw	$0xfe00, %cx		/* (the kernel's modes: 0 to 1FFh) */
	jnz	2b
	pushw	%gs
	pushw	%si
	pushw	%cx
	movw	$0x4f01, %ax
	movw	$MODEINFO, %di
	int	$0x10
	popw	%cx
	popw	%si
	popw	%gs
	cmpw	$0x004f, %ax
	jne	2b
	movw	MODEINFO, %ax		/* supported, colour, graphics, linear */
	andw	$0x99, %ax
	cmpw	$0x99, %ax
	jne	2b
	cmpb	$1, MODEINFO + 0x18	/* one plane, 32 bits, direct colour */
	jne	2b
	cmpb	$32, MODEINFO + 0x19
	jne	2b
	cmpb	$6, MODEINFO + 0x1b
	jne	2b
	movw	MODEINFO + 0x12, %ax
	cmpw	limx, %ax
	ja	2b
	movw	MODEINFO + 0x14, %dx
	cmpw	limy, %dx
	ja	2b
	movzwl	%ax, %eax
	movzwl	%dx, %edx
	imull	%edx, %eax
	cmpl	best, %eax
	jbe	2b
	movl	%eax, best
	addw	$0x200, %cx		/* the kernel's VESA modes: 200h + the mode */
	movw	%cx, vid_mode
	jmp	2b
9:	xorw	%ax, %ax
	movw	%ax, %gs
	ret

puts:
	lodsb
	testb	%al, %al
	jz	1f
	movb	$0x0e, %ah
	movw	$7, %bx
	int	$0x10
	jmp	puts
1:	ret

	.p2align 3
gdt:	.quad	0
	.quad	0x008f92000000ffff	/* data: base 0, 4 GiB, 16-bit */
gdtr:	.word	15
	.long	gdt

dap:	.byte	16, 0
dap_count:
	.word	0
	.word	0, BOUNCE_SEG
dap_lba:
	.long	0, 0

drive:	.byte	0
shift:	.byte	9
vid_mode:
	.word	0xffff			/* none found: the kernel's text screen */
limx:	.word	0
limy:	.word	0
	.p2align 2
best:	.long	0
k_off:	.long	0
k_size:	.long	0
setup_len:
	.long	0
rd_dest:
	.long	0
rd_off:	.long	0
rd_len:	.long	0
rd_n:	.long	0
skip:	.long	0

msg_hello:
	.asciz	"GemX\r\n"
msg_kernel:
	.asciz	"GemX: no kernel to start. Press a key."
msg_read:
	.asciz	"GemX: the kernel cannot be read. Press a key."
