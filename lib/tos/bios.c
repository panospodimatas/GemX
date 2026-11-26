/* bios.c - the BIOS and the XBIOS, the cookie jar and Ssystem (X3; the NetBSD edition's sys/tos/tos_bios.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The BIOS's character devices: 2 the console and 5 its raw output (console.c), 1 AUX (handle 2, as
 * FreeMiNT's; AUX: names the serial port); the printer (0) and MIDI (3) have no device (PRN:
 * comes with printing, X9).  One drive (Drvmap 1), the tick, Random, the IKBD clock, the
 * keyboard's tables (Keytbl: the layout in force, copied into the program's memory).  Setexc's
 * vectors and Supexec's routine are the program's own (xbiosx.c: no supervisor code for programs);
 * the disk calls are refused.  The live
 * keyboard (Kbshift's state) and the screen are GEM's (X5: the screen shim over GEM's screen).
 *
 * The cookie jar is the bare-metal edition's for a machine with no ST hardware: _CPU and _FPU 0, _MCH and _VDO
 * 0xffffffff, _SND 0, _AKP (the country and keyboard), _IDT (the date and time format).
 * Ssystem (FreeMiNT's) reads any cookie and sets _AKP and _IDT, the two the system acts on: those
 * two are the session's, in the global region's header (global.c), so a layout one program puts in
 * force is GEM.PRG's; the rest of the jar is fixed.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <time.h>

#include "tos.h"
#include "kbd.h"
#include "keyb_us.h"

/* ---- the cookie jar ------------------------------------------------------------------------------- */

#define COOKIE(a, b, c, d)	((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (d))
#define C_AKP	COOKIE('_', 'A', 'K', 'P')
#define C_IDT	COOKIE('_', 'I', 'D', 'T')

static struct {
	uint32_t tag;
	long value;
} tos_jar[] = {
	{ COOKIE('_', 'C', 'P', 'U'), 0 },		/* no 68000 */
	{ COOKIE('_', 'F', 'P', 'U'), 0 },
	{ COOKIE('_', 'M', 'C', 'H'), (long)0xffffffffUL },	/* no ST-compatible hardware: TOS's 0xFFFFFFFF on every width */
	{ COOKIE('_', 'V', 'D', 'O'), (long)0xffffffffUL },
	{ COOKIE('_', 'S', 'N', 'D'), 0 },
	{ C_AKP, 0 },					/* USA, the US keyboard */
	{ C_IDT, 0x122d },				/* 24 hours, year-month-day, '-' */
};

const struct keytbl *tos_keytbl = &keytbl_us;

int tos_global_cookie(int which, long *v);
int tos_global_setcookie(int which, long v);

static bool tos_cookie(uint32_t tag, long *v)
{
	if ((tag == C_AKP || tag == C_IDT) && tos_global_cookie(tag == C_IDT, v))
		return true;			/* the session's */
	for (size_t i = 0; i < sizeof(tos_jar) / sizeof(tos_jar[0]); i++)
		if (tos_jar[i].tag == tag) {
			*v = tos_jar[i].value;
			return true;
		}
	return false;
}

/* MiNTLib's Getcookie (<mint/cookie.h>; CF-Lib's, WinDom's, FlyDials'): C_FOUND (0) or C_NOTFOUND (-1) */
int Getcookie(long cookie, long *p_value)
{
	long v;

	if (!tos_cookie((uint32_t)cookie, &v))
		return -1;
	if (p_value)
		*p_value = v;
	return 0;
}

/* Ssystem(mode, arg1, arg2), FreeMiNT's */
long tos_ssystem(const long *a)
{
	long mode = (short)a[1], v;
	uint32_t tag = (uint32_t)a[2];

	switch (mode) {
	case -1:			/* S_INQUIRE: it is there */
		return 0;
	case 0:				/* S_OSNAME */
		return COOKIE('G', 'E', 'M', 'X');
	case 8:				/* S_GETCOOKIE(tag, where): into *where, or the answer */
		if (!tos_cookie(tag, &v))
			return EERROR;
		if (a[3] == 0)
			return v;
		return tos_copyout(a[3], &v, sizeof(v)) ? EIMBA : 0;
	case 9:				/* S_SETCOOKIE(tag, value): _AKP and _IDT */
		if (tag != C_AKP && tag != C_IDT)
			return EACCDN;
		if (tos_global_setcookie(tag == C_IDT, a[3]))
			return 0;		/* the session's */
		for (size_t i = 0; i < sizeof(tos_jar) / sizeof(tos_jar[0]); i++)
			if (tos_jar[i].tag == tag)
				tos_jar[i].value = a[3];
		return 0;
	case 100:			/* S_CLOCKUTC: TOS's clock is local time */
		return 0;
	}
	return EINVFN;
}

