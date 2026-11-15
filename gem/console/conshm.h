/* OpenTOS -- the console window's test interface (G6b2, design.md D72).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * CONSOLE.PRG /T makes the shared memory "*CONSOLE" (every session's name,
 * D70) and keeps in it its window, its cells' characters as they are and
 * what it did, for the Desktop's gate (tests/g6/desktest.c).
 */
#ifndef CONSHM_H
#define CONSHM_H

#include <stdint.h>

#define CON_SHM         "*CONSOLE"
#define CON_COLS        160
#define CON_ROWS        60

struct con_shm {
    volatile int32_t ready, ended;          /* its window open; its program ended (2: and the window gone) */
    int16_t win_x, win_y, win_w, win_h;     /* the window's work area */
    int32_t cols, rows, cx, cy;             /* its size in cells; the cursor */
    int32_t bytes, keys, exit_code;         /* read from the program; keys sent to it; how it ended */
    char program[128];
    char text[CON_ROWS][CON_COLS + 1];      /* each row's characters, ASCII ('?' others) */
    int32_t mouse_on, mouse_feeds;          /* the program asked for the mouse (D136); the states given it */
    uint8_t pen_fg[CON_ROWS][CON_COLS];     /* each cell's pens (D136): the VDI's colour numbers */
    uint8_t pen_bg[CON_ROWS][CON_COLS];
};

#endif
