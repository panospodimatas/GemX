/*
 * gemsys.h - what GEM asks of the system, on Linux (N6a; from
 * the bare-metal edition's, C9b3)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG is a display service (plan, D16): a socket per program, the
 * shared state and the screen passed as file descriptors (gemsys.c).  The
 * rest -- shared memory by name (POSIX shm), the program's own path, the
 * keyboard's cookies -- is what the bare-metal edition's VDI.SLB, AES.SLB and GEM.PRG
 * asked of its kernel, now Linux's.
 */

#ifndef GEMSYS_H
#define GEMSYS_H

#include <stddef.h>

#include <stdint.h>

struct gem_state;

/* The screen's dirty tiles (N6b), a byte each, after its pixels in its
 * memfd: libvdi marks what it draws (vdi_mark), GEM.PRG copies the marked
 * tiles to the display; hold: a program holds the screen (wind_update),
 * the copier waits.  The layout is the bare-metal edition's struct ot_dirty (X11e). */
#define GEM_DIRTY_MAGIC 0x44495254u     /* 'DIRT' */
#define GEM_TILE_W      64
#define GEM_TILE_H      32
struct gem_dirty {
    uint32_t magic;
    uint16_t tile_w, tile_h, cols, rows;
    uint32_t hold;
    uint32_t direct;                    /* a program writes the screen itself (Physbase, libtos): all shown */
    uint8_t  tile[];
};
struct gem_dirty *gemsys_dirty(void);  /* the screen's, NULL before it is mapped */
void  gemsys_set_size(unsigned w, unsigned h);   /* GEM.PRG: the screen the display's size */

/* A program's connection to GEM.PRG, made the first time it is asked for:
 * the server's state and the program's slot (its ap_id); NULL when no
 * server runs (or it has no slot free).  ask: the slot's call is in, 0 or
 * -1; wait: until the server answers it, 0 or -1 (the server gone); wake:
 * the server told to look (the cursor's changes), no answer. */
struct gem_state *gemsys_gem(int *slot);
int   gemsys_ask(void);
int   gemsys_wait(void);
void  gemsys_wake(void);
const char *gemsys_socket_path(void);  /* $GEM_SOCKET, else GEM_SOCKET_PATH */

/* GEM.PRG's side: its state made (a memfd) and the socket listening, NULL
 * if a server runs already; a connection taken and given its slot and the
 * fds (slot -1: none free, closed), its fd or -1; the peer's process; a
 * call answered ('R'). */
struct gem_state *gemsys_serve(void);
int   gemsys_listen_fd(void);
int   gemsys_accept(int slot);
long  gemsys_peer_pid(int fd);
void  gemsys_answer(int fd);
int   gemsys_screen_fd(void);
void  gemsys_shm_remove(const char *name);

/* The screen: GEM.PRG's memfd (XRGB8888, GEM_MODE's size), mapped -- the
 * server's own, the server's in a program under it, a private one in a
 * program without a server: its address, size, bits a pixel (32) and
 * bytes a line; 0, or -1. */
int   gemsys_screen(void **fb, unsigned *w, unsigned *h, unsigned *bits, size_t *pitch);

/* Shared memory: made (size bytes, zeroed; NULL if the name is taken),
 * found (NULL if it is not there), let go. */
void *gemsys_shm_create(const char *name, size_t size);
void *gemsys_shm_open(const char *name, size_t *size);
void  gemsys_shm_close(void *addr);

/* Events and counting semaphores: a handle, or a negative GEMDOS error.
 * signal: count signals (a semaphore's count, an event's setting).
 * wait: the first of n handles signalled within ms (0: just look, -1: for
 * ever) -- its index, -1 if none; one signal taken (a semaphore's), or all
 * of them (drain: an auto-reset event's). */
long  gemsys_event_create(const char *name);
long  gemsys_event_open(const char *name);
void  gemsys_event_signal(long h, unsigned count);
int   gemsys_event_wait(const long *h, int n, long ms, int drain);
void  gemsys_event_close(long h);

/* C9b4: the program's own file, whole ("/dir/NAME.PRG"): the last of
 * its basepage's images (the bare-metal edition read it after the environment, MS-DOS's
 * way); "" if it has none. */
const char *gemsys_own_path(void);
void gemsys_set_own_path(const char *path);     /* (GEM68: the Atari program's, before appl_init) */

/* C9b4: the keyboard's layout, two capitals ("US", "DE", "GR" ...,
 * the bare-metal edition's _AKP cookie's, as its keyb_LL.h files are named); "" when there
 * is none.  n: 9 bytes.  C9b5c: one put in force (Ssystem S_SETCOOKIE,
 * the keyboard half of _AKP): 0, or a negative GEMDOS error (ERANGE_TOS: no
 * such layout); the date and time format, _IDT's, likewise. */
void gemsys_keyb_name(char *n);
long gemsys_keyb_set(const char *n);
long gemsys_idt_set(long idt);
/* _IDT now: the date and time format (bit 12: a 24-hour clock; bits 8-9 the date's order; the low byte its
 * separator); -1 none set */
long gemsys_idt_get(void);
/* a locale's ("el_GR", or LANG's "el_GR.UTF-8") 8-bit sets (D33; the user, 2026-11-22): GemX's, a PC code page
 * (*pc: 858 Western, 437 the United States, 737 Greek, 866 Russian and Bulgarian, 852 Central Europe, 857
 * Turkish, 720 Arabic, 1125 Ukrainian, 1131 Belarusian, 855 Serbian and Macedonian, 775 Baltic, 861 Icelandic,
 * 862 Hebrew, 853 Maltese), and the Atari programs' under GEM68 (*atari: ST, GR, RU, L2 or TR); 1 when that
 * Atari set is the language's own, 0 when the ST's stands in (no Atari set holds its letters) */
int gemsys_codepages(const char *locale, unsigned *pc, const char **atari);
/* a PC code page's and an Atari set's names in English (for gettext), the number or the name itself if unknown */
const char *gemsys_pc_page_name(unsigned pc);
const char *gemsys_atari_set_name(const char *atari);
/* Ctrl+Shift's chords let go, counted (Ssystem 'KS'); a dual keyboard's halves switched by them (on), or not;
 * a layout's name in its own language ("Deutsch (QWERTZ)"), its short name if not known */
long gemsys_keyb_chords(void);
void gemsys_keyb_halves(int on);
/* the caller's Bconin(2) with each key's shift state in bits 24-31, as it was at the key's press (on), or
 * not (Ssystem 'KS' 2: TOS's conterm bit 3, the caller's alone) */
void gemsys_keyb_shift_state(int on);
const char *gemsys_keyb_long_name(const char *n);

/* A mutex by name: made if there is none; taken (ms -1: for ever),
 * let go.  0, or a negative GEMDOS error. */
long  gemsys_mutex_take(const char *name, long ms);
long  gemsys_mutex_give(const char *name);

#endif