/* ---- Keytbl: the layout's tables in the program's memory -------------------------------------------- */

struct tos_keytab {			/* TOS's KEYTAB: three pointers (the machine's size), then the tables */
	UBYTE *unshift, *shift, *caps;
	UBYTE t[3][128];
};

static long tos_keytab(void)
{
	struct tos_keytab *k;

	pthread_mutex_lock(&TP->tp_lock);
	if (TP->tp_keytbl == 0) {
		void *addr = mmap(NULL, sizeof(*k), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

		if (addr != MAP_FAILED)
			TP->tp_keytbl = (uintptr_t)addr;
	}
	k = (struct tos_keytab *)TP->tp_keytbl;
	pthread_mutex_unlock(&TP->tp_lock);
	if (!k)
		return 0;
	k->unshift = k->t[0];
	k->shift = k->t[1];
	k->caps = k->t[2];
	memcpy(k->t[0], tos_keytbl->norm, 128);
	memcpy(k->t[1], tos_keytbl->shft, 128);
	memcpy(k->t[2], tos_keytbl->caps, 128);
	return (long)k;
}

/* ---- the calls ------------------------------------------------------------------------------------------ */

long tos_bios(const long *a)
{
	switch (a[0]) {
	case 1:				/* Bconstat(dev) */
	case 2:				/* Bconin(dev) */
	case 8:				/* Bcostat(dev) */
		return tos_conbios((int)a[0], (short)a[1], 0);
	case 3:				/* Bconout(dev, c) */
		return tos_conbios(3, (short)a[1], (short)a[2]);
	case 6:				/* Tickcal: milliseconds a tick */
		return 20;
	case 7:				/* Getbpb: no BIOS disks */
		return 0;
	case 9:				/* Mediach */
		return 0;
	case 10:			/* Drvmap: one drive, A: */
		return 1;
	case 11:			/* Kbshift(mode): the live keyboard's state is GEM's (X5) */
		return 0;
	}
	return tos_biosx(a);		/* Getmpb, Rwabs, Setexc (xbiosx.c) */
}

long tos_xbios(const long *a)
{
	uint16_t time16, date16;
	uint32_t rnd;

	switch (a[0]) {
	case 2:				/* Physbase, Logbase, Vsetscreen: GEM's screen (screen.c) */
	case 3:
	case 5:
		return tos_xbios_screen(a);
	case 4:				/* Getrez: a text console, ST high */
		return 2;
	case 16:			/* Keytbl(unshift, shift, caps): the layout in force; new ones
					 * not taken (a layout is chosen with _AKP) */
		return tos_keytab();
	case 17:			/* Random: 24 bits */
		if (getrandom(&rnd, sizeof(rnd), 0) != sizeof(rnd))
			rnd = (uint32_t)time(NULL) * 2654435761u;
		return rnd & 0xffffff;
	case 21:			/* Cursconf(f, r) */
	case 24:			/* Bioskeys: the tables are the layout's already */
	case 35:			/* Kbrate(i, r) */
		return 0;
	case 23:			/* Gettime: the IKBD clock, DOS's date and time in one long */
		tos_dostime(time(NULL), &time16, &date16);
		return (long)date16 << 16 | time16;
	case 22:			/* Settime(datetime) */
		return tos_settime(tos_unixtime(a[1] & 0xffff, (a[1] >> 16) & 0xffff));
	case 37:			/* Vsync */
		return 0;
	}
	return tos_xbiosx(a);		/* the rest (xbiosx.c) */
}
