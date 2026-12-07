/* GemX -- GEM68.PRG's own: between its files (G11, design.md D40, D77);
 * the bare-metal edition's (C9c): no T:, the programs on the real drives.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEM68_H
#define GEM68_H

#include <stddef.h>
#include <stdint.h>

/* A Falcon030's address space as GEM68 lays it out, big-endian: ST-RAM 14 MiB from 0, TOS's ROM page at
 * E00000h, the hardware's page at FF8000h (and FFFFF8000h), Fast RAM 16 MiB from 1000000h.  One block of 32
 * MiB holds it, the 2 MiB between ROM and Fast RAM unused (D79, D87). */
#define MEM_SIZE    0x2000000u
#define MEM_MASK    0x01FFFFFFu
#if UINTPTR_MAX > 0xffffffffu
#define MEM_BASE    0x3A0000000000ull       /* where the 68000's memory is in each GEM68 (Ptrace's) */
#else
#define MEM_BASE    0x48000000u             /* (32-bit ARM, X18: above libtos's global memory) */
#endif
#define FASTRAM     0x1000000u              /* Fast RAM (the "alternative" RAM), 16 MiB */
#define RAMTOP      0x2000000u
#define SYSVARS     0x000400u               /* the system variables, TOS's */
#define OSAREA      0x000800u               /* GEMDOS's own: the supervisor stack, Line-A's variables */
#define SSP_TOP     0x008000u               /* the supervisor stack, down from here */
#define LINEA_VARS  0x009000u               /* Line-A's variables (negative offsets below are its too) */
#define LINEA_STUBS (ROM_BASE + 0x600)      /* Line-A's routines for A2's table: $A00n, RTS (linea68.c) */
#define TPA_START   0x010000u               /* programs and their memory */
#define PHYSTOP     0xE00000u               /* 14 MiB of ST-RAM */
#define SCREEN      0xD60000u               /* the screen's room (640x480 in 16 bits fits), as Physbase gives it */
#define ROM_BASE    0xE00000u               /* TOS's ROM: the OS header, the stubs */
#define STUB_TRAP   0xE00100u               /* a vector's own: ILLEGAL there, GEM68's (see gem68.c) */
#define IO_BASE     0xFF8000u               /* the ST's hardware: reads FFh, writes kept nowhere */

struct g68 {
    uint8_t *mem;
    char prog[256];                         /* the program's path, UTF-8 (as it sees it: C:\...) */
    char dir[256];
    uint32_t basepage;
    uint32_t heap_next, heap_end;           /* Malloc's: TPA after the program */
    int ended, exit_code;
    int plain;                              /* GEM68=plain: no VT52 translation */
    const uint16_t *cs;                     /* the Atari's character set's 80h-FFh (ATARICP's) */
    uint64_t start_us;
    int gem;                                /* a GEM program: TRAP #2 answered */
    int windowed;                           /* it has opened a window (wind_open): its console text not on screen */
    int child;                              /* a Pexec 4/6 child running (g68_pexec_go): how deep */
    int connected;                          /* the connection to GEM.PRG made (the first appl_init), kept to the end */
    uint32_t prgflags;                      /* the program's PRGFLAGS (bit 2: Malloc prefers Fast RAM) */
    uint32_t fast_end;                      /* Fast RAM's free room: FASTRAM up to here, Malloc's from the top down */
    int planes;                             /* vq_extnd's planes: 4, or an ST program's 1 (gem68.c compat_planes) */
    uint32_t fb_wrap, fb_h, fb_bytes;       /* the screen's memory at SCREEN: one plane, the display's size, as
                                             * Line-A's $A000 says it (linea68.c); 0 before */
};

extern struct g68 G;

/* big-endian memory */
static inline uint32_t A(uint32_t a) { return a & MEM_MASK; }
static inline uint8_t rb(uint32_t a) { return G.mem[A(a)]; }
static inline uint16_t rw(uint32_t a) { a = A(a); return (uint16_t)(G.mem[a] << 8 | G.mem[A(a + 1)]); }
static inline uint32_t rl(uint32_t a) { return (uint32_t)rw(a) << 16 | rw(a + 2); }
static inline void wb(uint32_t a, uint8_t v) { G.mem[A(a)] = v; }
static inline void ww(uint32_t a, uint16_t v) { a = A(a); G.mem[a] = (uint8_t)(v >> 8); G.mem[A(a + 1)] = (uint8_t)v; }
static inline void wl(uint32_t a, uint32_t v) { ww(a, (uint16_t)(v >> 16)); ww(a + 2, (uint16_t)v); }
static inline void *P(uint32_t a) { return a ? G.mem + A(a) : NULL; }

