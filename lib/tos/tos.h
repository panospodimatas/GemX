/* tos.h - GemX's TOS layer in user space: libtos's own parts (X3; the NetBSD edition's sys/tos/tos.h moved
 * out of the kernel, plan section 5, D6)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEMDOS, the BIOS and the XBIOS are answered inside each program, by libtos, on top of Linux's
 * own calls: __gemdos, __bios and __xbios (osbind.h's three entry points) are C functions here.
 * The NetBSD edition's kernel code is the specification and stays recognisable: the program's state is
 * libtos's (one per process, under a lock; fork copies it with the memory, exec starts afresh),
 * and the program's memory is reached through tos_copyin/tos_copyout (process_vm_readv/writev
 * on the process itself), so a bad address is EIMBA, as the kernel's copyin made it, not a
 * crash.  Linux decides every permission: the calls are the program's own.
 *
 * The answer is a long, TOS's: a negative code for an error (TOS's numbers where TOS has one,
 * FreeMiNT's for the rest).
 */
#ifndef GEMX_TOS_H
#define GEMX_TOS_H

#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>

/* ---- TOS's error codes (EmuTOS's names; FreeMiNT's for those TOS lacks) ---- */
#define E_OK		0L
#define EERROR		(-1L)		/* a general error */
#define EWRPRO		(-13L)		/* write-protected: a read-only volume */
#define EUNDEV		(-15L)		/* no such device */
#define EINVFN		(-32L)		/* no such function, or refused */
#define EFILNF		(-33L)		/* file not found */
#define EPTHNF		(-34L)		/* path not found */
#define ENHNDL		(-35L)		/* no handles left */
#define EACCDN		(-36L)		/* access denied (and: it exists, not empty) */
#define EIHNDL		(-37L)		/* invalid handle */
#define ENSMEM		(-39L)		/* not enough memory */
#define EIMBA		(-40L)		/* invalid memory block address */
#define EDRIVE		(-46L)		/* invalid drive */
#define ENSAME		(-48L)		/* not the same volume (rename) */
#define ENMFIL		(-49L)		/* no more files */
#define ERANGE_TOS	(-64L)		/* a value out of range */
#define EINTRN		(-65L)		/* internal error */
#define EPLFMT		(-66L)		/* not a program */
#define EGSBF		(-67L)		/* a memory block cannot grow */

/* ---- the DTA and the file attributes ---- */
#define FA_RDONLY	0x01
#define FA_HIDDEN	0x02
#define FA_SYSTEM	0x04
#define FA_LABEL	0x08
#define FA_DIR		0x10
#define FA_CHANGED	0x20

/* the bare-metal edition's 64-bit DTA: 32 bytes, then the name in UTF-8, 95 bytes at most */
#define DTA_NAME	96
struct tos_dta {
	uint8_t		d_reserved[23];
	uint8_t		d_attrib;
	uint16_t	d_time;
	uint16_t	d_date;
	uint32_t	d_length;
	char		d_name[DTA_NAME];
} __attribute__((packed));

/* ---- the ST address model (D17; X3c): global memory at the same address in every process ---- */
#define TOS_ST_TOP	0x80000000UL	/* an ST-mode process's top: 2 GB (all of 32-bit ARM's, VMSPLIT_2G) */
#if UINTPTR_MAX > 0xffffffffu
#define TOS_GLOBAL	0x70000000UL	/* global memory, the session's */
#define TOS_GLOBAL_SIZE	0x10000000UL	/* 256 MB */
#else				/* 32-bit ARM (X18): below the PIE program (~0x55000000) and the libraries */
#define TOS_GLOBAL	0x40000000UL
#define TOS_GLOBAL_SIZE	0x08000000UL	/* 128 MB: a sixteenth of the 2 GB */
#endif
#define TOS_ST_LOW	0x01		/* the ST note's flags: below 2 GB */
#define TOS_ST_GLOBAL	0x02		/* plain Malloc from global memory */

/* ---- the process's TOS state ---- */
#define TOS_NSEARCH	8		/* Fsfirst's searches kept at once */

