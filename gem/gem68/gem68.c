/* GemX -- GEM68.PRG: an Atari ST program, run (G11, design.md D40, D77).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM68 PROGRAM [ARGUMENTS] -- what the kernel starts in an Atari program's place
 * (a TOS executable, 601Ah: INIT's binfmt_misc rule names /System/GEM/libexec/GEM68.PRG), the
 * program inside C:, the person's ~/Atari, or on A:, /Media/A (gemdos.c).  Only the
 * processor is emulated (D77): Musashi's 68000 runs the program in an ST's
 * address space of this process's -- the vectors and TOS's system
 * variables at the bottom, the program and its memory from 10000h, the
 * screen's room at D60000h, TOS's ROM header at E00000h, the hardware's page
 * at FF8000h answering FFh -- and every call it makes is the system's:
 * TRAP #1 GEMDOS (gemdos.c), #13 BIOS and #14 XBIOS (bios.c), #2 the AES
 * and the VDI (aes68.c), taken by Musashi's trap callback before any
 * exception frame.  A program that hooks a trap's vector gets its own
 * handler; one that chains to the old vector reaches a stub of GEM68's
 * (ILLEGAL, answered by the illegal-instruction callback), as does every
 * other exception: Line-A's is Line-A (linea68.c), the rest end the program,
 * its bombs said on the console.  Text is the Atari's character set
 * (ATARICP's, ST by default) at the boundary.
 */
#include <aes.h>
#include <osbind.h>
#include <signal.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <gemsys.h>
#include "codepages.h"                  /* the bare-metal edition's code pages, as GemX carries them */
#include "gem68.h"
#include "m68k.h"

struct g68 G;

uint64_t g68_now_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000000u + (uint64_t)tv.tv_usec;
}

/* _hz_200 (4BAh) and _frclock (466h): the 200 Hz and 50 Hz counters, from the clock */
void g68_tick(void)
{
    /* each counter moved on by the ticks since the last time, as the ST's interrupts add to it -- so a program that
     * sets one (GEMBENCH zeroes _hz_200 before each test) counts from its own value */
    static uint64_t t200, t50;
    uint64_t us = g68_now_us() - G.start_us, n200 = us / 5000, n50 = us / 20000;
    if (n200 != t200)
        wl(SYSVARS + 0xBA, rl(SYSVARS + 0xBA) + (uint32_t)(n200 - t200)), t200 = n200;
    if (n50 != t50) {
        wl(SYSVARS + 0x66, rl(SYSVARS + 0x66) + (uint32_t)(n50 - t50));
        wl(SYSVARS + 0x62, rl(SYSVARS + 0x62) + (uint32_t)(n50 - t50));    /* _vbclock */
        t50 = n50;
    }
}

/* ---- memory, as Musashi reads and writes it ------------------------------------- */

/* the 68030's addresses are 32 bits: RAM below RAMTOP (the unused 2 MiB between ROM and Fast RAM
 * read and write as memory), the hardware's page at FF8000h and FFFFF8000h answering FFh, nothing
 * else there */
static int is_ram(uint32_t a)
{
    return a < RAMTOP && !(a >= IO_BASE && a < FASTRAM);
}

/* Hardware a Falcon030 has not: a bus error, as there -- how programs learn it is missing.  The SFP004's
 * registers (FFFA40h-FFFA5Fh, the Mega ST's FPU card): a program that writes them and gets no bus error takes the
 * card for there and waits on it for ever (Calamus 1.09N, its probe at start, 2026-12-07) */
static int absent(unsigned int a)
{
    a &= 0xFFFFFFu;
    return a >= 0xFFFA40u && a < 0xFFFA60u;
}

/* GEM68WATCH=ADDR (hex), a debugging aid: each read and write of the long there, its value and the PC, on stderr */
static uint32_t watch_at = 1;               /* (1: not yet asked; 0: none) */

static void watched(const char *how, unsigned int a, int size, unsigned int v)
{
    if (watch_at == 1) {
        const char *w = getenv("GEM68WATCH");
        watch_at = w ? (uint32_t)strtoul(w, NULL, 16) & ~1u : 0;
    }
    if (watch_at && a < watch_at + 4 && a + (unsigned)size > watch_at)
        fprintf(stderr, "GEM68: %s.%d %06X = %X at PC %06X\n", how, size, a, v,
                (unsigned)m68k_get_reg(NULL, M68K_REG_PPC));
}

unsigned int m68k_read_memory_8(unsigned int a)
{
    unsigned int v = is_ram(a) ? G.mem[a] : 0xFF;
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (watch_at)
        watched("read", a, 1, v);
    return v;
}

unsigned int m68k_read_memory_16(unsigned int a)
{
    unsigned int v = is_ram(a) ? rw(a) : 0xFFFF;
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (watch_at)
        watched("read", a, 2, v);
    return v;
}

unsigned int m68k_read_memory_32(unsigned int a)
{
    unsigned int v = is_ram(a) ? rl(a) : 0xFFFFFFFFu;
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (watch_at)
        watched("read", a, 4, v);
    return v;
}

void m68k_write_memory_8(unsigned int a, unsigned int v)
{
    if (watch_at)
        watched("write", a, 1, v);
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (is_ram(a))
        G.mem[a] = (uint8_t)v;
    if (a - SCREEN < G.fb_bytes)
        g68_screen_wrote(a - SCREEN, 1);
}

void m68k_write_memory_16(unsigned int a, unsigned int v)
{
    if (watch_at)
        watched("write", a, 2, v);
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (is_ram(a))
        ww(a, (uint16_t)v);
    if (a - SCREEN < G.fb_bytes)
        g68_screen_wrote(a - SCREEN, 2);
}

