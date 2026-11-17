/* dsp.c - the Falcon's DSP56001 for a program recompiled for Gem-X: XBIOS 96-127 (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The DSP is emulated: Hatari's DSP56001 core (third_party/hatari-dsp, GPL-2.0-or-later), libdsp56k.so.0,
 * loaded the first time a program asks for it (dlopen), so a program that never does doesn't carry it.
 * The calls talk to it through its host port as Falcon TOS's did -- a word is three bytes, the high one
 * first; written to TXH, TXM, TXL when TXDE says the port is free, read from RXH, RXM, RXL when RXDF says
 * a word waits -- and the DSP runs while the program waits on it (its instructions stepped until the port
 * answers, or ten seconds of them).  A program is loaded straight into the DSP's memory (Dsp_ExecProg's
 * binary: blocks of a space, an address, a count and its words), then run from P:$40 (its first P block
 * if it has none there); Dsp_ExecBoot boots up to 512 words into P:0 as the hardware's bootstrap does.
 * Subroutines are programs of their own, run in the DSP when asked.  No DSP interrupts reach the
 * program: Dsp_SetVectors's routines are kept, the streams run to their end at once.
 */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "tos.h"

#define HOST_ICR	0
#define HOST_CVR	1
#define HOST_ISR	2
#define HOST_TXH	5
#define HOST_TXM	6
#define HOST_TXL	7
#define ISR_RXDF	0x01
#define ISR_TXDE	0x02
#define ISR_HF2		0x08
#define ISR_HF3		0x10
#define ICR_HF0		0x08
#define ICR_HF1		0x10
#define SPACE_X		0
#define SPACE_Y		1
#define SPACE_P		2
#define EXT_TOP		0x7fff			/* the Falcon's 32K words of external memory */

static struct {
	void		*lib;
	void		(*init)(void (*)(int));
	void		(*reset)(void);
	uint8_t		(*rd)(int);
	void		(*wr)(int, uint8_t);
	void		(*step)(void);
	uint32_t	(*peek)(int, uint16_t);
	void		(*poke)(int, uint16_t, uint32_t);
	uint8_t		*core;			/* dsp_core: running is its first int */
	int		ok, locked;
	short		ability, abilities;
	long		xres, yres;
	void		*rcv, *xmt;		/* Dsp_SetVectors's */
	struct { short ability; uint8_t *code; long size; } subr[8];
} D;

static void host_irq(int set)
{
	(void)set;
}

static int dsp_open(void)
{
	if (D.ok)
		return 1;
	if (!D.lib && !(D.lib = dlopen("libdsp56k.so.0", RTLD_NOW | RTLD_LOCAL)))
		return 0;
	D.init = (void (*)(void (*)(int)))dlsym(D.lib, "dsp_core_init");
	D.reset = (void (*)(void))dlsym(D.lib, "dsp_core_reset");
	D.rd = (uint8_t (*)(int))dlsym(D.lib, "dsp_core_read_host");
	D.wr = (void (*)(int, uint8_t))dlsym(D.lib, "dsp_core_write_host");
	D.step = (void (*)(void))dlsym(D.lib, "dsp56k_execute_instruction");
	D.peek = (uint32_t (*)(int, uint16_t))dlsym(D.lib, "dsp56k_peek");
	D.poke = (void (*)(int, uint16_t, uint32_t))dlsym(D.lib, "dsp56k_poke");
	D.core = (uint8_t *)dlsym(D.lib, "dsp_core");
	void (*cpu_init)(void) = (void (*)(void))dlsym(D.lib, "dsp56k_init_cpu");
	if (!D.init || !D.reset || !D.rd || !D.wr || !D.step || !D.peek || !D.poke || !D.core || !cpu_init)
		return 0;
	D.init(host_irq);
	cpu_init();
	D.reset();
	D.ok = 1;
	return 1;
}

static int running(void)
{
	return *(int *)D.core;
}

