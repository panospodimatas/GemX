/* GemX -- the Desktop's test interface: the bare-metal edition's (G6b, design.md D72).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * DESKTOP.PRG /T makes the shared memory DESKTOP (SHM:DESKTOP, C9b5a; the bare-metal edition's
 * "*DESKTOP", every session's name, D70) and keeps in it where it drew what, and what it did, for its gate's
 * viewer (tests/g6/desktest.c); HELLO.PRG, a program it starts, notes
 * itself there too.  The viewer sets quit to end them.
 */
#ifndef DESKSHM_H
#define DESKSHM_H

#include <stdint.h>

#define DESK_SHM        "DESKTOP"
#define DESK_ICONS      24
#define DESK_ITEMS      16

struct desk_rect {
    int16_t x, y, w, h;
};

struct desk_icon {
    struct desk_rect r;                     /* the icon's image, 32x32 */
    int16_t kind, sel;                      /* ICON_*; selected */
    char name[40];
};

struct desk_shm {
    volatile int32_t ready, quit;
    int16_t screen_w, screen_h;
    struct desk_rect work;                  /* wind_get(0, WF_WORKXYWH) after it set it */
    struct desk_rect title;                 /* the menu bar's first title, Desk (D123) */
    struct desk_rect about;                 /* Desk's About item */
    struct desk_rect dock;                  /* the dock's panel */
    struct desk_rect dock_icon[8];          /* its icons, 32x32 */
    int32_t dock_running[8];                /* an application's running mark shown (G6b3) */
    struct desk_rect label;                 /* the name shown over one, 0 none */
    int32_t ndock, hover;                   /* the icon the mouse is over, -1 none */
    int32_t nicons;
    struct desk_icon icon[DESK_ICONS];      /* the desktop's: drives, the trash, ~/Desktop/'s */
    int32_t redraws;                        /* WM_REDRAW for the desktop */
    /* its top folder window */
    int32_t window, opened, closed, nitems, fulled;
    struct desk_rect win_cur, win_work;
    char path[128];
    struct desk_icon item[DESK_ITEMS];
    int32_t started;                        /* programs started */
    int32_t about_shown;                    /* About GemX: 1 shown, 2 closed */
    int32_t shown;                          /* File/Show contents chosen (G6b3) */
    int32_t drops, moved, copied, trashed, emptied, trash_full;    /* G6b4's */
    int32_t dock_clicks, top_mine;          /* the π clicked; a window of its own on top after */
    /* G6b5's: installing and removing (D74) */
    volatile int32_t asking, asked;         /* the machine's question shown; answered */
    char question[96];
    struct desk_rect ask_box;
    int32_t installed, removed, data_removed, declined, refused, not_app;
    int32_t closed_after;                   /* /Applications/ closed again after: 1 yes, 2 no */
    /* G6c2's: Options/Appearance (D73) */
    struct desk_rect options, appear_item, appear_ok, appear_light, appear_dark;
    struct desk_rect file;              /* File's title, after Desk (D83, D123) */
    struct desk_rect appear_btn[8];
    char appear_name[8][24];
    int32_t appear_n, appearance, appear_done;
    struct desk_rect accent_btn[10];        /* G7d's: its accents, "" the theme's own */
    char accent_name[10][8];
    /* G7d's: Options/Language and keyboard (D75) */
    struct desk_rect lang_item, lang_ok, lang_btn[8], kbd_btn[12];
    char lang_name[8][4], kbd_name[12][9];
    int32_t lang_n, kbd_n, lang_shown, lang_done;
    /* HELLO.PRG's */
    volatile int32_t hello;                 /* 1 running, its window open; 2 ended */
    struct desk_rect hello_win;
    char hello_dir[128];                    /* its current folder at its start */
    volatile int32_t hello_starts, hello_running;   /* how often started; how many run (G6b3) */
    char hello_arg[128];                    /* the last one's argument, a document */
    volatile int32_t hello_quit;            /* the gate's: every HELLO.PRG to end, the desktop not (G6b5) */
    char icons[16];                         /* the icon theme loaded: GEM\ICONS\<icons>\ (D100) */
    /* the Settings window (D103): Options/Settings, its categories, Locale's popups, Keyboard's layouts */
    struct desk_rect settings_item, set_cat[8], set_locale, set_try, set_close;
    struct desk_rect set_name, set_nameset, set_scrmode;        /* Network's name and Set, Screen's mode (D108) */
    char set_sample[400], set_cps[300], set_try_text[40];
    volatile int32_t set_open, set_shown, set_done, set_page;
    /* Keyboard (D104): the layouts there are, the person's, the arrows (add, remove, up, down) */
    struct desk_rect set_avail[12], set_mine[12], set_kbtn[4];
    char set_avail_name[12][9], set_mine_name[12][9], set_keyboards[80];
    volatile int32_t set_avail_n, set_mine_n;
    char menu_file[48];                     /* File's title in the Desktop's words now (D105) */
    volatile int32_t lang_changes;          /* AP_LANG's taken */
    struct desk_rect set_pop;               /* a popup's list while it is up: n names, 16 high each */
    volatile int32_t set_pop_n, set_pop_shown;
    struct desk_rect queue_item;            /* Options' Print queue (D123) */
    struct desk_rect view;                  /* View's title (D128) */
    volatile int32_t nwin;                  /* folder windows open */
    struct desk_rect queue_row0, queue_cancel;  /* its window's first row and Cancel job, on the screen */
    volatile int32_t queue_shown, queue_rows;   /* opened; the jobs shown */
    char queue_note[160];                   /* the line under them: the chosen job's error */
    /* B14b: Appearance's editor and terminal font (its button; the selector shown) and colour schemes */
    struct desk_rect appear_font, colors_btn[10];
    char colors_name[10][32];
    volatile int32_t colors_n, fonts_shown;
};

#endif