void m68k_write_memory_32(unsigned int a, unsigned int v)
{
    if (watch_at)
        watched("write", a, 4, v);
    if (!is_ram(a) && absent(a))
        m68k_pulse_bus_error();
    if (is_ram(a))
        wl(a, v);
    if (a - SCREEN < G.fb_bytes)
        g68_screen_wrote(a - SCREEN, 4);
}

unsigned int m68k_read_disassembler_8(unsigned int a) { return m68k_read_memory_8(a); }
unsigned int m68k_read_disassembler_16(unsigned int a) { return m68k_read_memory_16(a); }
unsigned int m68k_read_disassembler_32(unsigned int a) { return m68k_read_memory_32(a); }

/* ---- Malloc's memory: ST-RAM from the TPA's top, down; Fast RAM from its top, down ------- */

#define BLOCKS 256
static struct { uint32_t at, size; } blocks[BLOCKS];

/* TPAs (as TOS's): the program's (TPA_START), and a child's from Pexec 5 or 7 -- the bottom of the free ST-RAM, all
 * of it the child's until its Mshrink gives the rest back (heap_next), as the program's own; its parent's heap_next
 * kept, so its Mfree (or Pexec 6's end) gives back its room.  Before, a child's block came from the top like a
 * Malloc'd one, its Mshrink then set heap_next above heap_end, and the next block went below the child, over its
 * parent's memory (HiSoft BASIC's Run: Line-A's fonts over its runtime's table, 2026-12-01). */
static struct { uint32_t bp, prev; } tpa[8];
static int ntpa;

static uint32_t take_st(uint32_t bytes)
{
    if (!bytes || G.heap_next >= G.heap_end || bytes > G.heap_end - G.heap_next)
        return 0;
    for (int i = 0; i < BLOCKS; i++)
        if (!blocks[i].at) {
            G.heap_end -= bytes;
            blocks[i].at = G.heap_end, blocks[i].size = bytes;
            memset(G.mem + G.heap_end, 0, bytes);
            return G.heap_end;
        }
    return 0;
}

static uint32_t take_fast(uint32_t bytes)
{
    if (!bytes || bytes > G.fast_end - FASTRAM)
        return 0;
    for (int i = 0; i < BLOCKS; i++)
        if (!blocks[i].at) {
            G.fast_end -= bytes;
            blocks[i].at = G.fast_end, blocks[i].size = bytes;
            memset(G.mem + G.fast_end, 0, bytes);
            return G.fast_end;
        }
    return 0;
}

/* Mxalloc's modes: 0 ST-RAM only, 1 Fast RAM only, 2 ST-RAM preferred, 3 Fast RAM preferred */
uint32_t g68_alloc_mode(uint32_t bytes, int mode)
{
    uint32_t a = 0;
    bytes = (bytes + 15) & ~15u;
    switch (mode & 3) {
    case 0: return take_st(bytes);
    case 1: return take_fast(bytes);
    case 2: a = take_st(bytes); return a ? a : take_fast(bytes);
    default: a = take_fast(bytes); return a ? a : take_st(bytes);
    }
}

uint32_t g68_alloc(uint32_t bytes)
{
    return g68_alloc_mode(bytes, 0);
}

/* Mshrink(block, bytes): a TPA's (the program's, a child's) gives its rest back; a Malloc'd block keeps its room */
int g68_shrink(uint32_t blk, uint32_t bytes)
{
    bytes = (bytes + 15) & ~15u;
    if (blk == TPA_START || (ntpa && blk == tpa[ntpa - 1].bp)) {
        /* the program's own TPA, nothing Malloc'd yet, its stack moved into what it keeps: the rest up to p_hitpa
         * free, as TOS's Mshrink gives it -- the 64 KiB below SCREEN were kept for the first stack only.  HiSoft
         * BASIC's programs keep all but 4 KiB and Malloc from those ("Out of memory in module MALLOC",
         * 2026-12-07); a program still on its first stack keeps the guard */
        if (blk == TPA_START && !ntpa && G.heap_end == SCREEN - 0x10000) {
            uint32_t usp = m68k_get_reg(NULL, M68K_REG_USP);
            if (usp > blk && usp <= blk + bytes)
                G.heap_end = SCREEN;
        }
        G.heap_next = blk + bytes < G.heap_end ? blk + bytes : G.heap_end;     /* (not past what is free) */
        return 0;
    }
    for (int i = 0; i < BLOCKS; i++)
        if (blocks[i].at == blk)
            return bytes <= blocks[i].size ? 0 : -67;
    return -40;                             /* EIMBA */
}

int g68_free(uint32_t addr)
{
    if (ntpa && addr == tpa[ntpa - 1].bp) { /* a child's TPA: its room back to its parent's */
        G.heap_next = tpa[--ntpa].prev;
        return 0;
    }
    for (int i = 0; i < BLOCKS; i++)
        if (blocks[i].at == addr) {
            if (addr == G.heap_end)         /* the lowest: the room back */
                G.heap_end += blocks[i].size;
            else if (addr == G.fast_end)
                G.fast_end += blocks[i].size;
            blocks[i].at = 0;
            return 0;
        }
    return -40;                             /* EIMBA */
}

static uint32_t largest_st(void)
{
    return G.heap_end > G.heap_next ? (G.heap_end - G.heap_next) & ~15u : 0;
}

static uint32_t largest_fast(void)
{
    return (G.fast_end - FASTRAM) & ~15u;
}

uint32_t g68_largest_mode(int mode)
{
    uint32_t st = largest_st(), fast = largest_fast();
    switch (mode & 3) {
    case 0: return st;
    case 1: return fast;
    default: return st > fast ? st : fast;
    }
}

uint32_t g68_largest(void)
{
    return largest_st();
}

/* ---- the traps ------------------------------------------------------------------- */

/* a trap's vector still GEM68's own: answered here */
static int ours(int n)
{
    return rl(4u * (32 + n)) == STUB_TRAP + 4u * (32 + n);
}

