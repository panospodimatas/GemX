/* GemX -- GEM.PRG: the AES's server, a display service of its own (N6a,
 * plan D16; the bare-metal edition's G5, design.md D41, D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * N6a: the server listens on an AF_UNIX socket (gemsys.c,
 * GEM_SOCKET_PATH or $GEM_SOCKET), the one user's programs only
 * (getpeereid).  A connection is given a free slot and two memfds, the
 * shared state and the screen; its bytes are the calls' signals ('A'
 * asked, 'W' the cursor), and an answer is a byte back ('R').  The loop
 * waits on epoll: the socket, each connection,
 * the input posted (an eventfd), the next held time.  A connection that closes is its
 * program's end, appl_exit or not: its windows, its menu bar and its
 * locks go at once and its slot is free.
 *
 * N6b: the screen is shown on the display (display.c: DRM/KMS), the
 * screen the display's size; the tiles programs draw
 * in are copied to it from the loop, every 16 ms at most.
 *
 * N6c: the keys and the mouse are evdev's, read by the loop (keyb.c,
 * mouse.c): the keys as the ST's in the layout in force,
 * repeated as TOS's; the mouse given to the screen's VDI, which draws the
 * cursor and calls the vectors this sets.
 *
 * N6d: every program GEM.PRG starts (Pexec 100: posix_spawn) is
 * watched with a pidfd: when it ends it is reaped, the
 * program that started it with shel_write gets CH_EXIT (its ap_id, its
 * code), and /X's end and verdict count it -- no polling.  The desk
 * accessories are /System/GEM/share/accessories' programs.
 *
 * GEM [/X] [program [+argument ...] ...]
 *
 * Makes the shared memory GEM (gemshm.h) -- a slot for each program, slot
 * 0 its own -- with the semaphore programs wake it by and the mutex they
 * take a slot under (each program makes its own slot's event, which this
 * opens at its appl_init); starts the programs named, not waiting for
 * them -- each "+argument" after one on its command line -- or, when none
 * is named, the Desktop (/System/GEM/libexec/Desktop.axf/DESKTOP.PRG,
 * N6f); and answers
 * what the programs' AES.SLB asks.  With /X it ends when the programs it started have (the
 * gates'), failing if any of them did.  Only one runs: a second finds the
 * first and ends.
 *
 * G5a: the programs -- appl_init and appl_exit, appl_find, appl_search,
 * and messages between them, appl_write into a program's queue and
 * appl_read out of its own, held until there is enough.
 *
 * G5b: events.  The mouse is its own VDI.SLB's -- the screen's
 * workstation opened here, its thread reading HID$ and drawing the one
 * cursor, its button and movement vectors telling this; a thread of its
 * own reads the keys.  An evnt_multi is held until what it waits for
 * comes: a message, a key (the program with the focus: for now the last
 * to register), the buttons (the same), the mouse into or out of a
 * rectangle, a time.  The cursor's changes programs ask for (hidden,
 * shown, its form) are made here.  appl_trecord and appl_tplay record
 * and play the mouse, the buttons and the keys.
 *
 * G5f: the menu bar (menu.c), drawn with the object library linked in.
 *
 * G5g1: the scrap directory, the shell's buffer, programs started and
 * messages to all (shel.c); appl_control's windows (wind.c).
 *
 * G5e: the windows and the screen manager (wind.c): the desktop drawn at
 * the start, the frames, the redraws, the presses on frames; the keys and
 * the clicks the top window's owner's, the mouse BEG_MCTRL's holder's.
 *
 * Bare-metal edition (C9b4): its GEM.PRG, its DOS's calls its GEMDOS ones --
 * gem/lib/sys/gemsys.c's shared memory and events, Pexec 100 for a
 * program beside the others, Pwaitpid and Pkill for its end, Bconin and
 * Kbshift for the keys; its files under /usr/gem (the bare-metal edition's C:\SYSTEM).
 */
#include <dirent.h>
#include <limits.h>
#include <osbind.h>
#include <mintbind.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/time.h>
#include <threads.h>
#include <vdi.h>
#include "gemsrv.h"
#include "look.h"
#include "../lib/sys/gemsys.h"
#include "display.h"
#include "keyb.h"
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <sys/types.h>

#define APP_SYSTEM      0x01
#define APP_ACCESSORY   0x04
#define MU_KEYBD        0x01
#define MU_BUTTON       0x02
#define MU_M1           0x04
#define MU_M2           0x08
#define MU_MESAG        0x10
#define MU_TIMER        0x20
#define CH_EXIT         90                  /* <aes.h>'s: a program started has ended */

static void kid_seen(long pid, int apid);   /* N6d, below */

struct gem_state *gs;
static int conns[GEM_SLOTS];                /* each slot's connection, -1 none (gemsys.c) */
static int registered[GEM_SLOTS];           /* between its appl_init and appl_exit */
static int kq = -1;                         /* the loop's epoll (GemX) */
static int post_fd = -1;                    /* an eventfd: input posted from the VDI's thread */
#define INPUT_POSTED (-5)                   /* its epoll tag */

/* fd watched for reading, tagged who (and extra: a connection's fd, a program's pid) */
static void ep_add(int fd, int who, int extra)
{
    struct epoll_event e;
    memset(&e, 0, sizeof(e));
    e.events = EPOLLIN;
    e.data.u64 = (uint64_t)(uint32_t)extra << 32 | (uint32_t)who;
    epoll_ctl(kq, EPOLL_CTL_ADD, fd, &e);
}

/* The focus's clicks while it waited for no button, kept for its next
 * evnt_button, as GEM's AES keeps a button event for the mouse's owner
 * (its cda's buffer) rather than drop it: a program that asks just after
 * it was clicked (its evnt_button on its way here) has the click. One
 * event, the last: its clicks counted within the double click's time. */
static struct {
    int16_t clicks, buttons;                /* how many; the buttons pressed (or as asked) */
    int16_t pressed;                        /* the buttons that made the first */
    int64_t first;                          /* the first's time */
    uint32_t keys;                          /* the keys ever queued before it (click_order's) */
} pend[GEM_SLOTS];

/* The buttons that made a held MU_BUTTON's first click -- what an
 * evnt_multi asking with bclicks' bit 8 (any press, MagiC's way) gets back
 * as the buttons, not the state the double click's wait ended in: a click
 * let go within it reads as its button still (WinDom handles a click only
 * when the left button reads down). Asked GEM's way, the buttons are as
 * they are when it answers -- down still meaning a drag (the Desktop's) */
static int16_t click_buttons[GEM_SLOTS];

/* A held MU_BUTTON's click and the keys go to the program in the order they came: a key typed after it ends the wait
 * for a double click (the click is told at once, the key next), one typed before it goes first.  The click waited its
 * 230 ms and a key within them was told before it: Down just after a click in a list moved the tree that had the keys
 * (gates ax0, app14).  A menu's key, its item and the closer (order[]'s) wait for a click before them too.  Only a
 * press or a release that came, not buttons that are already as asked (on 0) */
static struct {
    int on;
    uint32_t keys;                          /* the keys ever queued before it */
} click_order[GEM_SLOTS];
short vh;                                   /* its own workstation: the cursor's, the frames' */

/* X11e: the kernel's dirty page beside a shadowed screen (include/ot/shadow.h's struct ot_dirty, the
 * VDI's vdi_dirty): its hold, while a program holds the screen, so that the copier shows a redraw
 * whole; NULL where the screen has no shadow */
static struct screen_dirty {
    uint32_t magic;
    uint16_t tile_w, tile_h, cols, rows;
    uint32_t hold;
    uint32_t direct;
} *screen_dirty;

void gem_screen_hold(int on)
{
    static uint32_t seq;

    if (!screen_dirty)
        return;
    if (on && !++seq)
        seq = 1;
    __atomic_store_n(&screen_dirty->hold, on ? seq : 0, __ATOMIC_RELEASE);
}

/* The time in ms: the DOS's clock, a hundredth of a second its step. */
static int64_t now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (int64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
}

static void answer(int i)
{
    __atomic_store_n(&gs->slot[i].state, GEM_ANSWERED, __ATOMIC_RELEASE);
    gemsys_answer(conns[i]);                /* its connection's byte */
}

static int alive(int i)
{
    return i >= 0 && i < GEM_SLOTS && (i == 0 || registered[i]);
}

/* ---- for wind.c ------------------------------------------------------------------ */

void gem_answer(int i)
{
    answer(i);
}

int gem_alive(int i)
{
    return alive(i);
}

int64_t gem_now(void)
{
    return now_ms();
}

static void try_read(int i);
static void try_event(int i);
static int buttons_wanted(const int16_t *intin, int16_t b);

/* a message into a program's queue, as appl_write puts one: 16 bytes */
#ifndef WM_REDRAW
#define WM_REDRAW       20
#endif
#ifndef MN_SELECTED
#define MN_SELECTED     10
#endif
#ifndef WM_CLOSED
#define WM_CLOSED       22
#endif

/* What the user chose with a menu (its key or the mouse) or a window's closer, and the keys typed before and after it, go
 * to the program in the order they came.  Messages and keys wait in rings of their own and evnt_multi gives the oldest of
 * each, so in a busy program Ctrl+S was there before the letters typed ahead of it: Notepad saved a file without them
 * (gate app14).  For each such message waiting: its place in the bytes ever queued, and the keys ever queued before it.
 * (Here, not in struct gem_slot: the programs' AES knows that one's layout.) */