/* the DSP run until the port's ISR has bit, or ten seconds */
static int wait_isr(uint8_t bit)
{
	struct timespec t0, t;
	clock_gettime(CLOCK_MONOTONIC, &t0);
	for (long n = 0;; n++) {
		if (D.rd(HOST_ISR) & bit)
			return 1;
		if (!running())
			return 0;
		D.step();
		if ((n & 0xfffff) == 0xfffff) {
			clock_gettime(CLOCK_MONOTONIC, &t);
			if (t.tv_sec - t0.tv_sec > 10)
				return 0;
		}
	}
}

static int send_word(uint32_t w)
{
	if (!wait_isr(ISR_TXDE))
		return 0;
	D.wr(HOST_TXH, (uint8_t)(w >> 16));
	D.wr(HOST_TXM, (uint8_t)(w >> 8));
	D.wr(HOST_TXL, (uint8_t)w);
	return 1;
}

static int recv_word(uint32_t *w)
{
	if (!wait_isr(ISR_RXDF))
		return 0;
	*w = (uint32_t)D.rd(HOST_TXH) << 16 | (uint32_t)D.rd(HOST_TXM) << 8 | D.rd(HOST_TXL);
	return 1;
}

/* a block: kind 0 three bytes a word, 1 longs, 2 words (16 bits, sign-extended), 3 bytes */
static uint32_t word_at(const uint8_t *p, long i, int kind)
{
	switch (kind) {
	case 1: return (uint32_t)((const long *)p)[i] & 0xffffff;
	case 2: return (uint32_t)(int32_t)((const short *)p)[i] & 0xffffff;
	case 3: return p[i];
	default: return (uint32_t)p[3 * i] << 16 | (uint32_t)p[3 * i + 1] << 8 | p[3 * i + 2];
	}
}

static void word_put(uint8_t *p, long i, int kind, uint32_t w)
{
	switch (kind) {
	case 1: ((long *)p)[i] = (long)((int32_t)(w << 8) >> 8); break;
	case 2: ((short *)p)[i] = (short)w; break;
	case 3: p[i] = (uint8_t)w; break;
	default: p[3 * i] = (uint8_t)(w >> 16), p[3 * i + 1] = (uint8_t)(w >> 8), p[3 * i + 2] = (uint8_t)w;
	}
}

static long block(const void *in, long nin, void *out, long nout, int kind)
{
	if (!dsp_open())
		return -1;
	for (long i = 0; i < nin; i++)
		if (!send_word(word_at(in, i, kind)))
			return -1;
	for (long i = 0; i < nout; i++) {
		uint32_t w;
		if (!recv_word(&w))
			return -1;
		word_put(out, i, kind, w);
	}
	return 0;
}

/* a program in Dsp_LodToBinary's form into the DSP: blocks of space, address, count (three bytes each),
 * then the words; its start P:$40, else its first P block's */
static long exec_binary(const uint8_t *code, long size, short ability)
{
	long i = 0, start = -1;
	if (!dsp_open())
		return -1;
	D.reset();
	while (i + 3 <= size) {
		uint32_t space = word_at(code, i, 0), addr = word_at(code, i + 1, 0), n = word_at(code, i + 2, 0);
		i += 3;
		for (uint32_t k = 0; k < n && i < size; k++, i++)
			D.poke(space == 0 ? SPACE_P : space == 1 ? SPACE_X : SPACE_Y, (uint16_t)(addr + k), word_at(code, i, 0));
		if (space == 0 && (start < 0 || addr == 0x40))
			start = addr;
	}
	/* out of bootstrap, running from the start: the core's pc after its running flag */
	uint16_t *pc = (uint16_t *)(D.core + sizeof(int) + sizeof(uint16_t));
	*pc = (uint16_t)(start < 0 ? 0x40 : start);
	*(int *)D.core = 1;
	D.ability = ability;
	return 0;
}

