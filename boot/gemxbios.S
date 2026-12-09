/*
 * gemxbios.S - GemX's BIOS loader: GemX's kernel started on a PC without UEFI (X24e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * UEFI machines start gemxboot (boot/gemxboot.c); a PC with a BIOS only starts this, 4 KiB at most, at 0000:7C00:
 *   - from a CD, as El Torito's BIOS boot image (no emulation; DL the CD drive, 2048-byte sectors; the BIOS loads
 *     its first 2 KiB, all the CD needs): at offset 0;
 *   - from a stick or a disk, read there by GemX's MBR (boot/biosmbr.S; DL the disk, 512-byte sectors): at
 *     offset 3.
 * Its table, after the "GXBIOS1" mark (tools/biosboot.py, init/update.c), says what to start:
 *   - the live system's (GemX's ISO, tools/mkiso.py): a kernel's place in the medium, a byte offset and a size --
 *     KERNELCD.EFI on a CD (the live slot on /dev/sr0), KERNEL.EFI on a stick (by PARTLABEL); the files are
 *     contiguous in the ESP's FAT (tools/fat.py);
 *   - an installed disk's (X24e, init/update.c): its boot block's sector.  The boot block, "GEMXBOOT", is the
 *     firmware's boot entries for a BIOS: the slot started first (BootOrder's), a slot to start once (BootNext's:
 *     taken off the block before its kernel starts, so a trial that fails starts the first slot again) and the EFI
 *     partition's first sector.  The kernel, EFI/GEMX/KERNELA.EFI or KERNELB.EFI, is found in that FAT16 by its
 *     name and read through its clusters, as gemxboot reads it -- an update rewrites the file; the other slot's
 *     when the chosen one has none.  No block yet (a disk the updater has not started on, as the gates' disks
 *     from tools/mkdisk.py): slot A, the EFI partition at 1 MiB, where GemX puts it.
 * An EFI-stub kernel is a bzImage too: read whole to 32 MiB, its setup copied to 2000:0000 and the rest to 1 MiB,
 * started through Linux's 16-bit boot protocol (Documentation/arch/x86/boot.rst).  The command line is the
 * kernel's own (CMDLINE_OVERRIDE): an empty one is passed.  Reads go by INT 13h's extensions into a buffer at
 * 3000:0000 and are copied up in "unreal" mode (4 GiB segment limits from a moment in protected mode).  The kernel
 * sets the VESA mode chosen here (vid_mode: the largest 32-bit linear mode that fits the display's preferred size
 * from its EDID, or 1920x1200); its sysfb hands it to simpledrm as the GOP's frame buffer is under UEFI.  A read
 * or a kernel that is not there: a line on the screen, a key, and the BIOS's next boot device (INT 18h).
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
	.set	STAGE, 0x2000000	/* the kernel file, whole, at 32 MiB */
	.set	VBEINFO, 0x1000
	.set	MODEINFO, 0x1200
	.set	EDID, 0x1400
	.set	BLOCK, 0x1600		/* the boot block */
	.set	FATBUF, 0x1800		/* a sector of the FAT */
	.set	SECBUF, 0x1a00		/* a sector of a folder, or the FAT's first */

_start:
	jmp	cd_entry		/* 0: El Torito */
	nop
	jmp	disk_entry		/* 3: GemX's MBR */
	.org	8
	.ascii	"GXBIOS1\0"
cd_off:	.long	0			/* the live system's: KERNELCD.EFI's byte offset in the medium, its size */
cd_size:
	.long	0
disk_off:
	.long	0			/* KERNEL.EFI's */
disk_size:
	.long	0
block_lba:
	.long	0			/* an installed disk's: its boot block's sector (0: none) */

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
	call	a20
	cmpl	$0, block_lba
	je	1f
	call	installed		/* the kernel in STAGE, k_size its size */
	jmp	2f
1:	cmpl	$0, k_size
	je	nokernel
	movl	$STAGE, rd_dest
	movl	k_off, %eax
	movl	%eax, rd_off
	movl	k_size, %eax
	movl	%eax, rd_len
	call	read_bytes
	/* Linux's ("HdrS" at 202h): its setup to 2000:0000, the rest to 1 MiB */
2:	call	unreal
	movl	$STAGE, %ebx
	cmpl	$0x53726448, 0x202(%ebx)
	jne	nokernel
	movzbl	0x1f1(%ebx), %eax		/* setup_sects, 0 meaning 4 */
	testl	%eax, %eax
	jnz	3f
	movl	$4, %eax
3:	incl	%eax
	shll	$9, %eax
	movl	%eax, setup_len
	movl	$STAGE, %esi
	movl	$SETUP, %edi
	movl	%eax, %ecx
	call	copy
	movl	$STAGE, %esi
	addl	setup_len, %esi
	movl	$HIGH, %edi
	movl	k_size, %ecx
	subl	setup_len, %ecx
	call	copy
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
	movw	$0, dap_buf
	movw	$BOUNCE_SEG, dap_buf + 2
	movb	$0x42, %al
	call	disk_io
	jc	readerr
	movl	$BOUNCE, %esi
	addl	skip, %esi
	movl	rd_dest, %edi
	movl	rd_n, %ecx
	call	copy
	movl	rd_n, %eax
	addl	%eax, rd_dest
	addl	%eax, rd_off
	subl	%eax, rd_len
	jmp	read_bytes