#define MARKS           32
static struct {
    uint32_t taken, keys;                   /* the messages' bytes and the keys the program has had */
    struct { uint32_t at, keys; int click; } m[MARKS];  /* click: one came before it and waits still */
    int n;
} order[GEM_SLOTS];

/* n bytes of the messages gone to the program: the marks of those forgotten */
static void order_taken(int i, uint32_t n)
{
    order[i].taken += n;
    int gone = 0;
    while (gone < order[i].n && (int32_t)(order[i].m[gone].at - order[i].taken) < 0)
        gone++;
    order[i].n -= gone;
    memmove(order[i].m, order[i].m + gone, (size_t)order[i].n * sizeof(order[i].m[0]));
}

/* the click before them is told, or lost to a later one */
static void order_clicked(int i)
{
    for (int k = 0; k < order[i].n; k++)
        order[i].m[k].click = 0;
}

/* the next message a choice made after a click that still waits: that first */
static int order_click_first(int i)
{
    return order[i].n && order[i].m[0].at == order[i].taken && order[i].m[0].click;
}

/* the next message a choice made after keys that still wait: those first */
static int order_key_first(int i)
{
    return order[i].n && order[i].m[0].at == order[i].taken && (int32_t)(order[i].m[0].keys - order[i].keys) > 0;
}

/* a choice made before the next key still waits: that first */
static int order_message_first(int i)
{
    return order[i].n && (int32_t)(order[i].m[0].keys - order[i].keys) <= 0;
}

void gem_message(int to, const int16_t m[8])
{
    if (!alive(to) || to == 0 || GEM_QUEUE - gs->slot[to].qlen < 16)
        return;
    struct gem_slot *d = &gs->slot[to];
    /* a window's WM_REDRAW while one of the server's for it waits: that one made the rectangle of both, as TOS's
     * AES merges them -- not two redraws of the same part (a program inverting its selection in each) */
    if (m[0] == WM_REDRAW && m[1] == 0 && d->qlen % 16 == 0)   /* (whole messages only: appl_write's any length) */
        for (uint32_t at = 0; at + 16 <= d->qlen; at += 16) {
            int16_t q[8];
            uint8_t *qb = (uint8_t *)q;
            for (uint32_t k = 0; k < 16; k++)
                qb[k] = d->queue[(d->qhead + at + k) % GEM_QUEUE];
            if (q[0] != WM_REDRAW || q[1] != 0 || q[3] != m[3])
                continue;
            int x0 = q[4] < m[4] ? q[4] : m[4], y0 = q[5] < m[5] ? q[5] : m[5];
            int x1 = q[4] + q[6] > m[4] + m[6] ? q[4] + q[6] : m[4] + m[6];
            int y1 = q[5] + q[7] > m[5] + m[7] ? q[5] + q[7] : m[5] + m[7];
            q[4] = (int16_t)x0, q[5] = (int16_t)y0, q[6] = (int16_t)(x1 - x0), q[7] = (int16_t)(y1 - y0);
            for (uint32_t k = 0; k < 16; k++)
                d->queue[(d->qhead + at + k) % GEM_QUEUE] = qb[k];
            try_event(to);
            return;
        }
    const uint8_t *b = (const uint8_t *)m;
    for (uint32_t k = 0; k < 16; k++)
        d->queue[(d->qhead + d->qlen + k) % GEM_QUEUE] = b[k];
    if ((m[0] == MN_SELECTED || m[0] == WM_CLOSED) && order[to].n < MARKS) {
        order[to].m[order[to].n].at = order[to].taken + d->qlen;
        order[to].m[order[to].n].click = (d->clicks > 0 && click_order[to].on) || pend[to].clicks > 0;
        order[to].m[order[to].n++].keys = order[to].keys + d->klen;
    }
    d->qlen += 16;
    try_read(to);
    try_event(to);
}

void gem_cursor_off(void)
{
    v_hide_c(vh);
}

void gem_cursor_on(void)
{
    v_show_c(vh, 1);
}

/* ---- the input: from VDI.SLB's thread and the keys' ------------------------------ */

struct input {
    int16_t kind, a, b, c;                  /* 1 buttons (a); 2 the mouse (a, b); 3 a key (a, kstate b); 4 the wheel
                                             * (lines a, down or right positive; b 1 the horizontal one) */
    uint32_t pc;                            /* X15: a key's PC key (ot_key_pc), 0 none */
};

static struct input inq[256];
static unsigned inq_head, inq_len;
static mtx_t inq_lock;

static void post_pc(int16_t kind, int16_t a, int16_t b, int16_t c, uint32_t pc)
{
    mtx_lock(&inq_lock);
    if (inq_len < 256)
        inq[(inq_head + inq_len++) % 256] = (struct input){ kind, a, b, c, pc };
    mtx_unlock(&inq_lock);
    if (post_fd >= 0) {                     /* the loop woken */
        uint64_t one = 1;
        (void)write(post_fd, &one, sizeof(one));
    }
}

static void post(int16_t kind, int16_t a, int16_t b, int16_t c)
{
    post_pc(kind, a, b, c, 0);
}

static int (*old_butv)(int);
static void (*old_motv)(short *, short *);

static int my_butv(int b)
{
    post(1, (int16_t)b, 0, 0);
    return old_butv(b);
}

static void my_motv(short *x, short *y)
{
    old_motv(x, y);
    post(2, *x, *y, 0);
}

/* the wheel (evdev's, mouse_read): after the moves before it, which the VDI has posted already */
static void wheel_turned(int lines, int across)
{
    post(4, (int16_t)(lines < -999 ? -999 : lines > 999 ? 999 : lines), (int16_t)across, 0);
}

/* The US keyboard's ST scan codes, by character (HID.DRV's; G7 the
 * others): GEM's key word is the scan code over the character. */
static unsigned scan_of(unsigned c)
{
    static const char rows[][2][14] = {
        { "1234567890-=", "!@#$%^&*()_+" }, { "qwertyuiop[]", "QWERTYUIOP{}" },
        { "asdfghjkl;'`", "ASDFGHJKL:\"~" }, { "zxcvbnm,./", "ZXCVBNM<>?" },
    };
    static const unsigned first[] = { 0x02, 0x10, 0x1E, 0x2C };
    for (unsigned r = 0; r < 4; r++)
        for (unsigned s = 0; s < 2; s++) {
            const char *p = strchr(rows[r][s], (int)c);
            if (c && p)
                return first[r] + (unsigned)(p - rows[r][s]);
        }
    switch (c) {
    case '\\': case '|': return 0x2B;
    case ' ': return 0x39;
    case '\r': return 0x1C;
    case 8: return 0x0E;
    case 9: return 0x0F;
    case 0x1B: return 0x01;
    }
    if (c >= 1 && c <= 26)                  /* Ctrl-letters */
        return scan_of(c - 1 + 'a');
    return 0;
}

static int keys_thread(void *arg)
{
    (void)arg;
    gemsys_keyb_shift_state(1);
    for (;;) {
        /* Bare-metal edition: the console's key as TOS gives it, its scan code in bits
         * 16-23 (one from the table when it has none), the shift keys as they
         * were at its press in 24-31 -- read after, a quick Ctrl+End reached a
         * busy program as End */
        long k = Bconin(2);
        unsigned c = (unsigned)k & 0xFF, sc = (unsigned)(k >> 16) & 0xFF;
        unsigned key = (sc ? sc : c ? (unsigned)scan_of(c) : 0) << 8 | c;
        short ks = (short)((k >> 24) & 0x0F);
        post(3, (int16_t)key, ks, 0);
    }
    return 0;
}

/* ---- the messages ---------------------------------------------------------------- */

/* A held appl_read answered, if its program's queue now has enough. */
static void try_read(int i)
{
    struct gem_slot *s = &gs->slot[i];
    if (s->state != GEM_HELD || s->op != 11)
        return;
    uint32_t n = (uint16_t)s->intin[1];
    if (s->qlen < n)
        return;
    for (uint32_t k = 0; k < n; k++)
        s->data[k] = s->queue[(s->qhead + k) % GEM_QUEUE];
    s->qhead = (s->qhead + n) % GEM_QUEUE;
    s->qlen -= n;
    order_taken(i, n);
    s->intout[0] = 1;
    answer(i);
}

/* ---- events -------------------------------------------------------------------- */

static int inside(int16_t x, int16_t y, const int16_t *r)
{
    return x >= r[0] && y >= r[1] && x < r[0] + r[2] && y < r[1] + r[3];
}

/* A held evnt_multi answered, if any of what it waits for has come:
 * intout as GEM's -- which, the mouse, the buttons, the shift keys, the
 * key, the clicks -- and a message's 16 bytes in data. */
