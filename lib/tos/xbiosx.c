/* xbiosx.c - the BIOS's and XBIOS's calls beyond X3's, for a program recompiled for GemX (tos.hyp
 * coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * An ST, STE, TT or Falcon program's calls, natively: what has a meaning on GemX does it -- the YM2149
 * and the Falcon's DMA sound (xbsound.c), the MFP's timers (Xbtimer: POSIX timers whose thread calls the
 * program's routine, as the MFP's interrupt called it -- its sleeps not cut short, as an interrupt's were
 * not), the BIOS's etv_timer (50 Hz) and etv_term (at
 * the end) vectors, Supexec (the routine called: a program runs as a user's, but runs it), the NVRAM
 * (TT and Falcon: 50 bytes kept in ~/.config/gemx/NVRAM), Protobt's boot sector, the palettes and video
 * modes of the ST, STE, TT and Falcon (kept: the program's screen is GEM's, screen.c); the hardware GemX
 * has not -- floppies, ACSI, the MIDI port, the printer port, the blitter -- answers as a machine
 * without it would.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <time.h>
#include <unistd.h>

#include "tos.h"
#include "xbsound.h"

#define EDRVNR		(-2L)		/* drive not ready */

/* ---- the sound engine on the program's own memory ------------------------------------------------------ */

static uint8_t native_rb(uintptr_t a)
{
	return *(const volatile uint8_t *)a;
}

static void native_wl(uintptr_t a, int n, long v)
{
	((long *)a)[n] = v;
}

static const struct tos_xbmem native_mem = { native_rb, native_wl, 0 };

/* ---- the BIOS's vectors: Setexc ---------------------------------------------------------------------- */

static void *vectors[0x200];		/* exception vectors 0..255, the system's 0x100.. */
static timer_t etv_timer;
static int etv_timer_on;

static void etv_tick(union sigval sv)
{
	(void)sv;
	void (*f)(long) = (void (*)(long))vectors[0x100];
	if (f)
		f(20);				/* the milliseconds a tick, on its stack as TOS gives it */
}

static void etv_term_call(void)
{
	void (*f)(void) = (void (*)(void))vectors[0x102];
	if (f)
		f();
}

/* Setexc(vec, addr): the old; -1 asks.  0x100 etv_timer is called at 50 Hz, 0x102 etv_term when the
 * program ends; the rest are kept */
static long setexc(int vec, long addr)
{
	static int term_hooked;
	void *old;

	if (vec < 0 || vec >= 0x200)
		return EINVFN;
	old = vectors[vec];
	if (addr == -1)
		return (long)old;
	vectors[vec] = (void *)addr;
	if (vec == 0x102 && !term_hooked)
		term_hooked = !atexit(etv_term_call);
	if (vec == 0x100 && addr && !etv_timer_on) {
		struct sigevent se = { .sigev_notify = SIGEV_THREAD, .sigev_notify_function = etv_tick };
		struct itimerspec it = { { 0, 20000000 }, { 0, 20000000 } };
		if (!timer_create(CLOCK_MONOTONIC, &se, &etv_timer) && !timer_settime(etv_timer, 0, &it, NULL))
			etv_timer_on = 1;
	}
	return (long)old;
}

/* ---- the MFP's timers: Xbtimer(timer, control, data, vector) ------------------------------------------- */

static timer_t mfp_timer[4];
static int mfp_on[4];
static void (*mfp_vec[4])(void);

static void mfp_tick(union sigval sv)
{
	int t = sv.sival_int;
	if (t >= 0 && t < 4 && mfp_vec[t])
		mfp_vec[t]();
}

