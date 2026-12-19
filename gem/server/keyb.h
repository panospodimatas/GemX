/* GemX -- GEM.PRG's keyboard and mouse on evdev (keyb.c, mouse.c; X5, the NetBSD edition's N6c).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEM_KEYB_H
#define GEM_KEYB_H

#include <stdint.h>

/* the keyboards: their fds for the loop's epoll into out (max), how many */
int     keyb_open(int *out, int max);
/* its events read: each key typed given as GEM's key word (scan code << 8 | character) with the shift
 * keys at its press, and its character's Unicode (0 none; N7j: the one keyboard path, D19) */
typedef void (*keyb_fn)(int16_t key, int16_t kstate, uint32_t uc);
void    keyb_read(keyb_fn key);
int16_t keyb_shift(void);               /* the shift keys now, Kbshift's bits */
/* X15: the PC key of the key being given (inside keyb_fn): its Linux keycode, the PC's modifiers above it
 * (libaes's PCK_*: AltGr apart from Alt); a key an ST hasn't (F11, F12...) comes as key word 0 */
uint32_t keyb_pc(void);
/* the key held repeated when it is time: ms until the next, -1 none held */
int64_t keyb_repeat(int64_t now, keyb_fn key);

/* the mice: their fds into out (max), how many; their events read: moved by dx, dy (screen's axes), the buttons now (bit 0
 * left, bit 1 right), the wheel turned (lines, down or right positive; across: the horizontal one) */
int     mouse_open(int *out, int max);
void    mouse_read(void (*moved)(int dx, int dy), void (*buttons)(int b), void (*wheel)(int lines, int across));
/* the screen's size, for absolute pointers (tablets) */
void    mouse_screen(unsigned w, unsigned h);

#endif