static void try_event(int i)
{
    struct gem_slot *s = &gs->slot[i];
    if (s->state != GEM_HELD || s->op != 25)
        return;
    int16_t f = s->intin[0], which = 0, key = 0, kstate = gs->kstate;
    int64_t t = now_ms();
    int click = (f & MU_BUTTON) && s->clicks > 0 && click_order[i].on, click_key = click && (f & MU_KEYBD) && s->klen;
    int key_first = click_key && (int32_t)(click_order[i].keys - order[i].keys) > 0;
    int click_message = click && (f & MU_MESAG) && s->qlen >= 16 && order_click_first(i);
    int click_first = !key_first && (click_key || click_message);
    if ((f & MU_MESAG) && s->qlen >= 16 && !click_message && !((f & MU_KEYBD) && s->klen && order_key_first(i))) {
        for (int k = 0; k < 16; k++)
            s->data[k] = s->queue[(s->qhead + (uint32_t)k) % GEM_QUEUE];
        s->qhead = (s->qhead + 16) % GEM_QUEUE;
        s->qlen -= 16;
        order_taken(i, 16);
        which |= MU_MESAG;
    }
    if ((f & MU_KEYBD) && s->klen && !click_first && !((f & MU_MESAG) && order_message_first(i))) {
        key = (int16_t)s->keys[s->khead];
        kstate = (int16_t)(s->keys[s->khead] >> 16);  /* the shift keys at its press, not now */
        s->ukey = s->ukeys[s->khead];                   /* N7j: its character, Unicode (ot_key_unicode) */
        s->ukey_word = key;
        s->pckey = s->pckeys[s->khead];                 /* X15: its PC key (ot_key_pc) */
        s->khead = (s->khead + 1) % GEM_KEYS;
        s->klen--;
        order[i].keys++;
        which |= MU_KEYBD;
    }
    if ((f & MU_M1) && inside(gs->mx, gs->my, s->intin + 5) != (s->intin[4] != 0))
        which |= MU_M1;
    if ((f & MU_M2) && inside(gs->mx, gs->my, s->intin + 10) != (s->intin[9] != 0))
        which |= MU_M2;
    if ((f & MU_BUTTON) && s->clicks > 0 && !key_first) {
        int wanted = (s->intin[1] & 0xFF) < 1 ? 1 : (s->intin[1] & 0xFF);
        int ms = 150 + (4 - gs->dclick) * 80;   /* the double click's time, by evnt_dclick's speed */
        if (s->clicks >= wanted || click_first || t - s->first_click >= ms)
            which |= MU_BUTTON;
        if ((which & MU_BUTTON) && getenv("GEMTRACE_INPUT"))
            printf("GEM: slot %d: %d clicks (%d wanted) after %lld ms of %d\n", i, s->clicks, wanted,
                   (long long)(t - s->first_click), ms), fflush(stdout);
    }
    if ((f & MU_TIMER) && s->deadline >= 0 && t >= s->deadline)
        which |= MU_TIMER;
    if (!which)
        return;
    if (which & MU_BUTTON)
        order_clicked(i);
    s->intout[0] = which;
    s->intout[1] = gs->mx;
    s->intout[2] = gs->my;
    s->intout[3] = (which & MU_BUTTON) && (s->intin[1] & 0x100) ? click_buttons[i] : gs->mbutton;
    s->intout[4] = kstate;
    s->intout[5] = key;
    s->intout[6] = (which & MU_BUTTON) ? s->clicks : 0;
    if ((f & MU_BUTTON) && !(which & MU_BUTTON) && s->clicks > 0) {
        /* a click still being counted when something else answered (a
         * timer before the double click's time ran out): kept for the next
         * evnt_multi, not lost (G5g2: a window dialog's loop, clicks 2 and
         * a timer of 100 ms, lost every click) */
        pend[i].clicks = s->clicks;
        pend[i].buttons = (s->intin[1] & 0x100) ? click_buttons[i] : s->intin[3];   /* the button pressed: the
                                                   next press counted with it (any button asked for: not the mask) */
        pend[i].pressed = click_buttons[i];
        pend[i].first = s->first_click;
        pend[i].keys = click_order[i].keys;
    }
    answer(i);
}

/* The buttons b as an evnt_button/evnt_multi asks for them: (b & mask)
 * equal to the state -- or, bit 8 of its clicks set (MagiC's, N.AES's,
 * TOS 4's), NOT equal: with a state of 0, any button pressed (WinDom's
 * 258, 3, 0). Its clicks are the low byte. */
static int buttons_wanted(const int16_t *intin, int16_t b)
{
    int16_t mask = intin[2], want = intin[3];
    return (intin[1] & 0x100) ? (b & mask) != want : (b & mask) == want;
}

/* A button change: a click for the focus's held MU_BUTTON when the
 * buttons it watches become as it wants them. */
static void button(int16_t b)
{
    int16_t was = gs->mbutton;
    gs->mbutton = b;
    if (getenv("GEMTRACE_INPUT"))           /* each change of the buttons, where, and who has the mouse */
        printf("GEM: buttons %d (were %d) at %d %d, focus %d, mouse owner %d\n", b, was, gs->mx, gs->my, gs->focus,
               wind_mouse_owner()), fflush(stdout);
    if (!b && was)
        menu_released();                        /* a menu's choice made with a press: told now, the button up */
    if (!(b & 1) && wind_release())
        return;                                 /* a drag of the screen manager's ended */
    if ((b & ~was) && wind_mouse_owner() < 0 && menu_press(gs->mx, gs->my))
        return;                                 /* a press on the menu bar or an open menu */
    if ((b & ~was) && wind_press(gs->mx, gs->my))
        return;                                 /* a press on a frame: the screen manager's */
    int mo = wind_mouse_owner();
    int i = mo >= 0 ? mo : gs->focus;
    static int desk_press = -1;                 /* a press on the desktop: its owner's until let go */
    if (mo < 0 && b && !was) {
        desk_press = wind_desk_at(gs->mx, gs->my);
        if (desk_press < 0)                     /* X11e: in the top window's work area, its owner's */
            desk_press = wind_work_owner(gs->mx, gs->my);
    }
    if (mo < 0 && desk_press >= 0)
        i = desk_press;
    if (!b)
        desk_press = -1;
    if (!alive(i))
        return;
    struct gem_slot *s = &gs->slot[i];
    if (s->state != GEM_HELD || s->op != 25 || !(s->intin[0] & MU_BUTTON)) {
        int16_t pressed = (int16_t)(b & ~was);
        if (pressed) {                          /* kept for its next evnt_button */
            int64_t t = now_ms();
            if (pend[i].clicks && pend[i].buttons == pressed &&
                t - pend[i].first < 150 + (4 - gs->dclick) * 80)
                pend[i].clicks++;
            else
                order_clicked(i), pend[i].clicks = 1, pend[i].buttons = pressed, pend[i].first = t,
                    pend[i].pressed = pressed, pend[i].keys = order[i].keys + s->klen;
        }
        if (getenv("GEMTRACE_INPUT"))
            printf("GEM: slot %d not in evnt_multi (state %d, op %d): %d clicks kept\n", i, s->state, s->op,
                   pend[i].clicks), fflush(stdout);
        return;
    }
    if (buttons_wanted(s->intin, b) && !buttons_wanted(s->intin, was)) {
        if (!s->clicks)
            s->first_click = now_ms(), click_buttons[i] = b, click_order[i].on = 1,
                click_order[i].keys = order[i].keys + s->klen;
        s->clicks++;
    }
    if (getenv("GEMTRACE_INPUT"))
        printf("GEM: slot %d held in evnt_multi, %d clicks, %lld ms since the first\n", i, s->clicks,
               (long long)(now_ms() - s->first_click)), fflush(stdout);
}

/* ---- recording and playing ------------------------------------------------------ */

/* An EVNTREC: two longs -- the kind (0 a time, 1 the buttons, 2 the
 * mouse, 3 a key) and its value (ms; the buttons; x << 16 | y; the shift
 * keys << 16 | the key). */
static void record(int16_t kind, long value)
{
    for (int i = 1; i < GEM_SLOTS; i++) {
        struct gem_slot *s = &gs->slot[i];
        if (s->state != GEM_HELD || s->op != 15 || s->recording <= 0)
            continue;
        long *r = (long *)(void *)(s->data + (size_t)s->recorded * 16);
        r[0] = kind;
        r[1] = value;
        s->recorded++;
        if (--s->recording == 0) {
            s->intout[0] = s->recorded;
            answer(i);
        }
    }
}

/* Ctrl+Alt+Esc: the program that holds the screen or the mouse -- else the one with the keys -- ended: asked
 * (SIGTERM), then made to (SIGKILL) two seconds on if it still runs; its windows, locks and menu go with its
 * connection (gone).  A program that hangs holding wind_update froze every program's drawing, and one that reads
 * the ST's hardware itself (Pure C's debugger: its own menu bar, the mouse from the IKBD's vectors) had no way
 * out: the system looked frozen (2026-12-07).  The Desktop and the desk accessories are never ended so */
static long fq_pid;
static struct timeval fq_at;

static void force_quit(void)
{
    int i = wind_update_owner() > 0 ? wind_update_owner() : wind_mouse_owner() > 0 ? wind_mouse_owner() : gs->focus;
    if (i <= 0 || i >= GEM_SLOTS || !registered[i] || gem_is_acc(i) || !strncmp(gs->slot[i].name, "DESKTOP", 7) ||
        gs->slot[i].pid <= 0)
        return;
    printf("GEM: Ctrl+Alt+Esc: %.8s (slot %d, process %d) ended\n", gs->slot[i].name, i, (int)gs->slot[i].pid);
    fflush(stdout);
    fq_pid = gs->slot[i].pid;
    gettimeofday(&fq_at, NULL);
    kill((pid_t)fq_pid, SIGTERM);
}