/* the MFP's clock 2.4576 MHz, divided by the prescale (control: 1-7 delay mode) and data */
static long xbtimer(int t, int ctrl, int data, long vec)
{
	static const int prescale[8] = { 0, 4, 10, 16, 50, 64, 100, 200 };

	if (t < 0 || t > 3)
		return EINVFN;
	if (mfp_on[t]) {
		timer_delete(mfp_timer[t]);
		mfp_on[t] = 0;
	}
	mfp_vec[t] = (void (*)(void))vec;
	ctrl &= 7;
	if (!ctrl || !vec)
		return 0;			/* stopped */
	long long ns = (long long)prescale[ctrl] * (data & 0xff ? data & 0xff : 256) * 1000000000LL / 2457600;	/* (32-bit long: overflows) */
	struct sigevent se = { .sigev_notify = SIGEV_THREAD, .sigev_notify_function = mfp_tick,
			       .sigev_value.sival_int = t };
	struct itimerspec it = { { ns / 1000000000L, ns % 1000000000L }, { ns / 1000000000L, ns % 1000000000L } };
	if (timer_create(CLOCK_MONOTONIC, &se, &mfp_timer[t]))
		return tos_err(errno);
	if (timer_settime(mfp_timer[t], 0, &it, NULL)) {
		timer_delete(mfp_timer[t]);
		return tos_err(errno);
	}
	mfp_on[t] = 1;
	return 0;
}

/* ---- video: the palettes and modes, kept -------------------------------------------------------------- */

static struct {
	uint16_t	st_pal[16];		/* Setpalette, Setcolor: 0x0RGB (STE's 4 bits a gun) */
	uint16_t	tt_pal[256];		/* EsetPalette, EsetColor */
	uint32_t	falcon_pal[256];	/* VsetRGB: 0x00RRGGBB */
	int		shift, bank, gray, smear;
	int		vmode, sync;
	long		and_mask, or_mask, overlay;
	int		init;
} V;

static void video_init(void)
{
	static const uint16_t st_default[16] = {
		0x777, 0x700, 0x070, 0x770, 0x007, 0x707, 0x077, 0x555,
		0x333, 0x733, 0x373, 0x773, 0x337, 0x737, 0x377, 0x000,
	};
	if (V.init)
		return;
	V.init = 1;
	memcpy(V.st_pal, st_default, sizeof(st_default));
	for (int i = 0; i < 16; i++) {
		V.tt_pal[i] = (uint16_t)(st_default[i] << 1 & 0xeee);
		unsigned c = st_default[i];
		V.falcon_pal[i] = ((c >> 8 & 7) * 255 / 7) << 16 | ((c >> 4 & 7) * 255 / 7) << 8 | (c & 7) * 255 / 7;
	}
	V.vmode = 0x003a;			/* VGA, 640 x 480, 16 colours (Falcon's default) */
	V.and_mask = 0xffff;
}

/* an ST colour index's colour, 0x00RRGGBB: the palette Setpalette and Setcolor keep (STE's four bits a gun,
 * the lowest bit its bit 3), for Line-A (linea.c) */
unsigned tos_st_rgb(int i)
{
	video_init();
	unsigned c = V.st_pal[i & 15], rgb = 0;
	for (int g = 0; g < 3; g++) {
		unsigned v = c >> (8 - 4 * g) & 15;
		v = (v & 7) << 1 | (v >> 3 & 1);
		rgb = rgb << 8 | v * 17;
	}
	return rgb;
}

/* VgetSize(mode): a screen's bytes in a Falcon mode */
static long vgetsize(int mode)
{
	static const int bpp[5] = { 1, 2, 4, 8, 16 };
	int w = (mode & 8) ? 640 : 320, h = (mode & 0x10) ? 480 : 400;	/* VGA's rows; TV's 200 doubled */

	if (!(mode & 0x10) && !(mode & 0x100))
		h = 200;
	if (mode & 0x10 && (mode & 0x100))
		h = 240;			/* VGA's line doubling */
	if (mode & 0x40)
		w = w * 6 / 5, h = h * 6 / 5;	/* overscan */
	int depth = mode & 7;
	return (long)w * h * bpp[depth > 4 ? 4 : depth] / 8;
}

/* ---- the NVRAM: 50 bytes and their checksum (TT, Falcon) ---------------------------------------------- */

static int nvram_path(char *p, size_t n)
{
	const char *home = getenv("HOME");
	if (!home)
		return -1;
	snprintf(p, n, "%s/.config/gemx", home);
	mkdir(p, 0700);
	snprintf(p, n, "%s/.config/gemx/NVRAM", home);
	return 0;
}