/* a .LOD file (Motorola's text: _DATA P 0040 then hexadecimal words, _END) in Dsp_LodToBinary's form */
static long lod_to_binary(const char *path, uint8_t *out)
{
	FILE *f = fopen(path, "r");
	char line[512];
	long n = 0, head = -1;
	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f)) {
		char sp;
		unsigned addr;
		if (!strncmp(line, "_DATA", 5) && sscanf(line + 5, " %c %x", &sp, &addr) == 2) {
			head = n;			/* a block: its space, address, count (filled at its end) */
			word_put(out, n++, 0, sp == 'P' ? 0 : sp == 'X' ? 1 : 2);
			word_put(out, n++, 0, addr);
			word_put(out, n++, 0, 0);
			continue;
		}
		if (line[0] == '_') {
			head = -1;
			continue;
		}
		for (char *p = strtok(line, " \t\r\n"); p && head >= 0; p = strtok(NULL, " \t\r\n")) {
			word_put(out, n++, 0, (uint32_t)strtoul(p, NULL, 16));
			word_put(out, head + 2, 0, word_at(out, head + 2, 0) + 1);
		}
	}
	fclose(f);
	return n;
}

struct dspblock {			/* Dsp_MultBlocks's: its kind (0 longs, 1 words, 2 bytes), size, address */
	short	type;
	long	size;
	void	*addr;
};