static void force_quit_tick(void)
{
    if (!fq_pid)
        return;
    struct timeval now;
    gettimeofday(&now, NULL);
    if ((now.tv_sec - fq_at.tv_sec) * 1000000L + (now.tv_usec - fq_at.tv_usec) < 2000000L)
        return;
    if (kill((pid_t)fq_pid, 0) == 0)
        kill((pid_t)fq_pid, SIGKILL);
    fq_pid = 0;
}

static void take_input(void)
{
    for (;;) {
        mtx_lock(&inq_lock);
        if (!inq_len) {
            mtx_unlock(&inq_lock);
            return;
        }
        struct input e = inq[inq_head];
        inq_head = (inq_head + 1) % 256;
        inq_len--;
        mtx_unlock(&inq_lock);
        gs->kstate = (int16_t)(keyb_shift() & 0x0F);    /* the server's keyboard's */
        switch (e.kind) {
        case 1:
            record(1, e.a);
            button(e.a);
            break;
        case 2:
            gs->mx = e.a;
            gs->my = e.b;
            record(2, (long)e.a << 16 | (uint16_t)e.b);
            wind_motion(e.a, e.b);
            if (wind_mouse_owner() < 0)
                menu_motion(e.a, e.b);
            break;
        case 3: {
            record(3, (long)e.b << 16 | (uint16_t)e.a);
            int mo = wind_mouse_owner();
            int f = mo >= 0 ? mo : gs->focus;       /* BEG_MCTRL's holder takes the keys too, as MultiTOS's */
            if (((e.a >> 8) & 0xFF) == 0x01 && (gs->kstate & 12) == 12) {
                force_quit();                       /* Ctrl+Alt+Esc */
                break;
            }
            if (e.a && menu_escape(e.a))
                break;                              /* an open menu closed */
            if (alive(f) && e.a && menu_accel(f, e.a, e.b))
                break;                              /* a menu item's key: chosen, MN_SELECTED sent (D130) */
            if (alive(f) && !e.a && !e.c && !gs->slot[f].pc_wanted)
                break;                              /* X15: a PC key an ST hasn't, for a program that asked; a
                                                     * character with no ST key (a viewer's alpha) still goes */
            if (alive(f) && gs->slot[f].klen < GEM_KEYS) {
                struct gem_slot *s = &gs->slot[f];
                s->pckeys[(s->khead + s->klen) % GEM_KEYS] = e.pc;          /* X15: its PC key */
                s->ukeys[(s->khead + s->klen) % GEM_KEYS] = (uint16_t)e.c;   /* N7j: its Unicode (BMP) */
                s->keys[(s->khead + s->klen++) % GEM_KEYS] = (uint32_t)(uint16_t)e.b << 16 | (uint16_t)e.a;
            }
            break;
        }
        case 4: {                                   /* the wheel: the window under the mouse (wind_wheel); none while
                                                     * a menu is open or a program holds the mouse (BEG_MCTRL) */
            int to = wind_mouse_owner() < 0 && wind_update_owner() != 0
                     ? wind_wheel(gs->mx, gs->my, e.a, e.b, gs->kstate) : -1;
            if (getenv("GEMTRACE_INPUT"))
                printf("GEM: wheel %d%s at %d %d: slot %d\n", e.a, e.b ? " across" : "", gs->mx, gs->my, to),
                    fflush(stdout);
            break;
        }
        }
        for (int i = 1; i < GEM_SLOTS; i++)
            try_event(i);
    }
}

static int shown;                           /* the one cursor drawn (the programs' count at 0) */

/* appl_tplay: the records played as if they came from the mouse and the
 * keys; times scaled (100: as recorded). */
static void play(const long *r, int n, int scale)
{
    for (int k = 0; k < n; k++, r += 2)
        switch (r[0]) {
        case 0:
            usleep((useconds_t)(r[1] * (scale > 0 ? scale : 100) / 100) * 1000);
            break;
        case 1:
            post(1, (int16_t)r[1], 0, 0);
            break;
        case 2:
            v_dspcur(vh, (short)(r[1] >> 16), (short)(r[1] & 0xFFFF));   /* the mouse there */
            if (!shown)
                v_rmcur(vh);                    /* and as hidden as the programs have it */
            gs->mx = (int16_t)(r[1] >> 16);
            gs->my = (int16_t)(r[1] & 0xFFFF);
            post(2, gs->mx, gs->my, 0);
            break;
        case 3:
            post(3, (int16_t)(r[1] & 0xFFFF), (int16_t)(r[1] >> 16), 0);
            break;
        }
}

/* ---- the cursor: what programs ask ------------------------------------------------ */

static uint32_t form_done;

static void cursor(void)
{
    uint32_t seq = gs->cur_seq;
    if (seq == gs->cur_done)
        return;
    if (gs->form_seq != form_done) {
        form_done = gs->form_seq;
        vsc_form(vh, (MFORM *)(void *)gs->cur_form);
    }
    int want = gs->cur_hide <= 0;
    if (want && !shown)
        v_show_c(vh, 0);
    else if (!want && shown)
        v_hide_c(vh);
    shown = want;
    __atomic_store_n(&gs->cur_done, seq, __ATOMIC_RELEASE);
}

/* 140, the bare-metal edition's: the theme chosen again (G6c, D73) -- read, put on the
 * pens, every program told (AP_THEME, before the redraws), the screen
 * drawn again */
static void theme_again(void)
{
    const struct theme *t = theme_reload();
    snprintf(gs->theme, sizeof(gs->theme), "%.159s", t->path);
    snprintf(gs->theme_accent, sizeof(gs->theme_accent), "%.15s", t->accent_name);
    look_reload();
    look_pens(vh);
    int16_t m[8] = { 0x4154, 0, 0, 0, 0, 0, 0, 0 };     /* AP_THEME (aes.h) */
    for (int k = 1; k < GEM_SLOTS; k++)
        if (alive(k))
            gem_message(k, m);
    wind_redraw_screen();
    if (look()->gtk_theme[0])                   /* its pair (D18) and the colours it took from it (D19) */
        printf("GEM: theme %s, %s's colours %d\n", look()->name, look()->gtk_theme, look()->gtk_colors);
    else
        printf("GEM: theme %s\n", look()->name);
    fflush(stdout);
}

/* 141, the bare-metal edition's: the language chosen again (D105) -- LANG as SWM_ENVIRON left it, "el_GR.UTF-8": every
 * program told (AP_LANG, msg[4-7] "el_GR"), each AES taking it for its program */
static void lang_again(void)
{
    const char *l = getenv("LANG");
    int16_t m[8] = { 0x414C, 0, 0, 0, 0, 0, 0, 0 };     /* AP_LANG (aes.h) */
    char loc[8] = { 0 };
    for (int k = 0; l && l[k] && l[k] != '.' && k < 8; k++)
        loc[k] = l[k];
    memcpy(&m[4], loc, 8);
    for (int k = 1; k < GEM_SLOTS; k++)
        if (alive(k))
            gem_message(k, m);
    printf("GEM: language %.8s\n", loc);
    fflush(stdout);
}

/* N9e: a VNC viewer's input, from VNCSRV.PRG (its program checked: /System/GEM/libexec's, the
 * system's slot) -- a key as the keyboard's (its word, shift keys and character), the pointer where the
 * viewer has it with its buttons; 1 taken, 0 refused */
#define VNCSRV_PRG  "/System/GEM/libexec/VNCSRV.PRG"
static void key_typed_pc(int16_t key, int16_t kstate, uint32_t uc, uint32_t pc);
static int remote_input(int i, struct gem_slot *s)
{
    char path[PATH_MAX], link[64];
    snprintf(link, sizeof(link), "/proc/%d/exe", (int)gs->slot[i].pid);     /* GemX: the program's file */
    ssize_t len = readlink(link, path, sizeof(path) - 1);
    if (len <= 0)
        return 0;
    path[len] = 0;
    if (strcmp(path, VNCSRV_PRG))
        return 0;
    switch (s->intin[0]) {
    case 1: {
        uint32_t uc = (uint32_t)(uint16_t)s->intin[4] << 16 | (uint16_t)s->intin[5];
        key_typed_pc(s->intin[1], s->intin[2], uc, 0);
        return 1;
    }
    case 3:
        vdi_mouse_remote(s->intin[1], s->intin[2], s->intin[3]);
        return 1;
    case 4:                                     /* the viewer's wheel: lines, across (where its pointer is) */
        wheel_turned(s->intin[1], s->intin[2] != 0);
        return 1;
    }
    return 0;
}

/* ---- a call -------------------------------------------------------------------- */

int16_t gem_focus_was[GEM_SLOTS];

