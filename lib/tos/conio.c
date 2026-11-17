/* OpenTOS -- <conio.h>, Turbo C's console (C9b6e), over OpenTOS's: VT52's
 * codes out by Cconout, the keys by Crawcin and Cconis.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <conio.h>
#include <osbind.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

int directvideo = 1;
int _wscroll = 1;
int (*__conio_gem_key)(int take);
void (*__conio_gem_idle)(void);

static struct {
    int left, top, right, bottom;           /* the window, 1-based, the screen's */
    int x, y;                               /* the cursor, the window's */
    int attr, normattr;
    int pending;                            /* a key's scan code, after getch's 0 */
    int unget;                              /* ungetch's, -1 none */
} C = { 1, 1, 80, 25, 1, 1, 0x07, 0x07, -1, -1 };

static void out(int c)
{
    Cconout(c & 0xFF);
}

static void esc(int c)
{
    out(27);
    out(c);
}

static void place(void)
{
    esc('Y');
    out(32 + C.top - 1 + C.y - 1);
    out(32 + C.left - 1 + C.x - 1);
}

void clrscr(void)
{
    if (C.left == 1 && C.top == 1 && C.right == 80 && C.bottom == 25) {
        esc('E');                           /* the whole screen, the cursor home */
    } else {
        for (int y = 1; y <= C.bottom - C.top + 1; y++) {
            C.x = 1, C.y = y;
            place();
            for (int x = C.left; x <= C.right; x++)
                out(' ');
        }
    }
    C.x = C.y = 1;
    place();
}

void clreol(void)
{
    esc('K');
}

void delline(void)
{
    esc('M');
}

void insline(void)
{
    esc('L');
}

void gotoxy(int x, int y)
{
    if (x < 1 || y < 1 || x > C.right - C.left + 1 || y > C.bottom - C.top + 1)
        return;
    C.x = x, C.y = y;
    place();
}

int wherex(void)
{
    return C.x;
}

int wherey(void)
{
    return C.y;
}

void window(int left, int top, int right, int bottom)
{
    if (left < 1 || top < 1 || right > 80 || bottom > 25 || left > right || top > bottom)
        return;
    C.left = left, C.top = top, C.right = right, C.bottom = bottom;
    gotoxy(1, 1);
}

/* the PC's sixteen colours as VT52's pens: OpenTOS numbers its pens as the PC does its colours */
void textcolor(int c)
{
    C.attr = (C.attr & 0xF0) | (c & 0x0F);
    esc('b');
    out(c & 0x0F);
}

void textbackground(int c)
{
    C.attr = (C.attr & 0x0F) | ((c & 0x07) << 4);
    esc('c');
    out(c & 0x07);
}

void textattr(int a)
{
    textcolor(a & 0x0F);
    textbackground((a >> 4) & 0x07);
}

void highvideo(void)
{
    textcolor((C.attr & 0x0F) | 0x08);
}

void lowvideo(void)
{
    textcolor(C.attr & 0x07);
}

void normvideo(void)
{
    textattr(C.normattr);
}

void textmode(int mode)
{
    (void)mode;
    C.left = C.top = 1, C.right = 80, C.bottom = 25;
    normvideo();
    clrscr();
}

void gettextinfo(struct text_info *t)
{
    t->winleft = (unsigned char)C.left, t->wintop = (unsigned char)C.top;
    t->winright = (unsigned char)C.right, t->winbottom = (unsigned char)C.bottom;
    t->attribute = (unsigned char)C.attr, t->normattr = (unsigned char)C.normattr;
    t->currmode = C80;
    t->screenheight = 25, t->screenwidth = 80;
    t->curx = (unsigned char)C.x, t->cury = (unsigned char)C.y;
}

void _setcursortype(int t)
{
    esc(t == _NOCURSOR ? 'f' : 'e');
}

int kbhit(void)
{
    if (C.unget >= 0 || C.pending >= 0)
        return 1;
    if (__conio_gem_key)
        return __conio_gem_key(0);
    return Cconis() != 0;
}

/* a key: its character, or 0 and then its scan code (Turbo C's) */
int getch(void)
{
    int k;
    if (C.unget >= 0) {
        k = C.unget;
        C.unget = -1;
        return k;
    }
    if (C.pending >= 0) {
        k = C.pending;
        C.pending = -1;
        return k;
    }
    if (__conio_gem_key) {
        int ax = __conio_gem_key(1);        /* scan << 8 | ASCII */
        if (ax & 0xFF)
            return ax & 0xFF;
        C.pending = (ax >> 8) & 0xFF;
        return 0;
    }
    long r = Crawcin();                     /* scan << 16 | ASCII */
    if (r & 0xFF)
        return (int)(r & 0xFF);
    C.pending = (int)((r >> 16) & 0xFF);
    return 0;
}

int getche(void)
{
    int c = getch();
    if (c)
        putch(c);
    return c;
}

int ungetch(int c)
{
    if (C.unget >= 0)
        return -1;
    C.unget = c & 0xFF;
    return c;
}

int putch(int c)
{
    out(c);
    if (c == '\r')
        C.x = 1;
    else if (c == '\n')
        C.y = C.y < C.bottom - C.top + 1 ? C.y + 1 : C.y;
    else if (c == '\b')
        C.x = C.x > 1 ? C.x - 1 : 1;
    else if (++C.x > C.right - C.left + 1) {
        C.x = 1;
        C.y = C.y < C.bottom - C.top + 1 ? C.y + 1 : C.y;
    }
    return c;
}

int cputs(const char *s)
{
    int c = 0;
    while (*s)
        c = putch((unsigned char)*s++);
    return c;
}

int cprintf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    cputs(buf);
    return n;
}

/* buf[0] the room, buf[1] the length read, the line from buf + 2 (Turbo C's) */
char *cgets(char *buf)
{
    int max = (unsigned char)buf[0], n = 0;
    for (;;) {
        int c = getch();
        if (c == '\r' || c == '\n')
            break;
        if (c == 0) {
            getch();
            continue;
        }
        if (c == '\b') {
            if (n) {
                n--;
                cputs("\b \b");
            }
            continue;
        }
        if (n + 1 < max) {
            buf[2 + n++] = (char)c;
            putch(c);
        }
    }
    buf[2 + n] = 0;
    buf[1] = (char)n;
    return buf + 2;
}

/* ms milliseconds: a BGI window's idle time is its own (its picture shown, its events) */
void delay(unsigned ms)
{
    struct timespec end, now;
    clock_gettime(CLOCK_MONOTONIC, &end);
    end.tv_sec += ms / 1000;
    end.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (end.tv_nsec >= 1000000000L)
        end.tv_sec++, end.tv_nsec -= 1000000000L;
    for (;;) {
        if (__conio_gem_idle)
            __conio_gem_idle();
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (now.tv_sec > end.tv_sec || (now.tv_sec == end.tv_sec && now.tv_nsec >= end.tv_nsec))
            return;
        struct timespec t = { 0, 10000000L };       /* 10 ms */
        nanosleep(&t, NULL);
    }
}