struct tos_search {
	uintptr_t	s_dta;		/* the DTA it was started with; 0 free */
	char		s_dir[PATH_MAX];	/* its folder, resolved */
	char		s_pat[NAME_MAX + 1];	/* the name or pattern */
	long		s_off;		/* where the next entry is (telldir's) */
	int		s_attr;		/* Fsfirst's attribute mask */
	bool		s_done;		/* found the one name it asked for */
	unsigned	s_used;		/* for reuse: the oldest goes first */
};

struct tos_block {			/* a Malloc'd block */
	uintptr_t	b_addr;
	size_t		b_len;		/* mapped (pages) */
	size_t		b_size;		/* asked for, after Mshrink */
};

struct tos_proc {
	pthread_mutex_t	tp_lock;
	uintptr_t	tp_dta;		/* Fsetdta's */
	struct tos_search tp_search[TOS_NSEARCH];
	unsigned	tp_tick;
	struct tos_block *tp_blocks;
	unsigned	tp_nblocks, tp_nalloc;
	uint8_t		tp_conin[16];	/* keys read from the terminal, not yet taken */
	unsigned	tp_nconin;
	uint8_t		tp_vt52[4];	/* a VT52 sequence written in parts */
	unsigned	tp_nvt52;
	uintptr_t	tp_keytbl;	/* Keytbl's block, once asked for */
	bool		tp_global;	/* global memory is mapped in it (X3c) */
	uint32_t	tp_stflags;	/* an ST-mode program's note flags (X3b) */
};

extern struct tos_proc tos_state;
#define TP		(&tos_state)

/* main.c */
long	tos_err(int);
int	tos_copyin(void *, long, size_t);
int	tos_copyout(long, const void *, size_t);
int	tos_copyinstr(long, char *, size_t, size_t *);
bool	tos_mapped(long);
long	tos_init_ctl(const char *, char *, size_t);

/* path.c: the path rules (plan section 5, D27) */
#define TOS_EXISTS	0		/* the last name must be there */
#define TOS_CREATE	1		/* it may be new; if it is there in another case, that one */
#define TOS_NEW		2		/* it must not be there in any case */
long	tos_path(long, int, char *);
long	tos_pathname(long, char *);
long	tos_resolve(char *, int);
int	tos_lookup(const char *, struct stat *, bool);
int	tos_dir_each(const char *, long *, int (*)(void *, const char *, size_t), void *);
bool	tos_name_eq(const char *, size_t, const char *, size_t);
bool	tos_glob(const char *, const char *, size_t);

/* time.c */
void	tos_dostime(time_t, uint16_t *, uint16_t *);
time_t	tos_unixtime(uint16_t, uint16_t);
long	tos_settime(time_t);

/* each part's GEMDOS calls; EINVFN when the function is not theirs */
long	tos_gemdos(const long *);
long	tos_bios(const long *);
long	tos_xbios(const long *);
long	tos_xbios_screen(const long *);	/* screen.c: Physbase, Logbase, Vsetscreen */
long	tos_file(const long *);
long	tos_mem(const long *);
long	tos_procs(const long *);
long	tos_con(const long *);
long	tos_conbios(int, int, int);
long	tos_clock(const long *);
long	tos_ssystem(const long *);
int	tos_signal(int);		/* proc.c: FreeMiNT's (BSD's) signal number as Linux's, -1 none */
int	tos_mintsig(int);		/* mint.c: Linux's as FreeMiNT's, -1 none */
long	tos_mint(const long *);		/* mint.c: FreeMiNT's calls beyond X3's */
long	tos_biosx(const long *);	/* xbiosx.c: the BIOS's beyond bios.c's */
long	tos_xbiosx(const long *);	/* xbiosx.c: the XBIOS's beyond bios.c's */
long	tos_dsp(const long *);		/* dsp.c: the Falcon's DSP56001, XBIOS 96-127 */
unsigned tos_st_rgb(int);		/* xbiosx.c: an ST colour index as 0x00RRGGBB */
int	tos_screen(void **, unsigned *, unsigned *, unsigned *, size_t *);	/* screen.c: GEM's, direct */

#endif