void gem68_menu_title(const char *prog)
{
    const char *b = prog;
    for (const char *p = prog; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    char t[48];
    size_t k = 0, len = strlen(b);
    const char *dot = strrchr(b, '.');
    if (dot && dot > b)
        len = (size_t)(dot - b);     /* no .COM, .EXE, .PRG, .TOS ... (D135) */
    for (; k < len && k + 8 < sizeof(t); k++)
        t[k] = (char)(b[k] >= 'a' && b[k] <= 'z' ? b[k] - 32 : b[k]);
    snprintf(t + k, sizeof(t) - k, " (68K)");
    ot_menu_title(t);
}

static void answer_trap(int n, uint32_t sp)
{
    uint32_t d0 = m68k_get_reg(NULL, M68K_REG_D0);
    switch (n) {
    case 1:
        d0 = gemdos68(sp);
        break;
    case 2:
        if ((uint16_t)d0 == 0xC8 || (uint16_t)d0 == 0xC9)
            aes68(m68k_get_reg(NULL, M68K_REG_D1));
        else if ((uint16_t)d0 == 0x73)
            vdi68(m68k_get_reg(NULL, M68K_REG_D1));
        else if ((int16_t)d0 == -2)         /* vq_gdos: FSM-GDOS's, the VDI's fonts are vector ones (tos.hyp coverage) */
            m68k_set_reg(M68K_REG_D0, 0x5F46534Du);    /* '_FSM' */
        return;                             /* D0 kept */
    case 13:
        d0 = bios68(sp);
        if (getenv("GEM68TRACE"))
            fprintf(stderr, "GEM68: BIOS %d (%04X %04X) -> %d\n", rw(sp), rw(sp + 2), rw(sp + 4), (int)d0);
        break;
    case 14:
        d0 = xbios68(sp);
        if (getenv("GEM68TRACE"))
            fprintf(stderr, "GEM68: XBIOS %d (%04X %04X) -> %d\n", rw(sp), rw(sp + 2), rw(sp + 4), (int)d0);
        break;
    default:
        return;
    }
    m68k_set_reg(M68K_REG_D0, d0);
}

/* Musashi's TRAP callback: 1 answered, 0 the exception as the program set it */
static int trap_cb(int n)
{
    if (!ours(n))
        return 0;
    g68_tick();
    g68_screen_flush();                     /* the screen's memory written before the call: shown (aes68.c) */
    answer_trap(n, m68k_get_reg(NULL, M68K_REG_A7));
    return 1;
}

/* the 68030's exception frame: SR, PC, then the format and the vector offset; its length by its format */
static uint32_t frame_size(uint32_t ssp)
{
    switch (rw(ssp + 6) >> 12) {
    case 0x2: return 12;
    case 0x9: return 20;
    case 0xA: return 32;
    case 0xB: return 92;
    default: return 8;
    }
}

/* RTE, as GEM68's stubs end */
static void rte(void)
{
    uint32_t ssp = m68k_get_reg(NULL, M68K_REG_A7);
    uint16_t sr = rw(ssp);
    uint32_t pc = rl(ssp + 2);
    uint32_t usp = m68k_get_reg(NULL, M68K_REG_USP);        /* the user's, kept when the exception began */
    uint32_t after = ssp + frame_size(ssp);
    m68k_set_reg(M68K_REG_SR, sr);          /* Musashi's sets the flags and leaves the stacks as they are */
    if (sr & 0x2000) {
        m68k_set_reg(M68K_REG_A7, after);
    } else {                                /* back to user mode: the supervisor stack kept, the user's the SP */
        m68k_set_reg(M68K_REG_ISP, after);
        m68k_set_reg(M68K_REG_A7, usp);
    }
    m68k_set_reg(M68K_REG_PC, pc);
}

static int calling;                         /* g68_call's: the routine has returned */
#define CALL_RETURN (ROM_BASE + 0x80)       /* where a routine called from here returns: ILLEGAL */

static const char *const exc_name[] = {
    [2] = "bus error", [3] = "address error", [4] = "illegal instruction", [5] = "division by zero",
    [6] = "CHK", [7] = "TRAPV", [8] = "privilege violation", [9] = "trace", [11] = "line F",
};

/* MOVE from SR (40C0h-40FFh) in user mode: a 68000's instruction, privileged on the 68030 GEM68 is -- HiSoft BASIC's
 * runtime saves the flags with MOVE SR,-(A7), so every program it compiled bombed (privilege violation, 2026-12-01).
 * The SR the exception stacked written where the instruction says, the stacked PC past it: 1 done, 0 not one */
static int move_from_sr(uint32_t ssp)
{
    uint32_t pc = rl(ssp + 2);
    uint16_t op = rw(pc), sr = rw(ssp);
    if ((op & 0xFFC0) != 0x40C0 || (sr & 0x2000))
        return 0;
    int mode = (op >> 3) & 7, r = op & 7;
    uint32_t len = 2, ea = 0;
    uint32_t an = r == 7 ? m68k_get_reg(NULL, M68K_REG_USP) : m68k_get_reg(NULL, (m68k_register_t)(M68K_REG_A0 + r));
    switch (mode) {
    case 0:                                 /* Dn: its low word */
        m68k_set_reg((m68k_register_t)(M68K_REG_D0 + r),
                     (m68k_get_reg(NULL, (m68k_register_t)(M68K_REG_D0 + r)) & 0xFFFF0000u) | sr);
        wl(ssp + 2, pc + len);
        return 1;
    case 2: ea = an; break;                 /* (An) */
    case 3: ea = an, an += 2; break;        /* (An)+ */
    case 4: an -= 2, ea = an; break;        /* -(An) */
    case 5: ea = an + (uint32_t)(int32_t)(int16_t)rw(pc + 2), len = 4; break;     /* d16(An) */
    case 7:
        if (r == 0)
            ea = (uint32_t)(int32_t)(int16_t)rw(pc + 2), len = 4;                  /* abs.w */
        else if (r == 1)
            ea = rl(pc + 2), len = 6;                                               /* abs.l */
        else
            return 0;
        break;
    default:
        return 0;
    }
    ww(ea, sr);
    if (mode == 3 || mode == 4) {
        if (r == 7)
            m68k_set_reg(M68K_REG_USP, an);
        else
            m68k_set_reg((m68k_register_t)(M68K_REG_A0 + r), an);
    }
    wl(ssp + 2, pc + len);
    return 1;
}

/* Musashi's illegal-instruction callback: GEM68's stubs (an exception's
 * vector, a routine's return), or the program's own ILLEGAL */
static int illegal_cb(int opcode)
{
    (void)opcode;
    uint32_t pc = m68k_get_reg(NULL, M68K_REG_PPC);
    if (pc == CALL_RETURN) {
        calling = 0;
        m68k_end_timeslice();
        return 1;
    }
    if (pc >= STUB_TRAP && pc < STUB_TRAP + 4 * 256) {
        int n = (int)((pc - STUB_TRAP) / 4);
        uint32_t ssp = m68k_get_reg(NULL, M68K_REG_A7);
        if (n >= 32 && n < 48) {            /* a trap a program's handler chained to */
            uint16_t sr = rw(ssp);
            uint32_t args = sr & 0x2000 ? ssp + 8 : m68k_get_reg(NULL, M68K_REG_USP);
            answer_trap(n - 32, args);
            rte();
            return 1;
        }
        if (n == 10) {                      /* Line-A: its opcode where the frame's PC points */
            uint32_t at = rl(ssp + 2);
            if (getenv("GEM68TRACE"))
                fprintf(stderr, "GEM68: Line-A %04X at %06X (ssp %06X)\n", rw(at), (unsigned)at, (unsigned)ssp);
            linea(rw(at));
            wl(ssp + 2, at + 2);
            rte();
            return 1;
        }
        if (n >= 24 && n < 32) {            /* an interrupt nothing of the program's takes */
            rte();
            return 1;
        }
        if (n == 8 && move_from_sr(ssp)) {  /* a 68000's MOVE from SR, privileged since the 68010 */
            rte();
            return 1;
        }
        uint32_t at = rl(ssp + 2);
        char msg[96];
        int len = snprintf(msg, sizeof(msg), "GEM68: %s (%d bombs) at %06X\r\n",
                           n < 12 && exc_name[n] ? exc_name[n] : "exception", n, (unsigned)at);
        Fwrite(2, len, msg);
        if (getenv("GEM68TRACE")) {         /* the registers and the user stack, to see how it got there */
            uint32_t usp = m68k_get_reg(NULL, M68K_REG_USP);
            fprintf(stderr, "GEM68:   D0-D7");
            for (int r = M68K_REG_D0; r <= M68K_REG_D7; r++)
                fprintf(stderr, " %X", m68k_get_reg(NULL, (m68k_register_t)r));
            fprintf(stderr, "\nGEM68:   A0-A6");
            for (int r = M68K_REG_A0; r <= M68K_REG_A6; r++)
                fprintf(stderr, " %X", m68k_get_reg(NULL, (m68k_register_t)r));
            fprintf(stderr, " USP %X SR %04X; (USP)", usp, rw(ssp));
            for (int k = 0; k < 8; k++)
                fprintf(stderr, " %X", rl(usp + 4u * k));
            fprintf(stderr, "\nGEM68:   code at %06X: %04X %04X %04X %04X", (unsigned)at, rw(at), rw(at + 2), rw(at + 4),
                    rw(at + 6));
            uint32_t ret = rl(usp);         /* the code before (USP)'s return address, if it is one */
            fprintf(stderr, "\nGEM68:   code before %06X:", ret);
            for (int k = -24; k < 2; k++)
                fprintf(stderr, " %04X", rw(ret + 2u * (uint32_t)k));
            fprintf(stderr, "\n");
        }
        G.exit_code = -n & 0xFF;
        G.ended = 1;
        m68k_end_timeslice();
        return 1;
    }
    return 0;                               /* the program's ILLEGAL: its vector (ours: the bombs) */
}

static const m68k_register_t scratch_regs[5] = { M68K_REG_D1, M68K_REG_D2, M68K_REG_A0, M68K_REG_A1, M68K_REG_A2 };
static uint32_t call_scratch[5];             /* the last call's, for g68_keep_scratch */

/* a routine of the program's called now, from a native call (a USERDEF's
 * drawing): its registers kept, arg pushed, run until it returns */
uint32_t g68_call(uint32_t addr, uint32_t arg)
{
    static uint8_t saved[8192];
    unsigned size = m68k_context_size();
    if (size > sizeof(saved))
        return 0;
    m68k_get_context(saved);
    uint32_t sp = m68k_get_reg(NULL, M68K_REG_A7) - 64;
    sp -= 4, wl(sp, arg);
    sp -= 4, wl(sp, CALL_RETURN);
    m68k_set_reg(M68K_REG_A7, sp);
    m68k_set_reg(M68K_REG_PC, addr);
    int was_calling = calling;              /* (a child's run, g68_pexec_go, waits on it too) */
    calling = 1;
    for (int k = 0; calling && !G.ended && k < 100000; k++) {
        m68k_execute(10000);
        g68_tick();                         /* the clocks on meanwhile: a Supexec'd routine waiting for _hz_200 to
                                             * move (GEMBENCH times each test so) saw it stand still, ran until
                                             * this loop gave up, and its times added up from test to test */
    }
    uint32_t d0 = m68k_get_reg(NULL, M68K_REG_D0);
    for (int r = 0; r < 5; r++)
        call_scratch[r] = m68k_get_reg(NULL, scratch_regs[r]);
    m68k_set_context(saved);
    calling = was_calling;
    return d0;
}

/* the routine's D1, D2, A0, A1, A2 into the caller's registers: a trap's (Supexec's) scratch registers come back as
 * the routine left them on TOS -- HiSoft BASIC's TIMER Supexecs "move.l $4BA,d2" and reads D2 after the trap; with
 * every register put back it read 0 for ever, its delays never ended (HANOIDEM, 2026-12-07) */
void g68_keep_scratch(void)
{
    for (int r = 0; r < 5; r++)
        m68k_set_reg(scratch_regs[r], call_scratch[r]);
}

/* Pexec 4 and 6 (go): a program Pexec 3 loaded, or a basepage Pexec 5 or 7 made and the parent filled (HiSoft
 * BASIC's Run: its compiled program in memory), run here as TOS runs a child -- in the same 68030, the parent
 * waiting: the child's stack at its block's top with its basepage at 4(sp), the CPU at its text, until its Pterm
 * (or its RTS, to CALL_RETURN).  Its code, as Pexec's D0; mode 6 gives its block back.  Before, both said EINVFN
 * and HiSoft BASIC's Run and Pure C's did nothing (the user's, 2026-12-01). */
uint32_t g68_pexec_go(int mode, uint32_t bp)
{
    unsigned size = m68k_context_size();
    uint8_t *saved = malloc(size);
    if (!saved)
        return (uint32_t)-39;               /* ENSMEM */
    m68k_get_context(saved);
    uint32_t parent = G.basepage, top = rl(bp + 0x04) & ~1u;
    int was_calling = calling, parent_code = G.exit_code;
    uint32_t sp = top;
    sp -= 4, wl(sp, bp);                    /* 4(sp): the basepage */
    sp -= 4, wl(sp, CALL_RETURN);           /* (sp): an RTS ends it, as Pterm0 */
    m68k_set_reg(M68K_REG_A7, sp);
    m68k_set_reg(M68K_REG_A0, 0);           /* not an accessory */
    m68k_set_reg(M68K_REG_PC, rl(bp + 0x08));
    G.basepage = bp;
    G.exit_code = 0;
    int parent_windowed = G.windowed;       /* the child's text on screen, as TOS's: a Console window (bios.c) */
    G.windowed = 0;
    G.child++;
    if (G.connected)
        g68_locks_release();
    if (getenv("GEM68TRACE"))
        fprintf(stderr, "GEM68: Pexec %d: basepage %06X, text %06X (%u bytes: %04X %04X %04X %04X), top %06X\n", mode,
                (unsigned)bp, (unsigned)rl(bp + 8), (unsigned)rl(bp + 12), rw(rl(bp + 8)), rw(rl(bp + 8) + 2),
                rw(rl(bp + 8) + 4), rw(rl(bp + 8) + 6), (unsigned)top);
    calling = 1;
    while (calling && !G.ended) {
        m68k_execute(20000);
        g68_tick();
        g68_screen_tick();
        g68_signals();
    }
    int code = calling ? G.exit_code : 0;   /* (an RTS: 0) */
    G.ended = 0;                            /* the child's Pterm, not the parent's */
    G.exit_code = parent_code;
    con_child_end();
    if (G.connected) {
        g68_child_windows();
        g68_locks_retake();
    }
    G.child--;
    G.windowed = parent_windowed;
    G.basepage = parent;
    calling = was_calling;
    m68k_set_context(saved);
    free(saved);
    if (mode == 6)
        g68_free(bp);
    return (uint32_t)(int32_t)(int16_t)code;
}

/* ---- the program ----------------------------------------------------------------- */

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

/* the OS header at E00000h, the system variables, the vectors, the cookie jar */
static void setup_os(void)
{
    for (int n = 0; n < 256; n++) {         /* every vector a stub: ILLEGAL */
        wl(4u * n, STUB_TRAP + 4u * n);
        ww(STUB_TRAP + 4u * n, 0x4AFC);
    }
    wl(0, SSP_TOP);                         /* the reset vector's: the supervisor stack, the ROM */
    wl(4, ROM_BASE);
    ww(CALL_RETURN, 0x4AFC);
    /* the OS header: TOS 4.04's version, the date, the run pointer */
    uint32_t h = ROM_BASE;
    ww(h, 0x602E);                          /* BRA: os_entry */
    ww(h + 2, 0x0404);                      /* os_version: TOS 4.04, the Falcon's */
    wl(h + 4, ROM_BASE);                    /* reseth */
    wl(h + 8, ROM_BASE);                    /* os_beg */
    wl(h + 12, TPA_START);                  /* os_end */
    wl(h + 16, ROM_BASE);                   /* os_rsv1 */
    wl(h + 20, 0);                          /* os_magic */
    wl(h + 24, 0x10102026);                 /* os_date: 2026-10-10 */
    ww(h + 28, 3);                          /* os_conf: PAL, the US's */
    ww(h + 30, (uint16_t)((2026 - 1980) << 9 | 10 << 5 | 10));     /* os_dosdate */
    wl(h + 32, OSAREA);                     /* p_root */
    wl(h + 36, OSAREA + 0x10);              /* pkbshift */
    wl(h + 40, OSAREA + 0x20);              /* p_run: the current basepage's pointer */
    /* where a program's RTS from main returns: Pterm0 */
    ww(ROM_BASE + 0x40, 0x4267);            /* clr.w -(sp) */
    ww(ROM_BASE + 0x42, 0x4E41);            /* trap #1 */
    /* the system variables */
    wl(SYSVARS + 0x2E, PHYSTOP);            /* phystop: 14 MiB of ST-RAM */
    wl(SYSVARS + 0x20, 0x752019F3);         /* memvalid, memval2 and ramvalid: the memory configuration is valid */
    wl(SYSVARS + 0x3A, 0x237698AA);
    ww(SYSVARS + 0x24, 0x0A0A);             /* memcntlr: 4 MiB banks */
    wl(SYSVARS + 0x1A4, RAMTOP);            /* ramtop: the end of Fast RAM */
    wl(SYSVARS + 0x1A8, 0x1357BD13);        /* ramvalid */
    wl(SYSVARS + 0x32, TPA_START);          /* _membot */
    wl(SYSVARS + 0x36, SCREEN);             /* _memtop */
    ww(SYSVARS + 0x46, 2);                  /* _bootdev: C: */
    wl(SYSVARS + 0x4E, SCREEN);             /* _v_bas_ad */
    ww(SYSVARS + 0x52, 1);                  /* vblsem */
    wb(SYSVARS + 0x4C, 2);                  /* sshiftmd: high resolution */
    wl(SYSVARS + 0xC2, gem68_drives());     /* _drvbits: C:, A: while a disk is in (D32) */
    wl(SYSVARS + 0xF2, ROM_BASE);           /* _sysbase */
    wb(SYSVARS + 0x84, 0x07);               /* conterm */
    /* the cookie jar: a Falcon030 -- _CPU 30, _MCH, _VDO 3, _FPU a 68881, _SND the YM2149, the DMA's two ways
     * and the matrix (the bare-metal edition, C9c: answered, unheard until C9f); no DSP */
    uint32_t jar = OSAREA + 0x100;
    wl(SYSVARS + 0x1A0, jar);
    static const struct { const char *id; uint32_t v; } cookies[] = {
        { "_CPU", 30 }, { "_MCH", 0x00030000 }, { "_VDO", 0x00030000 }, { "_SND", 0x17 }, { "_AKP", 0 },
        { "_FDC", 0x01415443 }, { "_FPU", 0x00040000 }, { "NVDI", OSAREA + 0x40 },
    };
    /* NVDI 5's: the VDI's fonts are vector ones, FreeType's (gem/lib/vdi/vdix.c answers NVDI's font calls) -- what
     * programs look for before they ask for them (Papyrus: "Font family not present" without it).  NVDI_STRUC:
     * its version (BCD), its date (DDMMYYYY, BCD), its configuration (GDOS on) */
    ww(OSAREA + 0x40, 0x0500);
    wl(OSAREA + 0x42, 0x01012026);
    ww(OSAREA + 0x46, 0x0001);
    for (size_t k = 0; k < sizeof(cookies) / sizeof(cookies[0]); k++, jar += 8) {
        memcpy(G.mem + jar, cookies[k].id, 4);
        wl(jar + 4, cookies[k].v);
    }
    wl(jar, 0), wl(jar + 4, 16);            /* the end: room for 16 */
}

/* a TOS program's image (601Ah) at tb: its text and data, its BSS cleared, its relocations -- a long's offset, then
 * bytes: 0 the end, 1 254 on, else that many and fix */
static void place(const uint8_t *img, uint32_t size, uint32_t tb)
{
    uint32_t tlen = rd32(img + 2), dlen = rd32(img + 6), blen = rd32(img + 10), slen = rd32(img + 14);
    memcpy(G.mem + tb, img + 28, tlen + dlen);
    memset(G.mem + tb + tlen + dlen, 0, blen);
    uint32_t r = 28 + tlen + dlen + slen;
    int absflag = img[26] << 8 | img[27];
    if (absflag || r + 4 > size)
        return;
    uint32_t off = rd32(img + r);
    r += 4;
    if (!off)
        return;
    uint32_t at = tb + off;
    wl(at, rl(at) + tb);
    while (r < size) {
        uint8_t b = img[r++];
        if (!b)
            break;
        if (b == 1) {
            at += 254;
            continue;
        }
        at += b;
        wl(at, rl(at) + tb);
    }
}

/* Pexec 3 (load, don't go), 5 and 7 (a basepage alone): a block of the program's memory with a basepage -- its
 * parent the program, the parent's environment unless one is given, the tail given; for 3 the file's program loaded
 * and relocated after it.  The basepage's address, or TOS's error (D0).  Mfree gives the block back.  The program
 * calls an overlay's code itself (Atari Works's spelling checker), as on TOS */
uint32_t g68_pexec_load(int mode, const char *path, uint32_t tail, uint32_t env)
{
    uint8_t *img = NULL;
    uint32_t tlen = 0, dlen = 0, blen = 0, size = 0;
    if (mode == 3) {
        FILE *f = fopen(path, "rb");
        if (!f)
            return (uint32_t)-33;           /* EFILNF */
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        img = n > 28 && n < 0x300000 ? malloc((size_t)n) : NULL;
        if (!img || fread(img, 1, (size_t)n, f) != (size_t)n) {
            fclose(f);
            free(img);
            return (uint32_t)-1;
        }
        fclose(f);
        size = (uint32_t)n;
        if (img[0] != 0x60 || img[1] != 0x1A) {
            free(img);
            return (uint32_t)-66;           /* EPLFMT */
        }
        tlen = rd32(img + 2), dlen = rd32(img + 6), blen = rd32(img + 10);
        if (28 + tlen + dlen > size) {
            free(img);
            return (uint32_t)-66;
        }
    }
    uint32_t want = 256 + tlen + dlen + blen, bp = 0;
    if (mode != 3) {                        /* 5, 7: a TPA, the free ST-RAM's bottom and all of it (see tpa) */
        uint32_t at = (G.heap_next + 15) & ~15u;
        if (ntpa < (int)(sizeof(tpa) / sizeof(tpa[0])) && at < G.heap_end && G.heap_end - at >= 256) {
            bp = at, want = G.heap_end - at;
            tpa[ntpa].bp = bp, tpa[ntpa].prev = G.heap_next, ntpa++;
            G.heap_next = G.heap_end;
        }
    } else if (want >= 256)
        bp = g68_alloc_mode(want, 0);
    if (!bp) {
        free(img);
        return (uint32_t)-39;               /* ENSMEM */
    }
    uint32_t tb = bp + 256;
    if (img) {
        place(img, size, tb);
        free(img);
    }
    memset(G.mem + bp, 0, 256);
    wl(bp + 0x00, bp);                      /* p_lowtpa */
    wl(bp + 0x04, bp + want);               /* p_hitpa */
    wl(bp + 0x08, tb);                      /* p_tbase */
    wl(bp + 0x0C, tlen);
    wl(bp + 0x10, tb + tlen);               /* p_dbase */
    wl(bp + 0x14, dlen);
    wl(bp + 0x18, tb + tlen + dlen);        /* p_bbase */
    wl(bp + 0x1C, blen);
    wl(bp + 0x20, bp + 0x80);               /* p_dta */
    wl(bp + 0x24, G.basepage);              /* p_parent: the program */
    wl(bp + 0x2C, env ? env : rl(G.basepage + 0x2C));     /* p_env */
    wb(bp + 0x37, 2);                       /* p_defdrv: C: */
    if (tail)
        for (int i = 0; i < 128; i++)
            wb(bp + 0x80 + (uint32_t)i, rb(tail + (uint32_t)i));
    return bp;
}

/* The screen's planes as vq_extnd tells them: 1, the ST's high resolution, as Getrez (2), Line-A and the screen's
 * memory tell it -- every program the same machine.  Not 4: a program sizing a screen buffer of its own from them
 * out of a heap of a fixed size found 384 KiB at 1024x768 for the ST's 32000 bytes and did not start (CircuitMaker
 * 2.01a, a 400000-byte heap, 2026-12-06); a list of such programs would miss every other one the user copies */
static int screen_planes(void)
{
    return 1;
}

/* the program loaded at TPA_START + 256, its basepage before it -> 0, or an error to say */
static const char *load(const char *path, const char *tail, int nargs, char **args)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return "not found";
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *img = size > 28 && size < 0x300000 ? malloc((size_t)size) : NULL;
    if (!img || fread(img, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(img);
        return "unreadable";
    }
    fclose(f);
    if (img[0] != 0x60 || img[1] != 0x1A) {
        free(img);
        return "not a TOS program (601Ah)";
    }
    uint32_t tlen = rd32(img + 2), dlen = rd32(img + 6), blen = rd32(img + 10), slen = rd32(img + 14);
    uint32_t prgflags = rd32(img + 22);
    G.prgflags = prgflags;
    G.fast_end = RAMTOP;
    G.planes = screen_planes();
    if (28 + tlen + dlen > (uint32_t)size || TPA_START + 256 + tlen + dlen + blen > SCREEN - 0x10000) {
        free(img);
        return "too big";
    }
    uint32_t bp = TPA_START, tb = bp + 256;
    place(img, (uint32_t)size, tb);
    free(img);
    /* the basepage */
    memset(G.mem + bp, 0, 256);
    wl(bp + 0x00, bp);                      /* p_lowtpa */
    wl(bp + 0x04, SCREEN);                  /* p_hitpa */
    wl(bp + 0x08, tb);                      /* p_tbase */
    wl(bp + 0x0C, tlen);
    wl(bp + 0x10, tb + tlen);               /* p_dbase */
    wl(bp + 0x14, dlen);
    wl(bp + 0x18, tb + tlen + dlen);        /* p_bbase */
    wl(bp + 0x1C, blen);
    wl(bp + 0x20, bp + 0x80);               /* p_dta */
    wl(bp + 0x24, 0);                       /* p_parent: none (the desktop's) */
    /* the environment: the system's, in the Atari's set */
    extern char **environ;
    uint32_t env = OSAREA + 0x200, e = env;
    for (char **v = environ; v && *v && e < OSAREA + 0x1E00; v++)
        if (strncmp(*v, "ARGV=", 5))
            e += (uint32_t)from_utf8(*v, e, OSAREA + 0x1E00 - e) + 1;
    /* Atari's ARGV protocol (MiNT's shells, TOS 1.4's desktop on): the arguments whole, past the tail's 125
     * characters -- "ARGV=" last, then the program's name and each argument, a NUL after each, two at the end */
    e += (uint32_t)from_utf8("ARGV=", e, 8) + 1;
    e += (uint32_t)from_utf8(G.prog, e, OSAREA + 0x1E00 - e) + 1;
    for (int i = 0; i < nargs && e < OSAREA + 0x1E00 - 2; i++)
        e += (uint32_t)from_utf8(args[i], e, OSAREA + 0x1E00 - e) + 1;
    wb(e, 0), wb(e + 1, 0);
    wl(bp + 0x2C, env);                     /* p_env */
    wb(bp + 0x37, 2);                       /* p_defdrv: C: */
    size_t n = from_utf8(tail, bp + 0x81, 126);
    wb(bp + 0x80, (uint8_t)(strlen(tail) > 125 ? 127 : n));    /* 127: the whole line is ARGV's */
    wl(OSAREA + 0x20, bp);                  /* p_run's: the current process */
    G.basepage = bp;
    G.heap_next = tb + tlen + dlen + blen;
    G.heap_end = SCREEN - 0x10000;          /* Malloc's from here down; the 64 KiB above the first stack */
    return NULL;
}

static volatile sig_atomic_t want_where;

static void where_now(int sig)
{
    (void)sig;
    want_where = 1;
    /* (and at once: a program held inside a call, or in Musashi's slice, says where too -- a debugging aid only) */
    char b[96];
    uint32_t d0 = m68k_get_reg(NULL, M68K_REG_D0), d1 = m68k_get_reg(NULL, M68K_REG_D1);
    uint32_t op = d0 == 200 || d0 == 0x73 ? rw(rl(d1)) : 0;     /* an AES or VDI call: its opcode */
    int n = snprintf(b, sizeof(b), "GEM68: now PC %06X D0 %X A7 %X call %u\n", m68k_get_reg(NULL, M68K_REG_PC),
                     d0, m68k_get_reg(NULL, M68K_REG_A7), op);
    if (n > 0)
        (void)!write(2, b, (size_t)n);
    if (d0 == 200 && (op == 42 || op == 51)) {  /* objc_draw, form_dial...: the tree's first objects */
        uint32_t pb = d1, ain = rl(pb + 16), tree = rl(ain), iin = rl(pb + 8);
        n = snprintf(b, sizeof(b), "GEM68: tree %06X start %d depth %d\n", tree, (short)rw(iin), (short)rw(iin + 2));
        (void)!write(2, b, (size_t)n);
        for (int k = 0; k < 24; k++) {
            uint32_t o = tree + 24u * (uint32_t)k;
            n = snprintf(b, sizeof(b), "  %2d: next %d head %d tail %d type %04X fl %04X xywh %d %d %d %d\n", k,
                         (short)rw(o), (short)rw(o + 2), (short)rw(o + 4), rw(o + 6), rw(o + 8), (short)rw(o + 16),
                         (short)rw(o + 18), (short)rw(o + 20), (short)rw(o + 22));
            (void)!write(2, b, (size_t)n);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "GEM68: no program\n");
        return 1;
    }
    /* the 68000's memory at the same address in every GEM68 (MEM_BASE): a 68000 debugger's Ptrace reads
     * another program's there (mint68.c); anywhere, if that address is taken */
    G.mem = mmap((void *)MEM_BASE, MEM_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
                 -1, 0);
    if (G.mem == MAP_FAILED || G.mem != (uint8_t *)MEM_BASE)
        G.mem = calloc(1, MEM_SIZE);
    if (!G.mem) {
        fprintf(stderr, "GEM68: no memory\n");
        return 1;
    }
    const char *pl = getenv("GEM68");
    G.plain = pl && !strcasecmp(pl, "plain");
    const char *set = getenv("ATARICP");
    G.cs = atari_set_high(set ? set : "ST");
    if (!G.cs)
        G.cs = atari_set_high("ST");
    ot_key_set(G.cs);                       /* the keys' bytes in the Atari's set, not GemX's PC code page (D33) */
    G.start_us = g68_now_us();
    snprintf(G.prog, sizeof(G.prog), "%s", argv[1]);
    snprintf(G.dir, sizeof(G.dir), "%s", G.prog);
    char *own = realpath(argv[1], NULL);    /* the AES's name the program's (appl_search, the dock), not GEM68's */
    gemsys_set_own_path(own ? own : argv[1]);
    free(own);
    char *b = strrchr(G.dir, '/') ? strrchr(G.dir, '/') : strrchr(G.dir, '\\');   /* (GemX: a Linux path) */
    if (b)
        *b = 0;
    setup_os();
    con_parent(argv[1]);
    if (gem68_drive(argv[1])) {             /* (GemX: C:, ~/Atari -- an Atari program in it, or not run) */
        gem68_refuse(argv[1], gem68_croot());
        return 126;
    }
    if (gem68_confine(gem68_croot(), gem68_home()))
        return 126;                         /* (C: not kept to itself: not run) */
    char tail[1024] = "";
    for (int i = 2; i < argc; i++) {
        size_t l = strlen(tail);
        snprintf(tail + l, sizeof(tail) - l, "%s%s", i > 2 ? " " : "", argv[i]);
    }
    const char *err = load(argv[1], tail, argc - 2, argv + 2);
    if (err) {
        fprintf(stderr, "GEM68: %s: %s\n", argv[1], err);
        return 1;
    }
    m68k_init();
    m68k_set_cpu_type(M68K_CPU_TYPE_68030);
    m68k_set_trap_instr_callback(trap_cb);
    m68k_set_illg_instr_callback(illegal_cb);
    m68k_pulse_reset();
    /* the program in user mode, its basepage at 4(sp), Pterm0 where main's RTS goes */
    uint32_t usp = SCREEN - 8;
    wl(usp + 4, G.basepage);
    wl(usp, ROM_BASE + 0x40);
    m68k_set_reg(M68K_REG_SR, 0x0300);
    m68k_set_reg(M68K_REG_USP, usp);
    m68k_set_reg(M68K_REG_A7, usp);
    m68k_set_reg(M68K_REG_ISP, SSP_TOP);    /* the supervisor stack an exception takes: not left to the reset's (OpenCon's Line-A, D126) */
    m68k_set_reg(M68K_REG_PC, G.basepage + 256);
    m68k_set_reg(M68K_REG_A0, 0);           /* not an accessory */
    signal(SIGUSR1, where_now);
    while (!G.ended) {
        if (want_where) {                   /* kill -USR1: where the program is (a program that hangs) */
            want_where = 0;
            fprintf(stderr, "GEM68: PC %06X SR %04X D0-D7", m68k_get_reg(NULL, M68K_REG_PC), m68k_get_reg(NULL, M68K_REG_SR));
            for (int r = M68K_REG_D0; r <= M68K_REG_D7; r++)
                fprintf(stderr, " %X", m68k_get_reg(NULL, (m68k_register_t)r));
            fprintf(stderr, " A0-A7");
            for (int r = M68K_REG_A0; r <= M68K_REG_A7; r++)
                fprintf(stderr, " %X", m68k_get_reg(NULL, (m68k_register_t)r));
            uint32_t pc = m68k_get_reg(NULL, M68K_REG_PC);
            fprintf(stderr, " code");
            for (int k = -8; k < 16; k++)
                fprintf(stderr, " %04X", rw(pc + 2u * k));
            fprintf(stderr, "\n");
        }
        m68k_execute(20000);
        g68_tick();
        g68_screen_tick();
        g68_signals();                      /* the program's signal handlers (mint68.c) */
    }
    return G.exit_code & 0xFF;
}
