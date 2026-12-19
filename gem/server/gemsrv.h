/* GemX -- GEM.PRG's own: between its files (the bare-metal edition's G5e, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMSRV_H
#define GEMSRV_H

#include <stdint.h>
#include "gemshm.h"

/* gem.c */
extern struct gem_state *gs;
extern short vh;                            /* the screen's workstation, the server's */
void gem_answer(int i);
int gem_alive(int i);
int64_t gem_now(void);
void gem_message(int to, const int16_t m[8]);   /* into a program's queue, 16 bytes */
void gem_cursor_off(void);                  /* around the server's own drawing */
void gem_cursor_on(void);
int gem_start(const char *path, const char *tail);  /* a program beside the others: 1 started */
int gem_start_in(const char *path, const char *tail, const char *in);   /* ... in the folder in (C9b5d) */
extern int gem_start_parent;                /* the slot starting the next (shel_write), 0 GEM.PRG */

/* wind.c: the windows and the screen manager */
void wind_init(int w, int h);
int wind_call(int i);                       /* a wind_* call: 1 answered, 0 held */
int wind_press(int16_t x, int16_t y);       /* a button pressed there: 1 the screen manager's */
void wind_motion(int16_t x, int16_t y);
int wind_release(void);                     /* the buttons let go: 1 a drag of its ended */
void wind_gone(int i);                      /* a program gone: its windows and locks */
void wind_refocus(void);            /* C9b6c: the focus the top window's owner's */
void wind_redraw_area(int16_t x, int16_t y, int16_t w, int16_t h);   /* FMD_FINISH's: drawn again */
int gem_is_acc(int i);              /* C9b6c: slot i a desk accessory GEM.PRG started */
int wind_focus(void);                       /* the top window's owner, -1 none */
int wind_desk_at(int16_t x, int16_t y);     /* a press there the desktop's owner's: it, else -1 */
int wind_desk_owner(void);                  /* WF_NEWDESK's program, -1 none */
int wind_work_owner(int16_t x, int16_t y);  /* a press there in the top window's work: its owner, else -1 */
void gem_screen_hold(int on);               /* X11e: a program holds the screen: the copier waits */
int wind_mouse_owner(void);
int wind_wheel(int16_t x, int16_t y, int lines, int across, int16_t kstate);   /* the wheel: its window's owner, -1 none */
int wind_update_owner(void);                /* BEG_UPDATE's holder, -1 none (0 the server) */                 /* BEG_MCTRL's holder, -1 none */
int wind_hold(int on);                      /* the screen the server's (a menu open): 1 had */
int wind_app(int who, int16_t what, int16_t *out);  /* appl_control's: 1 done */
void wind_redraw_screen(void);              /* everything drawn again (a new theme, G6c) */

/* menu.c: the menu bar */
void menu_init(void);
const char *gem_lang_inf(void);            /* the person's LANG.INF, $HOME/.config/gemx's (N8d) */
int menu_call(int i);                       /* menu_bar, menu_register: 1 answered */
void menu_motion(int16_t x, int16_t y);
extern int gem_quit;                        /* shel_write(SHW_SHUTDOWN) asked (D128) */
extern int16_t gem_focus_was[];             /* each slot's: the focus before its appl_init (D123) */
int menu_press(int16_t x, int16_t y);       /* a press: 1 the menu's */
int menu_accel(int slot, int16_t key, int16_t ks);   /* a key that is an item's: it chosen, 1 (D130) */
void menu_released(void);                   /* the buttons up: a choice made with a press told */
int menu_escape(int16_t key);       /* Escape while a menu is down: it closed, 1 (the key no program's) */
int menu_owner(void);                       /* the menu bar's owner, -1 none */
int menu_raise(int p);                      /* p's bar shown (APC_TOP): 1, 0 none */
void menu_gone(int i);
void menu_redraw(void);                     /* the bar drawn again */
void menu_desk_changed(void);               /* the desktop's owner changed: the bar's first title again */
void menu_keyb_tick(void);                  /* the keyboard in force at the bar's right, again if changed (D104) */

/* shel.c: the scrap, the shell's buffer, programs started (G5g1) */
int shel_call(int i);                       /* 1 answered */

#endif