9:	ret

/* INT 13h's AH=AL (42h read, 43h write) with the DAP, three tries: CF on failure */
disk_io:
	movw	$3, %bp
	movb	%al, io_op
1:	movb	io_op, %ah
	xorb	%al, %al
	movw	$dap, %si
	movb	drive, %dl
	int	$0x13
	jnc	2f
	xorb	%ah, %ah		/* reset the disk, again */
	movb	drive, %dl
	int	$0x13
	decw	%bp
	jnz	1b
	stc
2:	ret

/* ECX bytes from ESI to EDI, 32-bit addresses (forward: EDI below ESI, or apart) */
copy:
	call	unreal
	.byte	0x67			/* addr32: ESI, EDI and ECX */
	rep movsb
	ret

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
dap_buf:
	.word	0, BOUNCE_SEG
dap_lba:
	.long	0, 0

drive:	.byte	0
shift:	.byte	9
io_op:	.byte	0x42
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

cd_end:					/* all a CD needs is above: El Torito's BIOS loads the first 2 KiB */
	.ascii	"GXCE"			/* (tools/biosboot.py checks where it is) */

/* ---- an installed disk: the boot block, the slot, its kernel in the EFI partition's FAT16 ---- */

installed:
	movl	$BLOCK, rd_dest
	movl	block_lba, %eax
	shll	$9, %eax
	movl	%eax, rd_off
	movl	$512, rd_len
	call	read_bytes
	cmpl	$0x584d4547, BLOCK	/* "GEMX" */
	jne	noblock
	cmpl	$0x544f4f42, BLOCK + 4	/* "BOOT" */
	jne	noblock
	cmpb	$1, BLOCK + 8		/* its version */
	jne	noblock
	movb	BLOCK + 9, %al		/* the slot first */
	movb	BLOCK + 10, %ah		/* a slot once */
	cmpb	$1, %ah
	ja	1f
	movb	%ah, %al
	movb	$0xff, BLOCK + 10	/* taken: the next start is the first slot's again */
	movw	%ax, slot_try
	movw	$1, dap_count
	movw	$BLOCK, dap_buf
	movw	$0, dap_buf + 2
	movl	block_lba, %eax
	movl	%eax, dap_lba
	movb	$0x43, %al		/* (a write that fails: the trial is tried again, the updater sees it) */
	call	disk_io
	movw	slot_try, %ax
1:	andb	$1, %al
	movb	%al, slot_try
	movl	BLOCK + 12, %eax	/* the EFI partition's first sector */
	movl	%eax, esp_lba
found:	call	fat_init
	call	find_kernel
	jnc	2f
	xorb	$1, slot_try		/* none: the other slot's */
	call	find_kernel
	jc	nokernel
2:	movl	%ecx, k_size
	movl	%ecx, k_left
	/* the file's clusters, runs of them at a time, to STAGE */
	movl	$STAGE, f_dest
3:	movl	%eax, f_start
	movl	%eax, f_cur
	movl	clusbytes, %edx
	movl	%edx, f_run
4:	movl	f_run, %edx		/* the run so far covers what is left: read it */
	cmpl	k_left, %edx
	jae	5f
	movl	f_cur, %eax
	call	fat_next
	movl	f_cur, %edx
	incl	%edx
	cmpl	%edx, %eax		/* the next cluster the one after: the run goes on */
	jne	5f
	movl	%eax, f_cur
	movl	clusbytes, %edx
	addl	%edx, f_run
	jmp	4b
5:	movl	f_run, %edx		/* this run: at most what is left */
	cmpl	k_left, %edx
	jbe	6f
	movl	k_left, %edx
6:	movl	%edx, rd_len
	subl	%edx, k_left
	movl	f_dest, %eax
	movl	%eax, rd_dest
	addl	%edx, f_dest
	movl	f_start, %eax
	call	cluster_off
	movl	%eax, rd_off
	call	read_bytes
	cmpl	$0, k_left
	je	7f
	movl	f_cur, %eax
	call	fat_next
	cmpl	$2, %eax
	jb	readerr
	cmpl	$0xfff7, %eax
	jae	readerr
	jmp	3b
7:	ret

/* no block yet (a disk GemX's updater has not started on): slot A, the EFI partition at 1 MiB, as GemX makes it */
noblock:
	movb	$0, slot_try
	movl	$2048, esp_lba
	jmp	found

