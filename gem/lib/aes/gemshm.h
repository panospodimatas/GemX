/* GemX -- GEM's shared state: GEM.PRG and each program's libaes and
 * libvdi (N6a; the bare-metal edition's G5, D41, D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG makes it (a memfd) and gives it to each program as it connects
 * to the server's socket (D16, gemsys.c), with the program's slot.  A
 * call that needs the server goes in the program's slot -- its opcode,
 * its words, what its pointers pointed to -- the slot's state set to
 * GEM_ASKED and a byte sent on the socket; the server answers in the
 * slot, sets GEM_ANSWERED and sends a byte back.  A call the server
 * cannot answer yet (appl_read with too little in the queue, an event not
 * come) it holds, GEM_HELD, until it can.  No pointers: each process maps
 * it where it may.  A program's connection closing frees its slot.
 *
 * The mouse and the keys are the server's: it publishes where the mouse
 * is, its buttons and the shift keys here; a program's libvdi reads them,
 * and asks the server for the one cursor's changes through cur_seq -- set
 * what it wants, raise cur_seq, wake the server, wait for cur_done to
 * reach it.
 */
#ifndef GEMSHM_H
#define GEMSHM_H

#include <stdint.h>

#define GEM_SOCKET_PATH "/run/gem/socket"     /* GEM.PRG's (D16; INIT makes the folder, the user's) */
#define GEM_SHM         "GEM"
#define GEM_MAGIC       "GEMAES2"
#define GEM_ASK         "GEM ASK"           /* the server's semaphore */
#define GEM_CLAIM       "GEM CLAIM"         /* a mutex: taking a free slot */
#define GEM_ANSWER      "GEM ANSWER %02d"   /* a slot's event, the program's own */
#define GEM_SLOTS       64                  /* slot 0 the server's own */
#define GEM_DATA        4096
#define SHEL_DEFDIR_MAX 256                 /* shel_write's SW_DEFDIR: the folder, the data's last bytes (C9b5d) */
#define GEM_QUEUE       1024                /* a program's messages, bytes */
#define GEM_KEYS        32                  /* a program's keys not yet taken */

enum { GEM_FREE, GEM_IDLE, GEM_ASKED, GEM_HELD, GEM_ANSWERED };

struct gem_slot {
    volatile int32_t state;
    int32_t          pid;                   /* the program's process */
    char             name[9];               /* appl_find's: 8 characters, blanks after */
    char             title[40];             /* the program's file name, whole, for its menu bar's first title (D127) */
    int16_t          type;                  /* APP_* */
    int16_t          search;                /* appl_search's place */
    /* the call */
    int16_t          op;
    int16_t          intin[16];
    int16_t          intout[16];
    int32_t          ndata;
    uint8_t          data[GEM_DATA];
    /* the messages for it: a ring of bytes */
    uint32_t         qhead, qlen;
    uint8_t          queue[GEM_QUEUE];
    /* its keys, and a held event's progress (G5b) */
    uint32_t         keys[GEM_KEYS];        /* the key word; above it the shift keys at its press */
    uint32_t         ukeys[GEM_KEYS];       /* N7j: each key's character as Unicode, 0 none (D19) */
    uint32_t         khead, klen;
    uint32_t         ukey;                  /* N7j: the Unicode of the key evnt_multi/evnt_keybd gave last */
    volatile int32_t cur_hide;              /* its share of gem_state's cur_hide, taken back when it ends: a program
                                             * gone with the cursor hidden (M_OFF, then a crash) no longer hides it */
    int16_t          ukey_word;             /* N7j: that key's word, to know it again (objc_edit) */
    uint32_t         pckeys[GEM_KEYS];      /* X15: each key's PC key, its Linux keycode, the modifiers above (PCK_*) */
    uint32_t         pckey;                 /* X15: the PC key of the key evnt_multi/evnt_keybd gave last (ot_key_pc) */
    int32_t          pc_wanted;             /* X15: the program asked for PC keys: the PC's own (F11, F12...) its too */
    int32_t          screen_own;            /* X15b: the screen the program's own (full screen): its drawing shown
                                             * as it is done, wind_update held or not (ot_screen_own) */
    int64_t          deadline;              /* MU_TIMER's, in the server's ms; -1 none */
    int64_t          first_click;           /* MU_BUTTON: when the first came; -1 none */
    int16_t          clicks;                /* MU_BUTTON: how many so far */
    int16_t          recording;             /* appl_trecord: events still wanted */
    int16_t          recorded;
};

struct gem_state {
    char             magic[8];              /* GEM_MAGIC */
    uint32_t         size;                  /* sizeof(struct gem_state) */
    int32_t          server;                /* GEM.PRG's process */
    uint32_t         width, height;         /* the screen */
    /* the mouse and the keys, as the server last saw them (G5b) */
    volatile int16_t mx, my, mbutton, kstate;
    volatile int16_t focus;                 /* the program the keys go to */
    volatile int16_t dclick;                /* evnt_dclick's speed, 0-4 */
    /* the one cursor: what programs ask for (G5b) */
    volatile int32_t cur_hide;              /* hidden while > 0: every v_hide_c's count */
    volatile uint32_t cur_seq, cur_done;    /* changes asked, changes made */
    volatile uint32_t form_seq;             /* cur_form changed */
    int16_t          cur_form[37];          /* vsc_form's 37 words */
    volatile int16_t form_owner;            /* the slot that set cur_form; when it ends, the arrow again */
    /* the appearance theme GEM.PRG chose, for every program's AES (G6c,
     * D73): its file, "" the built-in defaults; its accent */
    char             theme[160];
    char             theme_accent[16];
    int32_t          ask_handle;            /* the bare-metal edition: GEM.PRG's ASK, its own (G5a checks) */
    struct gem_slot  slot[GEM_SLOTS];
};

#endif
