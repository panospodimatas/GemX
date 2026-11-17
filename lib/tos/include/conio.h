/* OpenTOS -- <conio.h>: Turbo C's console (C9b6e; OpenTOS's, D30), over
 * OpenTOS's console: VT52 out (Cconout), the keys in (Crawcin, Cconis).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The screen is the console's, 80 by 25 in a console window; window()
 * keeps gotoxy's coordinates in it.  Colours are the PC's sixteen, as
 * OpenTOS's VT52 numbers its pens.  getch answers a key's character, and
 * for a key without one 0, then its scan code, as Turbo C's did.  While
 * a BGI window is open (<graphics.h>), the keys are the window's: BGI
 * sets the hooks below.  No DOS: OpenTOS has none, so no <dos.h>.
 */
#ifndef _CONIO_H_OPENTOS
#define _CONIO_H_OPENTOS

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __COLORS                            /* <graphics.h> has them too, as Turbo C's did */
#define __COLORS
enum COLORS {
    BLACK, BLUE, GREEN, CYAN, RED, MAGENTA, BROWN, LIGHTGRAY,
    DARKGRAY, LIGHTBLUE, LIGHTGREEN, LIGHTCYAN, LIGHTRED, LIGHTMAGENTA, YELLOW, WHITE
};
#endif
#define BLINK 128

enum text_modes { LASTMODE = -1, BW40 = 0, C40, BW80, C80, MONO = 7, C4350 = 64 };

#define _NOCURSOR       0
#define _SOLIDCURSOR    1
#define _NORMALCURSOR   2

struct text_info {
    unsigned char winleft, wintop, winright, winbottom;
    unsigned char attribute, normattr;
    unsigned char currmode;
    unsigned char screenheight, screenwidth;
    unsigned char curx, cury;
};

extern int directvideo;
extern int _wscroll;

void clrscr(void);
void clreol(void);
void delline(void);
void insline(void);
void gotoxy(int x, int y);
int wherex(void);
int wherey(void);
void window(int left, int top, int right, int bottom);
void textcolor(int c);
void textbackground(int c);
void textattr(int a);
void highvideo(void);
void lowvideo(void);
void normvideo(void);
void textmode(int mode);
void gettextinfo(struct text_info *t);
void _setcursortype(int t);
int getch(void);
int getche(void);
int kbhit(void);
int ungetch(int c);
int putch(int c);
int cputs(const char *s);
int cprintf(const char *fmt, ...);
char *cgets(char *buf);
void delay(unsigned ms);

/* C9b6e: while a BGI window is open, its keys (getch, kbhit) and its idle time (delay) are its own */
extern int (*__conio_gem_key)(int take);        /* 0: a key waiting?  1: the next key, scan << 8 | ASCII */
extern void (*__conio_gem_idle)(void);

#ifdef __cplusplus
}
#endif

#endif