/* the FAT16's places from its boot sector */
fat_init:
	movl	$SECBUF, rd_dest
	movl	esp_lba, %eax
	shll	$9, %eax
	movl	%eax, rd_off
	movl	$512, rd_len
	call	read_bytes
	cmpw	$512, SECBUF + 11	/* 512-byte sectors */
	jne	noesp
	movzbl	SECBUF + 13, %eax	/* sectors a cluster */
	movl	%eax, spc
	shll	$9, %eax
	movl	%eax, clusbytes
	movzwl	SECBUF + 14, %eax	/* reserved */
	addl	esp_lba, %eax
	movl	%eax, fat_lba
	movzbl	SECBUF + 16, %ecx	/* FATs */
	movzwl	SECBUF + 22, %edx	/* each's sectors */
	imull	%edx, %ecx
	addl	%ecx, %eax
	movl	%eax, root_lba
	movzwl	SECBUF + 17, %ecx	/* the root's entries, 16 a sector */
	shrl	$4, %ecx
	movl	%ecx, root_secs
	addl	%ecx, %eax
	movl	%eax, data_lba
	movl	$0xffffffff, fat_cached
	ret
noesp:
	movw	$msg_esp, %si
	jmp	fail

/* slot_try's kernel: EAX its first cluster, ECX its size; CF none */
find_kernel:
	xorl	%eax, %eax		/* the root */
	movw	$name_efi, name_ptr
	call	find
	jc	9f
	movw	$name_gemx, name_ptr
	call	find
	jc	9f
	movw	$name_ka, name_ptr
	cmpb	$0, slot_try
	je	1f
	movw	$name_kb, name_ptr
1:	call	find
9:	ret

/* name_ptr's entry in the folder at cluster EAX (0 the root): EAX its cluster, ECX its size; CF none */
find:
	testl	%eax, %eax
	jnz	2f
	movl	root_lba, %eax
	movl	root_secs, %ecx
	call	scan
	ret
2:	movl	%eax, f_dir
	call	cluster_off
	shrl	$9, %eax
	movl	spc, %ecx
	call	scan
	jnc	3f
	cmpw	$0, %bx			/* the folder's end: none */
	je	4f
	movl	f_dir, %eax
	call	fat_next
	cmpl	$0xfff7, %eax
	jb	2b
4:	stc
3:	ret

/* ECX sectors from sector EAX for name_ptr: EAX cluster, ECX size; CF none (BX 0 at the folder's end) */
scan:
	movl	%eax, f_sec
	movl	%ecx, f_nsec
1:	movl	f_sec, %eax
	shll	$9, %eax
	movl	%eax, rd_off
	movl	$SECBUF, rd_dest
	movl	$512, rd_len
	call	read_bytes
	movw	$SECBUF, %di
2:	movb	(%di), %al
	testb	%al, %al
	jz	8f			/* the end */
	cmpb	$0xe5, %al
	je	3f
	testb	$0x08, 11(%di)		/* a label, a long name's part */
	jnz	3f
	pushw	%di
	movw	name_ptr, %si
	movw	$11, %cx
	repe cmpsb
	popw	%di
	jne	3f
	movzwl	26(%di), %eax
	movl	28(%di), %ecx
	clc
	ret
3:	addw	$32, %di
	cmpw	$SECBUF + 512, %di
	jb	2b
	incl	f_sec
	decl	f_nsec
	jnz	1b
	movw	$1, %bx			/* not in these sectors */
	stc
	ret
8:	xorw	%bx, %bx
	stc
	ret

/* the byte offset of cluster EAX's data in the medium */
cluster_off:
	subl	$2, %eax
	imull	spc, %eax
	addl	data_lba, %eax
	shll	$9, %eax
	ret

/* the FAT's entry for cluster EAX, into EAX (one sector of the FAT kept) */
fat_next:
	pushl	%ecx
	pushl	%eax
	shrl	$8, %eax		/* 256 entries a sector */
	addl	fat_lba, %eax
	cmpl	fat_cached, %eax
	je	1f
	movl	%eax, fat_cached
	shll	$9, %eax
	movl	%eax, rd_off
	movl	$FATBUF, rd_dest
	movl	$512, rd_len
	call	read_bytes
1:	popl	%eax
	andl	$0xff, %eax
	movzwl	FATBUF(,%eax,2), %eax
	popl	%ecx
	ret

	.p2align 2
esp_lba:
	.long	0
fat_lba:
	.long	0
root_lba:
	.long	0
root_secs:
	.long	0
data_lba:
	.long	0
spc:	.long	0
clusbytes:
	.long	0
fat_cached:
	.long	0
f_dest:	.long	0
f_start:
	.long	0
f_cur:	.long	0
f_run:	.long	0
f_dir:	.long	0
f_sec:	.long	0
f_nsec:	.long	0
k_left:	.long	0
slot_try:
	.word	0
name_ptr:
	.word	0
name_efi:
	.ascii	"EFI        "
name_gemx:
	.ascii	"GEMX       "
name_ka:
	.ascii	"KERNELA EFI"
name_kb:
	.ascii	"KERNELB EFI"
msg_esp:
	.asciz	"GemX: the EFI partition is not FAT16 with 512-byte sectors. Press a key."