static void handle(int i)
{
    struct gem_slot *s = &gs->slot[i];
    memset(s->intout, 0, sizeof(s->intout));
    switch (s->op) {
    case 10: {                                  /* appl_init: its name, type (its connection) */
        registered[i] = 1;
        kid_seen(s->pid, i);                    /* its ap_id, for its parent's CH_EXIT */
        memcpy(s->name, s->data, 8);
        s->name[8] = 0;
        /* a desk accessory GEM.PRG started (/System/GEM/share/accessories, an accessory bundle) is one for
         * appl_search -- the Desktop's dock passes it over -- whatever its appl_init said (every program's
         * says APP_APPLICATION) */
        s->type = gem_is_acc(i) ? APP_ACCESSORY : s->intin[0];
        s->intout[0] = (int16_t)i;
        gem_focus_was[i] = gs->focus;           /* given back if it turns out an accessory (D123) */
        gs->focus = (int16_t)i;                 /* the keys its (G5e: the top window's) */
        pend[i].clicks = 0;
        break;
    }
    case 19:                                    /* appl_exit: the program frees its slot */
        menu_gone(i);                           /* its menu bar, its accessories' names */
        wind_gone(i);                           /* its windows, its locks */
        s->intout[0] = 1;
        answer(i);
        registered[i] = 0;                      /* the slot the connection's still, idle */
        if (gs->focus == i) {
            gs->focus = wind_desk_owner() >= 0 && wind_desk_owner() != i ? (int16_t)wind_desk_owner() : 0;
            wind_refocus();                     /* C9b6c: the top window's owner's, if there is one */
        }
        return;
    case 11:                                    /* appl_read: held until there is enough */
        s->state = GEM_HELD;
        try_read(i);
        return;
    case 12: {                                  /* appl_write(ap_id, length) */
        int t = s->intin[0];
        uint32_t n = (uint16_t)s->intin[1];
        if (!alive(t) || t == 0 || GEM_QUEUE - gs->slot[t].qlen < n) {
            s->intout[0] = 0;
            break;
        }
        struct gem_slot *d = &gs->slot[t];
        for (uint32_t k = 0; k < n; k++)
            d->queue[(d->qhead + d->qlen + k) % GEM_QUEUE] = s->data[k];
        d->qlen += n;
        s->intout[0] = 1;
        answer(i);
        try_read(t);
        try_event(t);
        return;
    }
    case 13:                                    /* appl_find(name) */
        s->intout[0] = -1;
        for (int k = 0; k < GEM_SLOTS; k++)
            if (alive(k) && !memcmp(gs->slot[k].name, s->data, 8)) {
                s->intout[0] = (int16_t)k;
                break;
            }
        break;
    case 14:                                    /* appl_tplay(num, scale; the records) */
        play((const long *)(const void *)s->data, s->intin[0], s->intin[1]);
        s->intout[0] = 1;
        break;
    case 15:                                    /* appl_trecord(num): held until recorded */
        s->recording = s->intin[0] < 1 ? 1 : s->intin[0] > GEM_DATA / 16 ? GEM_DATA / 16 : s->intin[0];
        s->recorded = 0;
        s->state = GEM_HELD;
        return;
    case 18: {                                  /* appl_search(mode) */
        if (s->intin[0] == 0)
            s->search = 0;
        int k = s->search;
        while (k < GEM_SLOTS && !alive(k))
            k++;
        if (k < GEM_SLOTS) {
            s->intout[0] = 1;
            s->intout[1] = gs->slot[k].type;
            s->intout[2] = (int16_t)k;
            memcpy(s->data, gs->slot[k].name, 9);
            s->search = (int16_t)(k + 1);
        } else {
            s->intout[0] = 0;
            s->search = GEM_SLOTS;
        }
        break;
    }
    case 25: {                                  /* evnt_multi: held until it comes */
        int32_t ms = (int32_t)((uint32_t)(uint16_t)s->intin[14] | (uint32_t)(uint16_t)s->intin[15] << 16);
        s->deadline = (s->intin[0] & MU_TIMER) ? now_ms() + ms : -1;
        s->clicks = 0;
        s->first_click = -1;
        click_order[i].on = 0;
        if ((s->intin[0] & MU_BUTTON) && pend[i].clicks && (s->intin[3] || (s->intin[1] & 0x100)) &&
            buttons_wanted(s->intin, pend[i].buttons)) {
            s->clicks = pend[i].clicks;         /* clicked before it asked */
            s->first_click = pend[i].first;
            click_buttons[i] = pend[i].pressed;
            click_order[i].on = 1;
            click_order[i].keys = pend[i].keys;
        } else if ((s->intin[0] & MU_BUTTON) && (s->intin[1] & 0xFF) <= 1 &&
            buttons_wanted(s->intin, gs->mbutton)) {
            s->clicks = 1;                      /* as it wants them already */
            s->first_click = now_ms();
            click_buttons[i] = gs->mbutton;
        }
        if (s->intin[0] & MU_BUTTON)
            pend[i].clicks = 0;
        if ((s->intin[0] & MU_BUTTON) && !click_order[i].on)
            order_clicked(i);                   /* (one it does not ask for: gone) */
        s->state = GEM_HELD;
        try_event(i);
        return;
    }
    case 140:                                   /* the bare-metal edition's: the theme chosen again */
        theme_again();
        s->intout[0] = 1;
        break;
    case 141:                                   /* the bare-metal edition's: the language chosen again (D105) */
        lang_again();
        s->intout[0] = 1;
        break;
    case 143:                                   /* N9e: a VNC viewer's input, VNCSRV.PRG's alone */
        s->intout[0] = (int16_t)remote_input(i, s);
        break;
    case 51:                                    /* form_dial(FMD_FINISH) with nothing kept: drawn again */
        wind_redraw_area(s->intin[0], s->intin[1], s->intin[2], s->intin[3]);
        s->intout[0] = 1;
        break;
    default:
        if (s->op >= 100 && s->op <= 109 && wind_call(i))
            return;                             /* the windows' (G5e): answered or held */
        if ((s->op == 30 || s->op == 35 || s->op == 142) && menu_call(i))
            return;                             /* the menu bar's (G5f) */
        if ((s->op == 16 || s->op == 80 || s->op == 81 || (s->op >= 121 && s->op <= 123) ||
             s->op == 126 || s->op == 127 || s->op == 129) && shel_call(i))
            return;                             /* the shell's (G5g1) */
        s->intout[0] = 0;
        break;
    }
    answer(i);
}

/* a key typed (keyb.c): into the input as the keys' thread put it */
/* N7j: the server's own dialogs' objc_edit (libaes's objc.c, built in): the last key typed and its Unicode */
static int16_t last_key_word;
static uint32_t last_key_uc;

long ot_key_char(short key)
{
    if (key == last_key_word && last_key_uc)
        return (long)last_key_uc;
    return key & 0x7F;
}

static void key_typed_pc(int16_t key, int16_t kstate, uint32_t uc, uint32_t pc)
{
    last_key_word = key;
    last_key_uc = uc;
    post_pc(3, key, (int16_t)(kstate & 0x0F), (int16_t)(uint16_t)(uc > 0xFFFF ? 0 : uc), pc);
}

/* the keyboard's: the key being read its PC key too (keyb_pc, X15) */
static void key_typed(int16_t key, int16_t kstate, uint32_t uc)
{
    key_typed_pc(key, kstate, uc, keyb_pc());
}

/* SIGTERM, SIGINT, SIGHUP -- the loop ends, the text console given back (display_close) */
static volatile sig_atomic_t stopping;

static void stop_on(int sig)
{
    (void)sig;
    stopping = 1;
}

/* a program's connection closed -- its end, with appl_exit or without: its menu bar, its
 * windows and locks gone at once, its slot free */
static void gone(int i)
{
    /* the cursor as it was before the program: its hides taken back (a program that hid it and then crashed, or
     * was ended, left it hidden for everyone), its form the arrow again if it was the last to set one */
    int cur = 0;
    int32_t share = __atomic_exchange_n(&gs->slot[i].cur_hide, 0, __ATOMIC_ACQ_REL);
    if (share > 0) {
        if (__atomic_sub_fetch(&gs->cur_hide, share, __ATOMIC_ACQ_REL) < 0)
            __atomic_store_n(&gs->cur_hide, 0, __ATOMIC_RELEASE);
        cur = 1;
    }
    if (gs->form_owner == i) {
        static const int16_t arrow[37] = {      /* vdiinput.c's arrow, the AES's ARROW: the mask white, the data black */
            0, 1, 1, 0, 1,                      /* (aes.c's hot spot for ARROW: 0, 1) */
            (int16_t)0xC000, (int16_t)0xE000, (int16_t)0xF000, (int16_t)0xF800, (int16_t)0xFC00, (int16_t)0xFE00,
            (int16_t)0xFF00, (int16_t)0xFF80, (int16_t)0xFFC0, (int16_t)0xFFE0, (int16_t)0xFE00, (int16_t)0xEF00,
            (int16_t)0xCF00, (int16_t)0x8780, 0x0780, 0x0380,
            0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00,
            0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000,
        };
        memcpy((void *)gs->cur_form, arrow, sizeof(arrow));
        gs->form_owner = 0;
        __atomic_add_fetch(&gs->form_seq, 1, __ATOMIC_ACQ_REL);
        cur = 1;
    }
    if (cur) {
        __atomic_add_fetch(&gs->cur_seq, 1, __ATOMIC_ACQ_REL);
        cursor();
    }
    /* an Atari program ("NAME (68K)"), or any program ended without appl_exit: the whole screen drawn again, as
     * TOS's desktop does when a program returns -- what it drew outside its windows (alerts, form_dial boxes, a
     * file selector, a picture over the whole screen) gone with it */
    size_t tl = strnlen(gs->slot[i].title, sizeof(gs->slot[i].title));
    int again = registered[i] || (tl > 0 && gs->slot[i].title[tl - 1] == ')');
    if (registered[i]) {
        menu_gone(i);
        wind_gone(i);
        registered[i] = 0;
        if (gs->focus == i) {
            gs->focus = wind_desk_owner() >= 0 && wind_desk_owner() != i ? (int16_t)wind_desk_owner() : 0;
            wind_refocus();
        }
        printf("GEM: %.8s (slot %d) gone\n", gs->slot[i].name, i);
        fflush(stdout);
    }
    close(conns[i]);
    conns[i] = -1;
    memset(&gs->slot[i], 0, sizeof(gs->slot[i]));
    memset(&order[i], 0, sizeof(order[i]));
    __atomic_store_n(&gs->slot[i].state, GEM_FREE, __ATOMIC_RELEASE);
    if (again)
        wind_redraw_screen();
}