/* NVMaccess(op, start, count, buf): 0 read, 1 write, 2 cleared */
static long nvmaccess(int op, int start, int count, long ubuf)
{
	uint8_t nv[50] = { 0 };
	char path[512];
	int fd;

	if (nvram_path(path, sizeof(path)))
		return EERROR;
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0) {
		if (read(fd, nv, sizeof(nv)) < 0)
			memset(nv, 0, sizeof(nv));
		close(fd);
	}
	if (op == 2) {
		memset(nv, 0, sizeof(nv));
	} else {
		if (start < 0 || count < 0 || start + count > 50)
			return -5;		/* EBADRQ */
		if (op == 0)
			return tos_copyout(ubuf, nv + start, (size_t)count) ? EIMBA : 0;
		if (op != 1)
			return EINVFN;
		if (tos_copyin(nv + start, ubuf, (size_t)count))
			return EIMBA;
	}
	if ((fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600)) < 0)
		return tos_err(errno);
	ssize_t w = write(fd, nv, sizeof(nv));
	close(fd);
	return w == (ssize_t)sizeof(nv) ? 0 : EERROR;
}

/* ---- Protobt(buf, serial, type, exec): a floppy's boot sector ----------------------------------------- */

static long protobt(long ubuf, long serial, int type, int exec)
{
	/* the BPB's of the four formats: sectors a track, sides, sectors in all (TOS's table) */
	static const struct { uint16_t spt, sides, nsects; } f[4] = {
		{ 9, 1, 360 }, { 9, 2, 720 }, { 9, 1, 360 }, { 9, 2, 720 },
	};
	uint8_t b[512];
	uint16_t sum = 0;

	if (tos_copyin(b, ubuf, sizeof(b)))
		return EIMBA;
	if (serial >= 0) {
		long s = serial >= 0x01000000L ? (long)(time(NULL) * 2654435761u) & 0xffffff : serial;
		b[8] = (uint8_t)s, b[9] = (uint8_t)(s >> 8), b[10] = (uint8_t)(s >> 16);
	}
	if (type >= 0 && type <= 3) {		/* the BPB, little-endian as the boot sector keeps it */
		b[11] = 0x00, b[12] = 0x02;	/* 512 bytes a sector */
		b[13] = 2;			/* sectors a cluster */
		b[14] = 1, b[15] = 0;		/* reserved */
		b[16] = 2;			/* FATs */
		b[17] = 112, b[18] = 0;		/* root entries */
		b[19] = (uint8_t)f[type].nsects, b[20] = (uint8_t)(f[type].nsects >> 8);
		b[21] = 0xf9 - (f[type].sides == 1);
		b[22] = 5, b[23] = 0;		/* sectors a FAT */
		b[24] = (uint8_t)f[type].spt, b[25] = 0;
		b[26] = (uint8_t)f[type].sides, b[27] = 0;
		b[28] = b[29] = 0;
	}
	if (exec >= 0) {			/* the big-endian words summing to 0x1234 (executable) or not */
		b[510] = b[511] = 0;
		for (int i = 0; i < 510; i += 2)
			sum = (uint16_t)(sum + (b[i] << 8 | b[i + 1]));
		sum = (uint16_t)((exec ? 0x1234 : 0x1235) - sum);
		b[510] = (uint8_t)(sum >> 8), b[511] = (uint8_t)sum;
	}
	return tos_copyout(ubuf, b, sizeof(b)) ? EIMBA : 0;
}

/* ---- the calls ----------------------------------------------------------------------------------------- */

/* the BIOS's beyond bios.c's: Getmpb, Rwabs, Setexc */
long tos_biosx(const long *a)
{
	switch (a[0]) {
	case 0: {			/* Getmpb(mpb): one free block, the memory a program may still have */
		static struct md { struct md *next; long start, length; void *owner; } free_md;
		struct { struct md *mfl, *mal, *rover; } mpb;
		struct sysinfo si;
		sysinfo(&si);
		free_md.length = (long)(si.freeram * si.mem_unit);
		mpb.mfl = mpb.rover = &free_md, mpb.mal = NULL;
		return tos_copyout(a[1], &mpb, sizeof(mpb)) ? EIMBA : 0;
	}
	case 4:				/* Rwabs(rw, buf, n, sector, dev): no BIOS disks */
		return EDRVNR;
	case 5:				/* Setexc(vec, addr) */
		return setexc((short)a[1], a[2]);
	}
	return EINVFN;
}