long tos_dsp(const long *a)
{
	static const int kinds[3] = { 1, 2, 3 };
	switch (a[0]) {
	case 96:			/* Dsp_DoBlock(in, n, out, n) */
	case 97:			/* Dsp_BlkHandShake */
		return block((void *)a[1], a[2], (void *)a[3], a[4], 0);
	case 98:			/* Dsp_BlkUnpacked(in, n, out, n): longs */
		return block((void *)a[1], a[2], (void *)a[3], a[4], 1);
	case 99:			/* Dsp_InStream(in, blocksize, blocks, done) */
		if (block((void *)a[1], a[2] * a[3], NULL, 0, 0))
			return -1;
		if (a[4])
			*(long *)a[4] = a[3];
		return 0;
	case 100:			/* Dsp_OutStream(out, blocksize, blocks, done) */
		if (block(NULL, 0, (void *)a[1], a[2] * a[3], 0))
			return -1;
		if (a[4])
			*(long *)a[4] = a[3];
		return 0;
	case 101: {			/* Dsp_IOStream(in, out, insize, outsize; {blocks, done}) (<osbind.h>'s) */
		const long *x = (const long *)a[5];
		long blocks = x ? x[0] : 1;
		for (long k = 0; k < blocks; k++)
			if (block((uint8_t *)a[1] + 3 * a[3] * k, a[3], (uint8_t *)a[2] + 3 * a[4] * k, a[4], 0))
				return -1;
		if (x && x[1])
			*(long *)x[1] = blocks;
		return 0;
	}
	case 102:			/* Dsp_RemoveInterrupts(mask) */
		return 0;
	case 103:			/* Dsp_GetWordSize */
		return 3;
	case 104:			/* Dsp_Lock */
		if (D.locked)
			return -1;
		D.locked = 1;
		return 0;
	case 105:			/* Dsp_Unlock */
		D.locked = 0;
		return 0;
	case 106: {			/* Dsp_Available(xavail, yavail): the memory above what is reserved */
		long x = 0x3f00 - D.xres, y = 0x4000 - D.yres;
		if (a[1])
			*(long *)a[1] = x;
		if (a[2])
			*(long *)a[2] = y;
		return 0;
	}
	case 107:			/* Dsp_Reserve(x, y) */
		if (a[1] > 0x3f00 || a[2] > 0x4000)
			return -1;
		D.xres = a[1], D.yres = a[2];
		return 0;
	case 108: {			/* Dsp_LoadProg(file, ability, buffer) */
		char path[PATH_MAX];
		if (tos_path(a[1], TOS_EXISTS, path) < 0)
			return -1;
		long n = lod_to_binary(path, (uint8_t *)a[3]);
		return n < 0 ? -1 : exec_binary((uint8_t *)a[3], n, (short)a[2]);
	}
	case 109:			/* Dsp_ExecProg(code, size, ability) */
		return exec_binary((uint8_t *)a[1], a[2], (short)a[3]);
	case 110: {			/* Dsp_ExecBoot(code, size, ability): the bootstrap's 512 words, P:0 */
		if (!dsp_open())
			return -1;
		D.reset();
		D.ability = (short)a[3];
		for (long k = 0; k < 512; k++)
			if (!send_word(k < a[2] ? word_at((uint8_t *)a[1], k, 0) : 0))
				return -1;
		return 0;
	}
	case 111: {			/* Dsp_LodToBinary(file, code): its size in words */
		char path[PATH_MAX];
		if (tos_path(a[1], TOS_EXISTS, path) < 0)
			return -1;
		return lod_to_binary(path, (uint8_t *)a[2]);
	}
	case 112:			/* Dsp_TriggerHC(vector): a host command */
		if (!dsp_open())
			return -1;
		D.wr(HOST_CVR, (uint8_t)(0x80 | (a[1] & 0x1f)));
		for (int k = 0; k < 1000 && (D.rd(HOST_CVR) & 0x80); k++)
			D.step();
		return 0;
	case 113:			/* Dsp_RequestUniqueAbility */
		return ++D.abilities + 0x1000;
	case 114:			/* Dsp_GetProgAbility */
		return D.ability;
	case 115:			/* Dsp_FlushSubroutines */
		for (int k = 0; k < 8; k++)
			free(D.subr[k].code), D.subr[k].code = NULL;
		return 0;
	case 116:			/* Dsp_LoadSubroutine(code, size, ability): its handle */
		for (int k = 0; k < 8; k++)
			if (!D.subr[k].code) {
				D.subr[k].code = malloc((size_t)a[2] * 3);
				if (!D.subr[k].code)
					return 0;
				memcpy(D.subr[k].code, (void *)a[1], (size_t)a[2] * 3);
				D.subr[k].size = a[2], D.subr[k].ability = (short)a[3];
				return 23 + k;
			}
		return 0;
	case 117:			/* Dsp_InqSubrAbility(ability): its handle, 0 none */
		for (int k = 0; k < 8; k++)
			if (D.subr[k].code && D.subr[k].ability == (short)a[1])
				return 23 + k;
		return 0;
	case 118: {			/* Dsp_RunSubroutine(handle) */
		int k = (short)a[1] - 23;
		if (k < 0 || k >= 8 || !D.subr[k].code)
			return -1;
		return exec_binary(D.subr[k].code, D.subr[k].size, D.subr[k].ability);
	}
	case 119: case 120: {		/* Dsp_Hf0, Dsp_Hf1(flag): -1 asks */
		uint8_t bit = a[0] == 119 ? ICR_HF0 : ICR_HF1;
		if (!dsp_open())
			return 0;
		uint8_t icr = D.rd(HOST_ICR);
		if ((short)a[1] == -1)
			return (icr & bit) != 0;
		D.wr(HOST_ICR, (uint8_t)((short)a[1] ? icr | bit : icr & ~bit));
		return 0;
	}
	case 121: case 122:		/* Dsp_Hf2, Dsp_Hf3: the DSP's flags */
		return dsp_open() ? (D.rd(HOST_ISR) & (a[0] == 121 ? ISR_HF2 : ISR_HF3)) != 0 : 0;
	case 123:			/* Dsp_BlkWords(in, n, out, n) */
		return block((void *)a[1], a[2], (void *)a[3], a[4], 2);
	case 124:			/* Dsp_BlkBytes */
		return block((void *)a[1], a[2], (void *)a[3], a[4], 3);
	case 125:			/* Dsp_HStat */
		return dsp_open() ? D.rd(HOST_ISR) : 0;
	case 126:			/* Dsp_SetVectors(receiver, transmitter): kept */
		D.rcv = (void *)a[1], D.xmt = (void *)a[2];
		return 0;
	case 127: {			/* Dsp_MultBlocks(nsend, nreceive, send, receive) */
		const struct dspblock *s = (const struct dspblock *)a[3], *r = (const struct dspblock *)a[4];
		for (long k = 0; k < a[1]; k++)
			if (block(s[k].addr, s[k].size, NULL, 0, kinds[s[k].type > 2 ? 0 : s[k].type]))
				return -1;
		for (long k = 0; k < a[2]; k++)
			if (block(NULL, 0, r[k].addr, r[k].size, kinds[r[k].type > 2 ? 0 : r[k].type]))
				return -1;
		return 0;
	}
	}
	return EINVFN;
}