/* a new connection, given a free slot (none: closed) */
static void connected(void)
{
    int i = 1;
    while (i < GEM_SLOTS && (gs->slot[i].state != GEM_FREE || conns[i] >= 0))
        i++;
    if (i < GEM_SLOTS) {                        /* ready before the hello: its first call may follow at once */
        memset(&gs->slot[i], 0, sizeof(gs->slot[i]));
        memset(&order[i], 0, sizeof(order[i]));
        gs->slot[i].deadline = -1;
        gs->slot[i].first_click = -1;
        __atomic_store_n(&gs->slot[i].state, GEM_IDLE, __ATOMIC_RELEASE);
    }
    int c = gemsys_accept(i < GEM_SLOTS ? i : -1);
    if (c < 0) {
        if (i < GEM_SLOTS)
            __atomic_store_n(&gs->slot[i].state, GEM_FREE, __ATOMIC_RELEASE);
        return;
    }
    gs->slot[i].pid = (int32_t)gemsys_peer_pid(c);  /* the program never writes it */
    conns[i] = c;
    ep_add(c, i, c);
}

/* a connection's bytes ('A' a call, 'W' the cursor); 0 when it closed */
static int drained(int i)
{
    char b[64];
    ssize_t n = read(conns[i], b, sizeof(b));
    if (n == 0 || (n < 0 && errno != EINTR && errno != EAGAIN))
        return 0;
    return 1;
}

/* ---- starting ---------------------------------------------------------------------- */

static long children[16];
static int nchildren;

/* a program started beside the others, its MS-DOS command tail (its
 * length byte first) or none; with /X GEM.PRG ends when they all have */
/* a program started in its own folder, as TOS's desktop starts one (G6b):
 * that drive and folder current while it is loaded, the server's back after */
/* its environment as it is now -- SWM_ENVIRON changes it (G7d) -- as the
 * DOS's block: NUL after each, one more after the last.  C9b5a: with a
 * long command line (MagiC's 0xFF tail), Atari's extended arguments after
 * it: ARGV=, then argv[0] the program's path and the line's words, a
 * "quoted" one a word, each with its NUL */
static unsigned long long env_now(const char *path, const char *line)
{
    extern char **environ;
    static char blk[4096 + GEM_DATA + PATH_MAX];
    size_t k = 0;
    for (char **e = environ; e && *e; e++) {
        size_t l = strlen(*e);
        if (k + l + 2 > 4096)
            break;
        memcpy(blk + k, *e, l + 1);
        k += l + 1;
    }
    if (line) {
        memcpy(blk + k, "ARGV=", 6);
        k += 6;
        size_t l = strlen(path);
        memcpy(blk + k, path, l + 1);
        k += l + 1;
        for (const char *s = line; *s && k + 2 < sizeof(blk);) {
            while (*s == ' ' || *s == '\t')
                s++;
            if (!*s)
                break;
            char end = ' ';
            if (*s == '"')
                end = *s++;
            while (*s && *s != end && (end != ' ' || *s != '\t') && k + 2 < sizeof(blk))
                blk[k++] = *s++;
            if (*s == end)
                s++;
            blk[k++] = 0;
        }
    }
    blk[k] = 0;
    return (unsigned long long)(uintptr_t)blk;
}

/* N6d: the programs started, until they end -- who started each (its parent's slot, 0 GEM.PRG),
 * its ap_id once it registered; their ends from a pidfd each (GemX) */
int gem_start_parent;                           /* shel.c's: the slot whose shel_write starts the next */
static struct {
    long pid;
    int parent, apid;
    int pfd;                                    /* its pidfd, readable when it ends */
} kids[64];
static int failures;                    /* programs that ended other than with 0 */
#define PROC_ENDED (-6)                         /* a pidfd's epoll tag */

static void kid_ended(long pid);

static void kid_started(long pid, int parent)
{
    int pfd = (int)syscall(SYS_pidfd_open, (pid_t)pid, 0);
    for (int k = 0; k < 64; k++)
        if (!kids[k].pid) {
            kids[k].pid = pid;
            kids[k].parent = parent;
            kids[k].apid = -1;
            kids[k].pfd = pfd;
            break;
        }
    if (pfd < 0)
        kid_ended(pid);                         /* gone already (ESRCH): ended now */
    else
        ep_add(pfd, PROC_ENDED, (int)pid);
}

/* a program registered or gone: its ap_id, for its CH_EXIT */
static void kid_seen(long pid, int apid)
{
    for (int k = 0; k < 64; k++)
        if (kids[k].pid == pid && pid > 0)
            kids[k].apid = apid;
}

static void kid_ended(long pid)
{
    int st = 0, code;
    if (waitpid((pid_t)pid, &st, WNOHANG) <= 0)
        return;                                 /* not ours, or reaped */
    code = WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st);
    for (int k = 0; k < nchildren; k++)         /* /X's: its end, its verdict */
        if (children[k] == pid) {
            children[k] = 0;
            failures += code != 0;
        }
    for (int k = 0; k < 64; k++)
        if (kids[k].pid == pid) {
            if (kids[k].parent > 0 && alive(kids[k].parent)) {
                int16_t m[8] = { CH_EXIT, 0, 0, (int16_t)kids[k].apid, (int16_t)code, 0, 0, 0 };
                gem_message(kids[k].parent, m);
            }
            kids[k].pid = 0;
        }
}

int gem_start(const char *path, const char *tail)
{
    return gem_start_in(path, tail, NULL);
}

/* a program started in the folder in (C9b5d: shel_write's SW_DEFDIR), else in its own */
int gem_start_in(const char *path, const char *tail, const char *in)
{
    static const char none[2] = { 0, '\r' };
    static char was[PATH_MAX], dir[PATH_MAX];
    int drive = Dgetdrv(), moved = 0;
    const char *at = in && in[0] && in[1] == ':' ? in : path;
    const char *slash = at == in ? at + strlen(at) : strrchr(path, '\\');
    if (at == in && slash > at + 3 && slash[-1] == '\\')
        slash--;                                /* "/folder/": its last \ not a part of it */
    if (slash && at[1] == ':' && (size_t)(slash - at) < sizeof(dir) - 1 && !Dgetcwd(was, 0, sizeof(was))) {
        memcpy(dir, at + 2, (size_t)(slash - at - 2));
        dir[slash - at - 2] = 0;
        if (!dir[0])
            strcpy(dir, "\\");
        Dsetdrv((at[0] & ~0x20) - 'A');
        moved = Dsetpath(dir) == 0;
        if (!moved)
            Dsetdrv(drive);
    }
    const char *line = tail && (unsigned char)tail[0] == 0xFF ? tail + 1 : NULL;
    static char argv_tail[128];
    if (line) {                                 /* ARGV= has the arguments: the length byte 127 says so */
        memset(argv_tail, 0, sizeof(argv_tail));
        argv_tail[0] = 127;
        snprintf(argv_tail + 1, sizeof(argv_tail) - 1, "%.125s", line);
        tail = argv_tail;
    }
    long pid = Pexec(PE_ASYNC, path, tail ? tail : none, (const char *)(uintptr_t)env_now(path, line));
    if (moved) {
        Dsetdrv(drive);
        Dsetpath(was[0] ? was : "\\");
    }
    if (pid < 0) {
        printf("GEM: cannot start %s (%ld)\n", path, -pid);
        return 0;
    }
    if (nchildren < 16 && !gem_start_parent)    /* /X's are GEM.PRG's own; a program's are its (CH_EXIT) */
        children[nchildren++] = pid;
    kid_started(pid, gem_start_parent);         /* watched until it ends (a pidfd) */
    return 1;
}

int gem_quit;                           /* shel_write(SHW_SHUTDOWN): 1 GEM ended (D128), 2 the machine off too (C9b5d, X11e) */

/* The desk accessories (D123): every program in /System/GEM/share/accessories/, started with GEM, each a process of its own --
 * scheduled as every other, on any core -- whose name menu_register puts in every bar's first menu.  Not
 * GEM.PRG's children for /X's end: when the programs named have ended, the accessories are ended too.
 * C12: and every bundle of the system's, /Applications/NAME.axf, whose NAME.INF says kind = accessory
 * (a calculator, Calculator.axf): its NAME.PRG -- the names and their types in any case. */