/* gem68.c */
uint32_t g68_alloc(uint32_t bytes);         /* ST-RAM: 0 none */
uint32_t g68_alloc_mode(uint32_t bytes, int mode);     /* Mxalloc's: 0 ST-RAM, 1 Fast RAM, 2 ST preferred, 3 Fast preferred */
int g68_free(uint32_t addr);
int g68_shrink(uint32_t blk, uint32_t bytes);   /* Mshrink's */
uint32_t g68_largest(void);
uint32_t g68_largest_mode(int mode);
uint64_t g68_now_us(void);
void g68_tick(void);                        /* the 200 Hz counter brought up to date */
uint32_t g68_call(uint32_t addr, uint32_t arg);     /* a routine of the program's, now (a callback) */
void g68_keep_scratch(void);                        /* g68_call's routine's D1-D2/A0-A2 to the caller (a trap's) */

/* gem68.c (D130): the menu bar's first title for the program, "NAME (68K)": its name in capitals, without
 * its type (D135) */
void gem68_menu_title(const char *prog);

/* gemdos.c, bios.c: TRAP #1, #13, #14 -> D0 */
uint32_t gemdos68(uint32_t sp);
/* mint68.c: FreeMiNT's calls (done: 0 none of them); the program's signal handlers, called between instructions */
uint32_t mint68(uint32_t sp, int *done);
uint32_t xbiosx68(uint32_t sp, int *done);
uint32_t dsp68(uint32_t sp);                /* XBIOS 96-127, the DSP */
void g68_signals(void);
/* GemX (X12): C:, the program's drive, always ~/Atari: the program in it (0) or not (-1); its root, the home */
int gem68_drive(const char *program);
uint32_t g68_pexec_load(int mode, const char *path, uint32_t tail, uint32_t env);   /* Pexec 3, 5, 7 */
uint32_t g68_pexec_go(int mode, uint32_t bp);   /* Pexec 4, 6: the child run here until its Pterm */
const char *gem68_croot(void);
uint32_t gem68_drives(void);                                  /* _drvbits: C:, A: while a disk is in (D32) */
const char *gem68_home(void);
void gem68_name(uint32_t addr, char *out, size_t cap);      /* a name of the program's: its Linux path on C: */
void gem68_path(const char *name, char *out, size_t cap);     /* a name (UTF-8) as its Linux path on C: */
void gem68_cname(const char *path, char *out, size_t cap);    /* a Linux path as the program's C:\... */
/* drive68.c: GEM68 kept to C: (Landlock): 0, or -1 said; an Atari program outside C: refused (said, GEM's alert) */
int gem68_confine(const char *croot, const char *home);
void gem68_refuse(const char *program, const char *croot);
uint32_t bios68(uint32_t sp);
uint32_t xbios68(uint32_t sp);
uint32_t falcon_sound68(uint32_t sp);       /* sound68.c: XBIOS 0x80-0x8D, the Falcon's DMA sound */
uint32_t ym68(uint32_t sp);                 /* sound68.c: XBIOS 28-30, 32, the YM2149 */
void con_parent(const char *path);
void con_child_end(void);                   /* a child's Console window let go (bios.c) */
long g68_aes_key(int wait);                 /* a console key from the AES, no terminal (aes68.c) */
void g68_locks_release(void);               /* the program's wind_update locks let go for a child's run ... */
void g68_locks_retake(void);                /* ... and taken again (aes68.c) */
void g68_screen_wrote(uint32_t off, int n);    /* the screen's memory written (gem68.c's writes) ... */
void g68_screen_flush(void);                /* ... shown in the program's windows: at a trap, */
void g68_screen_tick(void);                 /* and every 20 ms (aes68.c) */
void g68_child_windows(void);               /* the windows a child left open, closed at its end (aes68.c) */                      /* who started it, read before Landlock (bios.c) */
void con_out(const uint8_t *s, size_t n);   /* the console: VT52 as ANSI, the Atari's set as UTF-8 */
int con_in(int wait);                       /* a key: TOS's long (scan code << 16 | ASCII), -1 none */
void to_utf8(uint32_t addr, char *out, size_t cap);     /* a string of the program's, as UTF-8 */
size_t from_utf8(const char *in, uint32_t addr, size_t room);

/* aes68.c: TRAP #2 -> D0 */
void aes68(uint32_t pb);
void vdi68(uint32_t pb);
void linea(uint16_t op);

#endif