/* the XBIOS's beyond bios.c's */
long tos_xbiosx(const long *a)
{
	video_init();
	switch (a[0]) {
	case 0:				/* Initmouse(type, param, vector): the mouse is GEM's */
		return 0;
	case 1:				/* Ssbrk(n): memory from the top, the program's */
		return (long)malloc((size_t)(a[1] > 0 ? a[1] : 1));
	case 6: {			/* Setpalette(pal): sixteen words */
		if (a[1] && tos_copyin(V.st_pal, a[1], sizeof(V.st_pal)))
			return EIMBA;
		return 0;
	}
	case 7: {			/* Setcolor(n, c): the old; c -1 asks */
		int n = (short)a[1] & 15, old = V.st_pal[n];
		if ((short)a[2] >= 0)
			V.st_pal[n] = (uint16_t)(a[2] & 0xfff);
		return old;
	}
	case 8: case 9: case 10: case 19:	/* Floprd, Flopwr, Flopfmt, Flopver: no floppy drive */
		return EDRVNR;
	case 11:			/* Dbmsg(rsrvd, num, arg): a debugger's message, on the error output */
		fprintf(stderr, "Dbmsg %ld: %lx\n", (long)(short)a[2], (unsigned long)a[3]);
		return 0;
	case 12:			/* Midiws(n, buf): no MIDI port */
	case 25:			/* Ikbdws(n, buf): the keyboard is GEM's */
	case 13:			/* Mfpint(n, vector) */
	case 26: case 27:		/* Jdisint, Jenabint */
	case 20:			/* Scrdmp */
	case 36:			/* Prtblk */
	case 39:			/* Puntaes */
	case 47:			/* Waketime(date, time) */
	case 150:			/* VsetMask(and, or, overlay): kept */
		if (a[0] == 150)
			V.and_mask = (short)a[1], V.or_mask = (short)a[2], V.overlay = (short)a[3];
		return 0;
	case 14: {			/* Iorec(dev): an empty buffer's record */
		static struct { void *buf; short size, head, tail, low, high; } io[3];
		static char b[3][256];
		int d = (short)a[1];
		if (d < 0 || d > 2)
			return 0;
		io[d].buf = b[d], io[d].size = 256, io[d].low = 64, io[d].high = 192;
		return (long)&io[d];
	}
	case 15:			/* Rsconf(baud, ctrl, ucr, rsr, tsr, scr): the old UCR, RSR, TSR, SCR */
		return 0x88010100L;
	case 18:			/* Protobt(buf, serial, type, exec) */
		return protobt(a[1], a[2], (short)a[3], (short)a[4]);
	case 28: case 29: case 30: case 32:	/* the YM2149 */
	case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86:
	case 0x87: case 0x88: case 0x89: case 0x8a: case 0x8b: case 0x8c: case 0x8d:
		return tos_xbsound(a, &native_mem);
	case 31:			/* Xbtimer(timer, control, data, vector) */
		return xbtimer((short)a[1], (short)a[2], (short)a[3], a[4]);
	case 33: {			/* Setprt(config): the old; -1 asks */
		static int prt;
		int old = prt;
		if ((short)a[1] != -1)
			prt = (short)a[1];
		return old;
	}
	case 34: {			/* Kbdvbase: the keyboard's vectors, the program's to set */
		static void *kv[9];
		return (long)kv;
	}
	case 38: {			/* Supexec(func): called, as a user's */
		long (*f)(void) = (long (*)(void))a[1];
		return f ? f() : 0;
	}
	case 41:			/* Floprate(dev, rate): no floppy, its rate 3 ms */
		return 3;
	case 42: case 43:		/* DMAread, DMAwrite: no ACSI or SCSI devices */
		return -15;		/* EUNDEV */
	case 44: {			/* Bconmap(dev): -1 the AUX device (6), -2 the table */
		static struct { void *maptab; short maptabsize; } bm = { NULL, 1 };
		if ((short)a[1] == -1)
			return 6;
		if ((short)a[1] == -2)
			return (long)&bm;
		return (short)a[1] == 6 ? 6 : 0;
	}
	case 46:			/* NVMaccess(op, start, count, buf) */
		return nvmaccess((short)a[1], (short)a[2], (short)a[3], a[4]);
	case 64:			/* Blitmode(mode): no blitter */
		return 0;
	case 80: {			/* EsetShift(mode): the TT's video mode */
		int old = V.shift;
		V.shift = (short)a[1];
		return old;
	}
	case 81:			/* EgetShift */
		return V.shift;
	case 82: {			/* EsetBank(bank): -1 asks */
		int old = V.bank;
		if ((short)a[1] >= 0)
			V.bank = (short)a[1] & 15;
		return old;
	}
	case 83: {			/* EsetColor(n, c): -1 asks */
		int n = (short)a[1] & 255, old = V.tt_pal[n];
		if ((short)a[2] >= 0)
			V.tt_pal[n] = (uint16_t)(a[2] & 0xfff);
		return old;
	}
	case 84:			/* EsetPalette(first, n, pal) */
	case 85: {			/* EgetPalette(first, n, pal) */
		int first = (short)a[1], n = (short)a[2];
		if (first < 0 || n < 0 || first + n > 256)
			return ERANGE_TOS;
		if (a[0] == 84)
			return tos_copyin(V.tt_pal + first, a[3], sizeof(uint16_t) * (size_t)n) ? EIMBA : 0;
		return tos_copyout(a[3], V.tt_pal + first, sizeof(uint16_t) * (size_t)n) ? EIMBA : 0;
	}
	case 86: {			/* EsetGray(on): -1 asks */
		int old = V.gray;
		if ((short)a[1] >= 0)
			V.gray = (short)a[1] != 0;
		return old;
	}
	case 87: {			/* EsetSmear(on): -1 asks */
		int old = V.smear;
		if ((short)a[1] >= 0)
			V.smear = (short)a[1] != 0;
		return old;
	}
	case 88: {			/* VsetMode(mode): the Falcon's; -1 asks */
		int old = V.vmode;
		if ((short)a[1] != -1)
			V.vmode = (short)a[1];
		return old;
	}
	case 89:			/* mon_type: a VGA monitor */
		return 2;
	case 90:			/* VsetSync(external) */
		V.sync = (short)a[1];
		return 0;
	case 91:			/* VgetSize(mode) */
		return vgetsize((short)a[1]);
	case 92:			/* VsetVars(...): the VDI's own; nothing to set */
		return 0;
	case 93:			/* VsetRGB(first, n, rgb) */
	case 94: {			/* VgetRGB(first, n, rgb) */
		int first = (short)a[1], n = (short)a[2];
		if (first < 0 || n < 0 || first + n > 256)
			return ERANGE_TOS;
		long rgb[256];		/* the program's longs (C's: a recompiled source's arrays) */
		if (a[0] == 93) {
			if (tos_copyin(rgb, a[3], sizeof(long) * (size_t)n))
				return EIMBA;
			for (int i = 0; i < n; i++)
				V.falcon_pal[first + i] = (uint32_t)rgb[i] & 0xffffff;
			return 0;
		}
		for (int i = 0; i < n; i++)
			rgb[i] = V.falcon_pal[first + i];
		return tos_copyout(a[3], rgb, sizeof(long) * (size_t)n) ? EIMBA : 0;
	}
	case 96: case 97: case 98: case 99: case 100: case 101: case 102: case 103:	/* the DSP (dsp.c) */
	case 104: case 105: case 106: case 107: case 108: case 109: case 110: case 111:
	case 112: case 113: case 114: case 115: case 116: case 117: case 118: case 119:
	case 120: case 121: case 122: case 123: case 124: case 125: case 126: case 127:
		return tos_dsp(a);
	case 95:			/* ValidMode / VcheckMode(mode): the mode, made one the monitor shows */
		return (short)a[1] | 0x10;	/* VGA */
	}
	return EINVFN;
}