#define ACC_DIR     "/System/GEM/share/accessories"   /* the plan's section 5 */
#define SYS_APPS    "/Applications"          /* the system's bundles */
static long acc_pids[8];
static int naccs;

/* C9b6c: whether slot i's program is one of the desk accessories GEM.PRG started (/System/GEM/share/accessories) */
int gem_is_acc(int i)
{
    for (int k = 0; k < naccs; k++)
        if (acc_pids[k] > 0 && acc_pids[k] == gs->slot[i].pid)
            return 1;
    return 0;
}

static void acc_one(const char *path)
{
    if (naccs < (int)(sizeof(acc_pids) / sizeof(acc_pids[0])) && gem_start(path, NULL) && nchildren > 0)
        acc_pids[naccs++] = children[--nchildren];         /* an accessory's, not a program's */
}

/* folder dir's file stem + ext, the name and its type in any case ("Console.prg", "CALC.PRG"): its path
 * into out; 0 found, -1 not */
static int find_ci(const char *dir, const char *stem, const char *ext, char *out, size_t n)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    size_t sl = strlen(stem), el = strlen(ext);
    int found = 0;
    while (d && !found && (e = readdir(d)))
        if (strlen(e->d_name) == sl + el && !strncasecmp(e->d_name, stem, sl) && !strcasecmp(e->d_name + sl, ext)) {
            snprintf(out, n, "%s/%s", dir, e->d_name);
            found = 1;
        }
    if (d)
        closedir(d);
    return found ? 0 : -1;
}

/* C12: bundle (/Applications/NAME.axf, NAME stem) is an accessory: its NAME.INF has "kind = accessory" */
static int acc_bundle(const char *bundle, const char *stem)
{
    char path[PATH_MAX], line[160];
    FILE *f = find_ci(bundle, stem, ".INF", path, sizeof(path)) ? NULL : fopen(path, "r");
    int yes = 0;
    while (f && !yes && fgets(line, sizeof(line), f)) {
        char *s = line, *v;
        while (*s == ' ' || *s == '\t')
            s++;
        if (strncasecmp(s, "kind", 4) || !(v = strchr(s + 4, '=')))
            continue;
        for (char *k = s + 4; k < v; k++)
            if (*k != ' ' && *k != '\t')
                goto next;                          /* another key: kindness = ... */
        v++;
        while (*v == ' ' || *v == '\t')
            v++;
        yes = !strncasecmp(v, "accessory", 9) && (!v[9] || strchr(" \t\r\n", v[9]));
    next:;
    }
    if (f)
        fclose(f);
    return yes;
}

static void acc_start(void)
{
    DIR *d = opendir(ACC_DIR);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcasecmp(e->d_name + l - 4, ".PRG"))
            continue;
        char path[PATH_MAX];
        snprintf(path, sizeof(path), ACC_DIR "/%s", e->d_name);
        acc_one(path);
    }
    if (d)
        closedir(d);
    if (!(d = opendir(SYS_APPS)))
        return;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (l < 5 || strcasecmp(e->d_name + l - 4, ".axf"))
            continue;
        char bundle[PATH_MAX], stem[NAME_MAX + 1], path[PATH_MAX];
        snprintf(stem, sizeof(stem), "%.*s", (int)(l - 4), e->d_name);
        snprintf(bundle, sizeof(bundle), SYS_APPS "/%s", e->d_name);
        if (acc_bundle(bundle, stem) && !find_ci(bundle, stem, ".PRG", path, sizeof(path)))
            acc_one(path);
    }
    closedir(d);
}

static void acc_end(void)
{
    for (int k = 0; k < naccs; k++)
        if (acc_pids[k] > 0)
            Pkill(acc_pids[k], SIGKILL);
    for (int k = 0; k < naccs; k++)
        if (acc_pids[k] > 0)
            Pwaitpid(acc_pids[k], 0, NULL);
}

/* 1 when every program it started has ended (kid_ended: kqueue's word) */
static int all_ended(void)
{
    for (int k = 0; k < nchildren; k++)
        if (children[k])
            return 0;
    return 1;
}

/* the theme it chose, for look() here and in every program (G6c) */
const char *look_source(char *accent, unsigned n)
{
    snprintf(accent, n, "%s", gs->theme_accent);
    return gs->theme;
}

/* D19, N8d: the person's LANG.INF -- the Desktop's Settings write it -- in their Library */
const char *gem_lang_inf(void)
{
    static char path[512];
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/LANG.INF", home && *home ? home : "");
    return path;
}

/* the language (D19, N8d): one LANG for every program, the locale LANG.INF names ("locale = el_GR": LANG
 * el_GR.UTF-8, always UTF-8); LC_ALL, LC_MESSAGES and LANGUAGE, which would win over it, gone -- the settings are
 * the one source.  No LANG.INF: INIT's LANG stays. */
static void lang_from_settings(void)
{
    char l[160], loc[16] = "";
    FILE *f = fopen(gem_lang_inf(), "r");
    while (f && fgets(l, sizeof(l), f)) {
        char *v = strchr(l, '=');
        if (strncmp(l, "locale", 6) || !v)
            continue;
        while (*++v == ' ' || *v == '\t')
            ;
        for (int k = 0; k < 15 && v[k] && v[k] != '\n' && v[k] != '\r' && v[k] != ' '; k++)
            loc[k] = v[k], loc[k + 1] = 0;
    }
    if (f)
        fclose(f);
    unsetenv("LC_ALL");
    unsetenv("LC_MESSAGES");
    unsetenv("LANGUAGE");
    if (loc[0]) {
        char lang[32];
        snprintf(lang, sizeof(lang), "%s.UTF-8", loc);
        setenv("LANG", lang, 1);
    }
    /* the locale's 8-bit sets (D33; the user, 2026-11-22): GemX's PC code page, the Atari programs' set */
    unsigned pc;
    const char *atari;
    char cps[8];
    gemsys_codepages(getenv("LANG"), &pc, &atari);
    snprintf(cps, sizeof(cps), "%u", pc);
    setenv("CODEPAGE", cps, 1);
    setenv("ATARICP", atari, 1);
    printf("GEM: LANG %s, CODEPAGE %s, ATARICP %s\n", getenv("LANG") ? getenv("LANG") : "(none)", cps, atari);
    fflush(stdout);
}

int main(int argc, char **argv)
{
    int x = 0, named = 0, accs = 0;
    const char *theme_name = NULL;              /* /THEME:name, the gates' (G5's: gem) */
    for (int k = 1; k < argc; k++) {
        if (!strncasecmp(argv[k], "/THEME:", 7))
            theme_name = argv[k] + 7;
        if (!strcasecmp(argv[k], "/ACC"))       /* /X with the desk accessories (D123): the gates' */
            accs = 1;
    }
    signal(SIGPIPE, SIG_IGN);                   /* a program gone mid-answer is a closed socket, no more */
    lang_from_settings();                       /* every program's LANG, the settings' (D19, N8d) */
    gs = gemsys_serve();                        /* the state's memfd, the socket (gemsys.c) */
    if (!gs) {
        printf("GEM: already running, or no socket at %s\n", gemsys_socket_path());
        return 1;
    }
    memset(gs, 0, sizeof(*gs));
    for (int k = 0; k < GEM_SLOTS; k++)
        conns[k] = -1;
    kq = epoll_create1(EPOLL_CLOEXEC);
    post_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (kq < 0 || post_fd < 0) {
        printf("GEM: no epoll\n");
        return 1;
    }
    gs->size = sizeof(*gs);
    gs->server = (int32_t)Pgetpid();
    struct gem_slot *own = &gs->slot[0];
    own->state = GEM_IDLE;
    own->pid = gs->server;
    memcpy(own->name, "GEM     ", 9);
    own->type = APP_SYSTEM;
    gs->dclick = (int16_t)theme_input_choice("dclick", 3);    /* N7j: the person's (INPUT.INF) */
    if (gs->dclick < 0 || gs->dclick > 4)
        gs->dclick = 3;
    /* the appearance theme (D73): THEMES\current, ~/.config/gemx/THEME.INF and
     * OT_THEME, as theme_get reads them; or /THEME:'s */
    static struct theme chosen;
    if (theme_name)
        theme_choose(theme_dir(), NULL, theme_name, NULL, NULL, &chosen);
    else
        chosen = *theme_get();
    snprintf(gs->theme, sizeof(gs->theme), "%.159s", chosen.path);
    snprintf(gs->theme_accent, sizeof(gs->theme_accent), "%.15s", chosen.accent_name);

    /* the screen's workstation: VDI.SLB's thread the mouse's and the cursor's */
    mtx_init(&inq_lock, mtx_plain);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, wo[57];
    unsigned dw, dh;                            /* N6b: the display, the screen its size */
    if (display_open(&dw, &dh) == 0)
        gemsys_set_size(dw, dh);
    atexit(display_close);
    {
        /* N7i: without SA_RESTART, so that the loop's wait (epoll_wait) ends with EINTR and the loop sees
         * `stopping` at once -- signal()'s SA_RESTART took the wait up again until something else woke it */
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = stop_on;
        sigemptyset(&sa.sa_mask);
        sigaction(SIGTERM, &sa, NULL);
        sigaction(SIGINT, &sa, NULL);
        sigaction(SIGHUP, &sa, NULL);
    }
    v_opnwk(wi, &vh, wo);
    screen_dirty = (struct screen_dirty *)(void *)gemsys_dirty();   /* the copier's tiles, the hold ours to say */
    void *scr;
    unsigned scr_w, scr_h, scr_bits;
    size_t scr_pitch;
    if (gemsys_screen(&scr, &scr_w, &scr_h, &scr_bits, &scr_pitch))
        scr = NULL;
    gs->width = (uint32_t)wo[0] + 1;
    gs->height = (uint32_t)wo[1] + 1;
    look_pens(vh);
    if (look()->gtk_theme[0])                   /* its pair (D18) and the colours it took from it (D19) */
        printf("GEM: theme %s, %s's colours %d\n", look()->name, look()->gtk_theme, look()->gtk_colors);
    else
        printf("GEM: theme %s\n", look()->name);
    short st;
    vq_mouse(vh, &st, (short *)&gs->mx, (short *)&gs->my);
    vex_butv(vh, (void *)my_butv, (void **)&old_butv);
    vex_motv(vh, (void *)my_motv, (void **)&old_motv);
    v_show_c(vh, 0);
    shown = 1;
    wind_init((int)gs->width, (int)gs->height);    /* the menu bar's room, the desktop */
    menu_init();
    (void)keys_thread;                          /* the keys are evdev's, the server's own (N6c) */
    {
        int kfd[8], mfd[8], nk = keyb_open(kfd, 8), nm = mouse_open(mfd, 8);
        mouse_screen((unsigned)gs->width, (unsigned)gs->height);
        ep_add(gemsys_listen_fd(), -1, 0);
        ep_add(post_fd, INPUT_POSTED, 0);
        for (int k = 0; k < nk; k++)
            ep_add(kfd[k], -3, 0);
        for (int k = 0; k < nm; k++)
            ep_add(mfd[k], -2, 0);
        if (display_fd() >= 0)              /* N12: KMS's page flips done */
            ep_add(display_fd(), -4, 0);
    }
    memcpy(gs->magic, GEM_MAGIC, sizeof(gs->magic));    /* last: ready */

    for (int k = 1; k < argc; k++) {
        if (!strcmp(argv[k], "/X") || !strcmp(argv[k], "/x")) {
            x = 1;
            continue;
        }
        if (!strncasecmp(argv[k], "/THEME:", 7) || !strcasecmp(argv[k], "/ACC"))
            continue;
        const char *prog = argv[k];
        char tail[128];                         /* its "+argument"s, its command line */
        size_t n = 0;
        while (k + 1 < argc && argv[k + 1][0] == '+') {
            const char *a = argv[++k] + 1;
            size_t l = strlen(a);
            if (n + l + 2 < sizeof(tail) - 1) {
                tail[1 + n++] = ' ';
                memcpy(tail + 1 + n, a, l);
                n += l;
            } else                              /* a GEMDOS command line: 125 characters at most */
                fprintf(stderr, "GEM: %s's command line too long (125 characters at most): \"%s\" left out\n",
                        prog, a);
        }
        tail[0] = (char)n;
        tail[1 + n] = '\r';
        gem_start(prog, n ? tail : NULL);
        named++;
    }
    if (!x || accs)                             /* the desk accessories (D123): /X's runs only asked, /ACC */
        acc_start();
    if (!named && !x) {                         /* the Desktop (G6b) */
        static const char *const desks[] = { "/System/GEM/libexec/Desktop.axf/Desktop.prg" };   /* N6f */
        for (size_t k = 0; k < sizeof(desks) / sizeof(desks[0]); k++)
            if (!access(desks[k], X_OK)) {
                gem_start(desks[k], NULL);
                break;
            }
    }
    printf("GEM: the AES's server on %s, %ux%u, %d programs started\n", gemsys_socket_path(),
           (unsigned)gs->width, (unsigned)gs->height, nchildren);
    fflush(stdout);
    if (scr)
        display_copy(scr, scr_w, scr_h, (unsigned)scr_pitch, (struct gem_dirty *)(void *)screen_dirty, 1);
    int was_held = 0;

    for (;;) {
        /* until asked, or the next held time */
        int64_t t = now_ms(), wait = display_active() ? 16 : 100;   /* the copier's pace */
        int64_t rep = keyb_repeat(t, key_typed);    /* a key held: its next repeat */
        if (rep >= 0 && rep < wait)
            wait = rep;
        for (int i = 1; i < GEM_SLOTS; i++) {
            struct gem_slot *s = &gs->slot[i];
            if (s->state == GEM_HELD && s->op == 25) {
                if (s->deadline >= 0 && s->deadline - t < wait)
                    wait = s->deadline - t;
                if (s->first_click >= 0 && s->first_click + 500 - t < wait)
                    wait = s->first_click + 500 - t;
            }
        }
        /* until a connection, a byte, input, or that time */
        struct epoll_event evs[16];
        int n = epoll_wait(kq, evs, 16, wait < 1 ? 1 : (int)wait);
        for (int e = 0; e < n; e++) {
            int who = (int)(uint32_t)evs[e].data.u64, extra = (int)(evs[e].data.u64 >> 32);
            if (who == -1)
                connected();
            else if (who == INPUT_POSTED) {
                uint64_t cnt;
                (void)read(post_fd, &cnt, sizeof(cnt));             /* taken below (take_input) */
            } else if (who == -2)
                mouse_read(vdi_mouse_moved, vdi_mouse_buttons, wheel_turned);   /* evdev's */
            else if (who == -3)
                keyb_read(key_typed);                               /* evdev's */
            else if (who == -4)
                display_event();                                    /* N12: a page flip shown */
            else if (who == PROC_ENDED) {                           /* a program it started ended */
                for (int k = 0; k < 64; k++)
                    if (kids[k].pid == extra && kids[k].pfd >= 0) {
                        epoll_ctl(kq, EPOLL_CTL_DEL, kids[k].pfd, NULL);
                        close(kids[k].pfd);
                        kids[k].pfd = -1;
                    }
                kid_ended((long)extra);
            } else if (who > 0 && who < GEM_SLOTS && conns[who] >= 0 && extra == conns[who] && !drained(who))
                gone(who);
        }
        take_input();
        cursor();
        menu_keyb_tick();
        force_quit_tick();
        for (int i = 1; i < GEM_SLOTS; i++) {
            if (__atomic_load_n(&gs->slot[i].state, __ATOMIC_ACQUIRE) == GEM_ASKED)
                handle(i);
            try_event(i);
        }
        if (scr && display_active()) {          /* the drawn tiles shown; all of a hold's when it ends */
            /* N7j: a program holding the screen (BEG_UPDATE) that waits for an event has drawn what it had to:
             * shown now, held again when it goes on -- form_do holds it for its whole dialog, whose typing
             * was otherwise seen only when it ended */
            int own = wind_update_owner();
            if (screen_dirty && own > 0 && own < GEM_SLOTS) {
                const struct gem_slot *o = &gs->slot[own];
                int waits = (__atomic_load_n(&o->state, __ATOMIC_ACQUIRE) == GEM_HELD && o->op >= 20 && o->op <= 25) ||
                            __atomic_load_n(&o->screen_own, __ATOMIC_ACQUIRE);   /* X15b: full screen, shown as drawn */
                int now_held = __atomic_load_n(&screen_dirty->hold, __ATOMIC_ACQUIRE) != 0;
                if (waits == now_held)
                    gem_screen_hold(!waits);
            }
            int held = screen_dirty && __atomic_load_n(&screen_dirty->hold, __ATOMIC_ACQUIRE);
            /* a program writing the screen itself (Physbase) marks nothing: all of it, every 50 ms (N6e) */
            static int64_t whole_at;
            int whole = screen_dirty && __atomic_load_n(&screen_dirty->direct, __ATOMIC_ACQUIRE) && !held &&
                        now_ms() >= whole_at;
            if (whole)
                whole_at = now_ms() + 50;
            display_copy(scr, scr_w, scr_h, (unsigned)scr_pitch, (struct gem_dirty *)(void *)screen_dirty,
                         (was_held && !held) || whole);
            was_held = held;
        }
        if (gem_quit || (x && all_ended()) || stopping)
            break;
    }
    if (gem_quit) {                             /* every program ended, the accessories with them */
        for (int k = 0; k < nchildren; k++)
            if (children[k] > 0)
                Pkill(children[k], SIGKILL);
        for (int k = 0; k < nchildren; k++)
            if (children[k] > 0)
                Pwaitpid(children[k], 0, NULL);
        printf("GEM: quit\n");
    }
    if (gem_quit == 2) {                        /* C9b5d: the Desktop's File > Shut down -- FreeMiNT's Shutdown */
        printf("GEM: switching the machine off\n");     /* X11e: off, or restarted where it cannot be */
        fflush(stdout);
        Shutdown(SHUT_POWER);
        printf("GEM: the machine did not switch off\n");
    }
    acc_end();
    v_clswk(vh);
    if (failures)
        printf("GEM: ended, %d programs failed\n", failures);
    else
        printf("GEM: ended\n");
    unlink(gemsys_socket_path());
    return failures ? 1 : 0;               /* /X: the gates' verdict */
}
