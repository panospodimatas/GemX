/* GemX -- VDI.SLB's input and the screen's escapes: the mouse, its
 * cursor and vectors; the locator, valuator, choice and string devices;
 * the keyboard's shift state; the alpha screen (G4e, design.md D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The mouse is HID$'s (440Ch 0508h, the movement added up until asked):
 * a thread of VDI.SLB asks at each 20 ms tick, keeps the position within
 * the screen and the buttons (bit 0 left, bit 1 right), and calls the
 * vectors -- on its own thread, not in an interrupt: the timer's each
 * tick, the buttons' when they change, the movement's then the cursor's
 * when the mouse moves.  The cursor is drawn into the framebuffer, a
 * 16x16 form saved under (VC4's hardware plane comes with K7b); as in
 * GEM, a program hides it (v_hide_c) before drawing where it is.
 *
 * The keys are the console's (DOS 06h, 07h): a character, or 0 and the
 * scan code of a key that has none (F1-F10 3Bh-44h, Up 48h, Down 50h).
 *
 * The bare-metal edition (C9b3): the mouse is MOUSE: (HID$'s record, read each tick), the
 * keys GEMDOS's Crawio and BIOS's Kbshift, GEM.PRG's state and its "GEM
 * ASK" signal gemsys.c's shared memory and named pipe.  A remote viewer's
 * pointer (its 0x23B) is Sremote's 4 (C9d), taken each tick beside
 * MOUSE:.
 *
 * The escapes (opcode 5) are the screen's: its alpha mode -- a grid of
 * the system font's cells with a cursor, reverse video -- and the
 * graphic cursor shown at a place.  The printers' and metafiles' escapes
 * answer nothing (G4f's drivers).
 */
#include <stdlib.h>
#include <osbind.h>
#include <mintbind.h>
#include "../sys/gemsys.h"
#include <string.h>
#include <sched.h>
#include <threads.h>
#include <time.h>
#include <unistd.h>
#include "gemshm.h"
#include "vdi_int.h"

/* The vectors' C signatures (abi.md §8). */
typedef int (*butv_t)(int buttons);
typedef void (*motv_t)(short *x, short *y);
typedef void (*curv_t)(short x, short y);
typedef void (*timv_t)(void);

#define TICK_MS     20

static int def_butv(int buttons) { return buttons; }
static void def_motv(short *x, short *y) { (void)x; (void)y; }
static void def_curv(short x, short y);
static void def_timv(void) {}

static struct {
    int          running;
    long         hid;
    thrd_t       thread;
    volatile int stop;
    mtx_t        lock;              /* all below; recursive: vectors call in */
    short        x, y, buttons;
    short        hid_b, rem_b;      /* each source's buttons: the mouse's (HID$), a remote viewer's (0x23B) --
                                     * a button down while either holds it, so the mouse at rest never lets go
                                     * of a viewer's drag (the board's G6b5) */
    unsigned     presses;           /* button presses seen, and the last's */
    short        press_buttons;
    int          moved;             /* since the last sample */
    int          hide;              /* v_hide_c's count: shown at 0 */
    int          drawn;
    short        dx, dy;            /* where it was drawn: its top left */
    uint32_t     under[16 * 16];
    short        hot_x, hot_y, mask_pen, data_pen;
    uint16_t     mask[16], data[16];
    butv_t       butv;
    motv_t       motv;
    curv_t       curv;
    timv_t       timv;
} mo;

/* The arrow: the TOS cursor theme's, the AES's ARROW (D98). */
static const uint16_t arrow_mask[16] = {
    0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80,
    0xFFC0, 0xFFE0, 0xFE00, 0xEF00, 0xCF00, 0x8780, 0x0780, 0x0380,
};
static const uint16_t arrow_data[16] = {
    0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00,
    0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000,
};

static uint32_t rgb_of(short pen)
{
    return vdi_pen_pixel(pen);
}

static uint32_t *fb_at(int x, int y)
{
    return (uint32_t *)(vdi_scr.fb + (size_t)y * vdi_scr.pitch + (size_t)x * 4);
}

/* ---- the cursor (mo.lock held) ------------------------------------------------- */

static void cur_undraw(void)
{
    if (!mo.drawn)
        return;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int x = mo.dx + i, y = mo.dy + j;
            if (x >= 0 && y >= 0 && x < (int)vdi_scr.w && y < (int)vdi_scr.h)
                *fb_at(x, y) = mo.under[j * 16 + i];
        }
    mo.drawn = 0;
    vdi_mark(mo.dx, mo.dy, mo.dx + 15, mo.dy + 15);    /* X11e S1 */
}

static void cur_draw(short x, short y)
{
    cur_undraw();
    mo.dx = (short)(x - mo.hot_x);
    mo.dy = (short)(y - mo.hot_y);
    uint32_t m = rgb_of(mo.mask_pen), d = rgb_of(mo.data_pen);
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int px = mo.dx + i, py = mo.dy + j;
            if (px < 0 || py < 0 || px >= (int)vdi_scr.w || py >= (int)vdi_scr.h)
                continue;
            uint32_t *p = fb_at(px, py);
            mo.under[j * 16 + i] = *p;
            uint16_t bit = (uint16_t)(0x8000 >> i);
            if (mo.data[j] & bit)
                *p = d;
            else if (mo.mask[j] & bit)
                *p = m;
        }
    mo.drawn = 1;
    vdi_mark(mo.dx, mo.dy, mo.dx + 15, mo.dy + 15);
}

/* The default cursor vector: the form drawn where the mouse is, if shown. */
static void def_curv(short x, short y)
{
    mtx_lock(&mo.lock);
    if (mo.hide == 0)
        cur_draw(x, y);
    mtx_unlock(&mo.lock);
}

/* The mouse moved by (dx, dy): kept on the screen, through the motion
 * vector, the cursor drawn there.  mo.lock held. */
static void move_by(int64_t dx, int64_t dy)
{
    if (!dx && !dy)
        return;
    long nx = mo.x + dx, ny = mo.y + dy;
    short x = (short)(nx < 0 ? 0 : nx >= vdi_scr.w ? vdi_scr.w - 1 : nx);
    short y = (short)(ny < 0 ? 0 : ny >= vdi_scr.h ? vdi_scr.h - 1 : ny);
    mo.motv(&x, &y);
    mo.x = x < 0 ? 0 : x >= (short)vdi_scr.w ? (short)(vdi_scr.w - 1) : x;
    mo.y = y < 0 ? 0 : y >= (short)vdi_scr.h ? (short)(vdi_scr.h - 1) : y;
    mo.moved = 1;
    mo.curv(mo.x, mo.y);
    if (vdi_scr.virt)
        vdi_virt_out();     /* the cursor into a TOS screen's planes */
}

/* N6c: the mouse is GEM.PRG's, read from wsmouse in its loop and given to its screen's VDI
 * here -- a move, then the buttons' state (bit 0 left, bit 1 right), as the thread below gave
 * HID$'s */
void vdi_mouse_moved(int dx, int dy)
{
    mtx_lock(&mo.lock);
    move_by(dx, dy);
    mtx_unlock(&mo.lock);
}

/* N9e: a VNC viewer's pointer (VNCSRV.PRG, through GEM.PRG): to where it is, then its buttons,
 * kept apart from the mouse's as the bare-metal edition's remote ones were (rem_b) */
void vdi_mouse_remote(int x, int y, int b)
{
    mtx_lock(&mo.lock);
    move_by(x - mo.x, y - mo.y);
    mo.rem_b = (short)(b & 3);
    short sb = (short)(mo.hid_b | mo.rem_b);
    if (sb != mo.buttons) {
        short pressed = (short)(sb & ~mo.buttons);
        mo.buttons = (short)mo.butv(sb);
        if (pressed) {
            mo.presses++;
            mo.press_buttons = pressed;
        }
    }
    mtx_unlock(&mo.lock);
}

void vdi_mouse_buttons(int b)
{
    mtx_lock(&mo.lock);
    mo.hid_b = (short)(b & 3);
    short sb = (short)(mo.hid_b | mo.rem_b);
    if (sb != mo.buttons) {
        short pressed = (short)(sb & ~mo.buttons);
        mo.buttons = (short)mo.butv(sb);
        if (pressed) {
            mo.presses++;
            mo.press_buttons = pressed;
        }
    }
    mtx_unlock(&mo.lock);
}

/* ---- the thread ------------------------------------------------------------------ */

static int mouse_thread(void *arg)
{
    (void)arg;
    while (!mo.stop) {
        Fselect(TICK_MS, NULL, NULL, NULL);     /* the tick */
        int64_t o[5] = { 0 };               /* the fifth: the buttons' changes since asked */
        int have = mo.hid >= 0 && Fread(mo.hid, sizeof(o), o) == sizeof(o);
        mtx_lock(&mo.lock);
        mo.timv();
        if (have) {
            /* each state the buttons were in since asked, in turn: no
             * click between two ticks lost (HID$'s fifth word); the
             * movement before the first button let go -- a drag ends
             * where the mouse was let go, as it begins where it was
             * pressed (G5f's graf_rubberbox, its release and its last
             * move in one asking) */
            unsigned nch = (unsigned)((uint64_t)o[4] >> 60);
            int moved_yet = 0;
            for (unsigned k = 0; k <= nch && k <= 15; k++) {
                mo.hid_b = k < nch && k < 15 ? (short)(((uint64_t)o[4] >> (4 * k)) & 3) : (short)(o[2] & 3);
                short sb = (short)(mo.hid_b | mo.rem_b);
                if (sb == mo.buttons)
                    continue;
                if ((mo.buttons & ~sb) && !moved_yet) {
                    move_by(o[0], o[1]);
                    moved_yet = 1;
                }
                short pressed = (short)(sb & ~mo.buttons);
                mo.buttons = (short)mo.butv(sb);
                if (pressed) {
                    mo.presses++;
                    mo.press_buttons = pressed;
                }
            }
            if (!moved_yet)
                move_by(o[0], o[1]);
        }
        /* a remote viewer's pointer (VNC, the bare-metal edition's 0x23B, its D68; its
         * Sremote 4, C9d): where it is, its buttons' states in turn as
         * HID$'s; a machine with no mouse of its own has it too.  GemX:
         * VNC's pointer comes through GEM.PRG (vdi_mouse_remote, N9e) */
        struct {
            int64_t x, y, buttons, changes;
            int32_t cx[15], cy[15];
        } q;
        memset(&q, 0, sizeof(q));
        if (Sremote(4, &q, 0, 0) == 1) {
            /* each change where it was -- a click and a move away in one
             * asking: the click where it was made -- then where it is */
            unsigned nch = (unsigned)((uint64_t)q.changes >> 60);
            for (unsigned k = 0; k < nch && k < 15; k++) {
                mo.rem_b = (short)(((uint64_t)q.changes >> (4 * k)) & 3);
                short sb = (short)(mo.rem_b | mo.hid_b);
                move_by(q.cx[k] - mo.x, q.cy[k] - mo.y);
                if (sb == mo.buttons)
                    continue;
                short pressed = (short)(sb & ~mo.buttons);
                mo.buttons = (short)mo.butv(sb);
                if (pressed) {
                    mo.presses++;
                    mo.press_buttons = pressed;
                }
            }
            mo.rem_b = (short)(q.buttons & 3);
            short sb = (short)(mo.rem_b | mo.hid_b);
            if (sb != mo.buttons) {             /* more changes than were kept */
                short pressed = (short)(sb & ~mo.buttons);
                mo.buttons = (short)mo.butv(sb);
                if (pressed) {
                    mo.presses++;
                    mo.press_buttons = pressed;
                }
            }
            move_by(q.x - mo.x, q.y - mo.y);
        }
        mtx_unlock(&mo.lock);
    }
    return 0;
}

/* With the screen (screen_open, screen_close in vdi.c). */
/* GEM.PRG's shared memory, while this program runs under it (G5b): the
 * mouse is the server's, and so is the one cursor -- vq_mouse reads where
 * it is, v_hide_c, v_show_c and vsc_form ask the server and wait for it. */
static struct gem_state *gem;
static int gem_slot = -1;                   /* this program's slot: its share of the hiding, its form (GEM.PRG takes
                                             * them back when it ends) */

/* the program's connection to GEM.PRG (gemsys.c), not in the server itself */
static int under_gem(void)
{
    struct gem_state *g = gemsys_gem(&gem_slot);
    if (!g || memcmp(g->magic, GEM_MAGIC, sizeof(g->magic)) || g->size != sizeof(*g) ||
        g->server == (int32_t)getpid())
        return 0;
    gem = g;
    return 1;
}

/* The server told what the cursor is to be, and waited for (a second). */
static void gem_cursor(void)
{
    uint32_t seq = __atomic_add_fetch(&gem->cur_seq, 1, __ATOMIC_ACQ_REL);
    gemsys_wake();
    /* the server answers within microseconds, on another core; programs hide and show the cursor
     * around each rectangle they draw */
    for (int k = 0; k < 2000 && (int32_t)(__atomic_load_n(&gem->cur_done, __ATOMIC_ACQUIRE) - seq) < 0; k++)
        sched_yield();
    for (int k = 0; k < 1000 && (int32_t)(__atomic_load_n(&gem->cur_done, __ATOMIC_ACQUIRE) - seq) < 0; k++)
        usleep(1000);
}

void vdi_input_start(void)
{
    memset(&mo, 0, sizeof(mo));
    mtx_init(&mo.lock, mtx_plain | mtx_recursive);
    mo.x = (short)(vdi_scr.w / 2);
    mo.y = (short)(vdi_scr.h / 2);
    mo.hide = 1;                        /* hidden until v_show_c */
    mo.mask_pen = WHITE;
    mo.data_pen = BLACK;
    memcpy(mo.mask, arrow_mask, sizeof(mo.mask));
    memcpy(mo.data, arrow_data, sizeof(mo.data));
    mo.butv = def_butv;
    mo.motv = def_motv;
    mo.curv = def_curv;
    mo.timv = def_timv;
    mo.hid = -1;
    if (under_gem())
        return;                             /* GEM.PRG's mouse (G5b) */
    /* MOUSE: is the machine's mouse (one program's at a time: the bare-metal edition's own
     * pointer stands still meanwhile) */
    mo.hid = Fopen("MOUSE:", 0);
    if (thrd_create(&mo.thread, mouse_thread, NULL) == thrd_success)
        mo.running = 1;
}

void vdi_input_stop(void)
{
    if (mo.running) {
        mo.stop = 1;
        thrd_join(mo.thread, NULL);
        mo.running = 0;
    }
    mtx_lock(&mo.lock);
    cur_undraw();
    mtx_unlock(&mo.lock);
    if (mo.hid >= 0)
        Fclose(mo.hid);
    gem = NULL;                         /* the connection stays the program's (gemsys.c) */
    mtx_destroy(&mo.lock);
}

/* ---- the keys ----------------------------------------------------------------- */

static void tick(void)
{
    struct timespec ts = { 0, TICK_MS * 1000000L };
    thrd_sleep(&ts, NULL);
}

/* A key if one is waiting: its character, or 0x100 | its scan code for a
 * key that has none; -1 if none. */
static int key_poll(void)
{
    long c = Crawio(0xFF);                  /* TOS's: 0 none, else scan << 16 | character */
    if (!c)
        return -1;
    if (c & 0xFF)
        return (int)(c & 0xFF);
    return 0x100 | (int)((c >> 16) & 0xFF);
}

static int key_wait(void)
{
    int k;
    while ((k = key_poll()) < 0)
        tick();
    return k;
}

static int shift_held(void)
{
    return (int)(Kbshift(-1) & 3);
}

/* ---- the input devices ---------------------------------------------------------- */

#define DEV_LOCATOR 1
#define DEV_VALUATOR 2
#define DEV_CHOICE  3
#define DEV_STRING  4

static short in_mode(struct ws *w, int dev)
{
    return dev >= 1 && dev <= 4 && w->in_mode[dev] ? w->in_mode[dev] : 1;
}

/* GEM's terminator for a button: 20h the left, 21h the right. */
static short button_term(short b)
{
    return (short)(b & 1 ? 0x20 : 0x21);
}

static void locator(struct ws *w, short *c, short *pt, short *io, short *po)
{
    if (in_mode(w, DEV_LOCATOR) == 1) {         /* request: until a button or a key */
        mtx_lock(&mo.lock);
        mo.x = pt[0] < 0 ? 0 : pt[0] >= (short)vdi_scr.w ? (short)(vdi_scr.w - 1) : pt[0];
        mo.y = pt[1] < 0 ? 0 : pt[1] >= (short)vdi_scr.h ? (short)(vdi_scr.h - 1) : pt[1];
        unsigned seen = mo.presses;
        mtx_unlock(&mo.lock);
        short term = 0;
        for (;;) {
            int k = key_poll();
            if (k >= 0 && k < 0x100) {
                term = (short)k;
                break;
            }
            mtx_lock(&mo.lock);
            if (mo.presses != seen) {
                term = button_term(mo.press_buttons);
                mtx_unlock(&mo.lock);
                break;
            }
            mtx_unlock(&mo.lock);
            tick();
        }
        mtx_lock(&mo.lock);
        po[0] = mo.x;
        po[1] = mo.y;
        mtx_unlock(&mo.lock);
        io[0] = term;
        c[2] = 1;
        c[4] = 1;
        return;
    }
    /* sample: where it is; contrl[2] 1 if it moved, contrl[4] 1 and the
     * terminator if a key or a button came */
    static unsigned seen_presses;
    mtx_lock(&mo.lock);
    po[0] = mo.x;
    po[1] = mo.y;
    c[2] = (short)mo.moved;
    mo.moved = 0;
    int pressed = mo.presses != seen_presses;
    seen_presses = mo.presses;
    short pb = mo.press_buttons;
    mtx_unlock(&mo.lock);
    int k = key_poll();
    c[4] = 0;
    if (k >= 0 && k < 0x100) {
        io[0] = (short)k;
        c[4] = 1;
    } else if (pressed) {
        io[0] = button_term(pb);
        c[4] = 1;
    }
}

/* The valuator: Up and Down a step (Shift: ten), 1-100; a key with a
 * character ends it. */
static int valuator_key(int k, short *val)
{
    if (k == (0x100 | 0x48) || k == (0x100 | 0x50)) {
        int step = shift_held() ? 10 : 1;
        int v = *val + (k == (0x100 | 0x48) ? step : -step);
        *val = (short)(v < 1 ? 1 : v > 100 ? 100 : v);
        return 1;
    }
    return k >= 0 && k < 0x100 ? 2 : 0;
}

static void valuator(struct ws *w, short *c, short *in, short *io)
{
    short val = in[0], term = 0;
    int status = 0;
    if (in_mode(w, DEV_VALUATOR) == 1) {
        int k;
        while ((status = valuator_key(k = key_wait(), &val)) != 2)
            ;
        term = (short)k;
        c[4] = 2;
    } else {
        int k = key_poll();
        status = valuator_key(k, &val);
        if (status == 2)
            term = (short)k;
        c[4] = (short)(status == 0 ? 0 : status == 1 ? 1 : 2);
    }
    io[0] = val;
    io[1] = term;
}

/* The choice: F1-F10, 1-10. */
static void choice(struct ws *w, short *c, short *io)
{
    int k;
    if (in_mode(w, DEV_CHOICE) == 1) {
        while ((k = key_wait()) < (0x100 | 0x3B) || k > (0x100 | 0x44))
            ;
        io[0] = (short)(k - (0x100 | 0x3B) + 1);
        c[4] = 1;
        return;
    }
    k = key_poll();
    c[4] = 0;
    if (k >= (0x100 | 0x3B) && k <= (0x100 | 0x44)) {
        io[0] = (short)(k - (0x100 | 0x3B) + 1);
        c[4] = 1;
    }
}

/* The string: up to |max| keys, Return ending it; max < 0, each as its
 * scan code and character (GEM's), else its character.  Echoed at
 * echo_xy in the text's attributes if asked. */
static void string_in(struct ws *w, short *c, short *in, short *pt, short *io)
{
    int max = in[0] < 0 ? -in[0] : in[0], codes = in[0] < 0, echo = in[1], n = 0;
    int request = in_mode(w, DEV_STRING) == 1;
    while (n < max) {
        int k = request ? key_wait() : key_poll();
        if (k < 0 || k == '\r')
            break;
        if (k == 8 && !codes) {                 /* Backspace */
            if (n)
                n--;
        } else {
            io[n++] = (short)(codes ? (k & 0x100 ? (k & 0xFF) << 8 : k) : (k & 0x100 ? 0 : k));
        }
        if (echo)
            vdi_text_echo(w, pt[0], pt[1], io, n);
    }
    c[4] = (short)n;
}

/* ---- the alpha screen ---------------------------------------------------------- */

static struct {
    int on, row, col, rev, shown;
} al;

static void alpha_cells(struct ws *w, int *rows, int *cols, int *cw, int *ch)
{
    vdi_alpha_cell(w, cw, ch);
    *rows = *ch ? (int)vdi_scr.h / *ch : 0;
    *cols = *cw ? (int)vdi_scr.w / *cw : 0;
}

/* The alpha cursor: its cell inverted. */
static void alpha_cursor(struct ws *w)
{
    int rows, cols, cw, ch;
    alpha_cells(w, &rows, &cols, &cw, &ch);
    cairo_surface_flush(vdi_scr.surf);
    for (int y = al.row * ch; y < (al.row + 1) * ch && y < (int)vdi_scr.h; y++)
        for (int x = al.col * cw; x < (al.col + 1) * cw && x < (int)vdi_scr.w; x++)
            *fb_at(x, y) ^= vdi_scr.invert;
    cairo_surface_mark_dirty(vdi_scr.surf);
    vdi_mark(al.col * cw, al.row * ch, (al.col + 1) * cw - 1, (al.row + 1) * ch - 1);
    al.shown = !al.shown;
}

static void alpha_hide(struct ws *w)
{
    if (al.shown)
        alpha_cursor(w);
}

static void alpha_show(struct ws *w)
{
    if (al.on && !al.shown)
        alpha_cursor(w);
}

/* White over the cells from (r1, c1) to the line's end, and the lines
 * after it to r2. */
static void alpha_erase(struct ws *w, int r1, int c1, int r2)
{
    int rows, cols, cw, ch;
    alpha_cells(w, &rows, &cols, &cw, &ch);
    cairo_save(w->cr);
    cairo_reset_clip(w->cr);
    cairo_set_operator(w->cr, CAIRO_OPERATOR_SOURCE);
    vdi_source_raw(w->cr, WHITE);
    cairo_rectangle(w->cr, c1 * cw, r1 * ch, vdi_scr.w - c1 * cw, ch);
    if (r2 > r1)
        cairo_rectangle(w->cr, 0, (r1 + 1) * ch, vdi_scr.w, (r2 - r1) * ch);
    cairo_fill(w->cr);
    cairo_restore(w->cr);
    cairo_surface_flush(vdi_scr.surf);
}

void vdi_escape(struct ws *w, short sub, short *c, short *in, short *pt, short *io, short *po)
{
    (void)po;
    int rows, cols, cw, ch;
    alpha_cells(w, &rows, &cols, &cw, &ch);
    switch (sub) {
    case 1:                                         /* vq_chcells */
        io[0] = (short)rows;
        io[1] = (short)cols;
        c[4] = 2;
        return;
    case 2:                                         /* v_exit_cur */
    case 3:                                         /* v_enter_cur */
        alpha_hide(w);
        alpha_erase(w, 0, 0, rows);
        al.on = sub == 3;
        al.row = al.col = 0;
        al.rev = 0;
        alpha_show(w);
        return;
    case 15:                                        /* vq_curaddress */
        io[0] = (short)(al.row + 1);
        io[1] = (short)(al.col + 1);
        c[4] = 2;
        return;
    case 16:                                        /* vq_tabstatus: the mouse */
        io[0] = 1;
        c[4] = 1;
        return;
    case 18:                                        /* v_dspcur(x, y) */
        mtx_lock(&mo.lock);
        mo.x = pt[0];
        mo.y = pt[1];
        cur_draw(mo.x, mo.y);
        mtx_unlock(&mo.lock);
        return;
    case 19:                                        /* v_rmcur */
        mtx_lock(&mo.lock);
        cur_undraw();
        mtx_unlock(&mo.lock);
        return;
    }
    if (sub < 4 || sub > 14) {                      /* the printers' and the other dialects' (vdix.c) */
        vdix_escape(w, sub, c, in, pt, io, po);
        return;
    }
    alpha_hide(w);
    switch (sub) {
    case 4: if (al.row > 0) al.row--; break;        /* v_curup */
    case 5: if (al.row < rows - 1) al.row++; break; /* v_curdown */
    case 6: if (al.col < cols - 1) al.col++; break; /* v_curright */
    case 7: if (al.col > 0) al.col--; break;        /* v_curleft */
    case 8: al.row = al.col = 0; break;             /* v_curhome */
    case 9: alpha_erase(w, al.row, al.col, rows - 1); break;   /* v_eeos */
    case 10: alpha_erase(w, al.row, al.col, al.row); break;    /* v_eeol */
    case 11:                                        /* vs_curaddress(row, col), from 1 */
        al.row = in[0] < 1 ? 0 : in[0] > rows ? rows - 1 : in[0] - 1;
        al.col = in[1] < 1 ? 0 : in[1] > cols ? cols - 1 : in[1] - 1;
        break;
    case 12: {                                      /* v_curtext: no further than the line */
        int n = c[3] < cols - al.col ? c[3] : cols - al.col;
        if (n > 0) {
            vdi_alpha_text(w, al.col * cw, al.row * ch, in, n, al.rev);
            al.col = al.col + n < cols ? al.col + n : cols - 1;
        }
        break;
    }
    case 13: al.rev = 1; break;                     /* v_rvon */
    case 14: al.rev = 0; break;                     /* v_rvoff */
    default:                                        /* the other dialects' escapes (vdix.c) */
        vdix_escape(w, sub, c, in, pt, io, po);
        return;
    }
    alpha_show(w);
}

/* ---- the opcodes ------------------------------------------------------------- */

static void *vec_at(const short *c)
{
    uint64_t a = (uint16_t)c[0] | (uint64_t)(uint16_t)c[1] << 16 | (uint64_t)(uint16_t)c[2] << 32 |
                 (uint64_t)(uint16_t)c[3] << 48;
    return (void *)(uintptr_t)a;
}

static void vec_put(short *c, void *p)
{
    uint64_t a = (uint64_t)(uintptr_t)p;
    for (int k = 0; k < 4; k++)
        c[k] = (short)(a >> (16 * k));
}

/* A vector exchanged: the new one in contrl[7-10], the old given back in
 * contrl[11-14]; a null new one the VDI's own. */
#define EXCHANGE(field, def)                                    \
    do {                                                        \
        mtx_lock(&mo.lock);                                     \
        vec_put(c + 11, (void *)mo.field);                      \
        void *n = vec_at(c + 7);                                \
        mo.field = n ? (__typeof__(mo.field))n : def;           \
        mtx_unlock(&mo.lock);                                   \
    } while (0)

void vdi_input(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po)
{
    switch (op) {
    case 28: locator(w, c, pt, io, po); break;
    case 29: valuator(w, c, in, io); break;
    case 30: choice(w, c, io); break;
    case 31: string_in(w, c, in, pt, io); break;
    case 33:                                        /* vsin_mode(device, mode) */
        if (in[0] >= 1 && in[0] <= 4)
            w->in_mode[in[0]] = in[1] == 2 ? 2 : 1;
        io[0] = in_mode(w, in[0]);
        c[4] = 1;
        break;
    case 115:                                       /* vqin_mode(device) */
        io[0] = in_mode(w, in[0]);
        c[4] = 1;
        break;
    case 111:                                       /* vsc_form(37 words) */
        if (gem) {
            memcpy(gem->cur_form, in, sizeof(gem->cur_form));
            gem->form_owner = (int16_t)(gem_slot > 0 && gem_slot < GEM_SLOTS ? gem_slot : 0);
            __atomic_add_fetch(&gem->form_seq, 1, __ATOMIC_ACQ_REL);
            gem_cursor();
            break;
        }
        mtx_lock(&mo.lock);
        cur_undraw();
        mo.hot_x = in[0] & 15;
        mo.hot_y = in[1] & 15;
        mo.mask_pen = vdi_clamp_pen(in[3]);
        mo.data_pen = vdi_clamp_pen(in[4]);
        for (int k = 0; k < 16; k++) {
            mo.mask[k] = (uint16_t)in[5 + k];
            mo.data[k] = (uint16_t)in[21 + k];
        }
        if (mo.hide == 0)
            cur_draw(mo.x, mo.y);
        mtx_unlock(&mo.lock);
        break;
    case 122:                                       /* v_show_c(reset) */
        if (gem) {
            volatile int32_t *own = gem_slot > 0 && gem_slot < GEM_SLOTS ? &gem->slot[gem_slot].cur_hide : NULL;
            if (!in[0]) {
                __atomic_store_n(&gem->cur_hide, 0, __ATOMIC_RELEASE);
                if (own)
                    __atomic_store_n(own, 0, __ATOMIC_RELEASE);
            } else if (!own || __atomic_load_n(own, __ATOMIC_ACQUIRE) > 0) {
                /* a show undoes this program's own hides, not another's */
                if (own)
                    __atomic_sub_fetch(own, 1, __ATOMIC_ACQ_REL);
                if (__atomic_sub_fetch(&gem->cur_hide, 1, __ATOMIC_ACQ_REL) < 0)
                    __atomic_store_n(&gem->cur_hide, 0, __ATOMIC_RELEASE);
            }
            gem_cursor();
            break;
        }
        mtx_lock(&mo.lock);
        if (!in[0])
            mo.hide = 0;
        else if (mo.hide > 0)
            mo.hide--;
        if (mo.hide == 0)
            mo.curv(mo.x, mo.y);
        mtx_unlock(&mo.lock);
        break;
    case 123:                                       /* v_hide_c */
        if (gem) {
            if (gem_slot > 0 && gem_slot < GEM_SLOTS)
                __atomic_add_fetch(&gem->slot[gem_slot].cur_hide, 1, __ATOMIC_ACQ_REL);
            __atomic_add_fetch(&gem->cur_hide, 1, __ATOMIC_ACQ_REL);
            gem_cursor();
            break;
        }
        mtx_lock(&mo.lock);
        mo.hide++;
        cur_undraw();
        mtx_unlock(&mo.lock);
        break;
    case 124:                                       /* vq_mouse */
        if (gem) {
            io[0] = gem->mbutton;
            po[0] = gem->mx;
            po[1] = gem->my;
            c[4] = 1;
            c[2] = 1;
            break;
        }
        mtx_lock(&mo.lock);
        io[0] = mo.buttons;
        po[0] = mo.x;
        po[1] = mo.y;
        mtx_unlock(&mo.lock);
        c[4] = 1;
        c[2] = 1;
        break;
    case 125: EXCHANGE(butv, def_butv); break;      /* vex_butv */
    case 126: EXCHANGE(motv, def_motv); break;      /* vex_motv */
    case 127: EXCHANGE(curv, def_curv); break;      /* vex_curv */
    case 118:                                       /* vex_timv: and the tick's ms */
        EXCHANGE(timv, def_timv);
        io[0] = TICK_MS;
        c[4] = 1;
        break;
    case 128:                                       /* vq_key_s: Shift, Control, Alternate */
        io[0] = (short)(Kbshift(-1) & 0x0F);
        c[4] = 1;
        break;
    }
}

/* ---- the bindings ------------------------------------------------------------ */

static void icall(short *contrl, short *in, short *pt, short *io, short *po)
{
    static short dummy[64];
    VDIPB pb = { contrl, in ? in : dummy, pt ? pt : dummy, io ? io : dummy, po ? po : dummy };
    vdi(&pb);
}

short vsin_mode(short h, short dev, short mode)
{
    short c[16] = { 33, 0, 0, 2, 0, 0, h }, in[2] = { dev, mode }, io[1] = { 0 };
    icall(c, in, NULL, io, NULL);
    return io[0];
}

void vqin_mode(short h, short dev, short *mode)
{
    short c[16] = { 115, 0, 0, 1, 0, 0, h }, in[1] = { dev }, io[1] = { 0 };
    icall(c, in, NULL, io, NULL);
    *mode = io[0];
}

static short locator_call(short h, short x, short y, short *xout, short *yout, short *term)
{
    short c[16] = { 28, 1, 0, 0, 0, 0, h }, pt[2] = { x, y }, io[1] = { 0 }, po[2] = { x, y };
    icall(c, NULL, pt, io, po);
    *xout = po[0];
    *yout = po[1];
    *term = io[0];
    return (short)(c[4] << 1 | c[2]);
}

void vrq_locator(short h, short x, short y, short *xout, short *yout, short *term)
{
    locator_call(h, x, y, xout, yout, term);
}

short vsm_locator(short h, short x, short y, short *xout, short *yout, short *term)
{
    return locator_call(h, x, y, xout, yout, term);
}

static short valuator_call(short h, short in_val, short *out, short *term)
{
    short c[16] = { 29, 0, 0, 1, 0, 0, h }, in[1] = { in_val }, io[2] = { in_val, 0 };
    icall(c, in, NULL, io, NULL);
    *out = io[0];
    *term = io[1];
    return c[4];
}

void vrq_valuator(short h, short in_val, short *out, short *term)
{
    valuator_call(h, in_val, out, term);
}

void vsm_valuator(short h, short in_val, short *out, short *term, short *status)
{
    *status = valuator_call(h, in_val, out, term);
}

void vrq_choice(short h, short ch_in, short *ch_out)
{
    short c[16] = { 30, 0, 0, 1, 0, 0, h }, in[1] = { ch_in }, io[1] = { ch_in };
    icall(c, in, NULL, io, NULL);
    *ch_out = io[0];
}

short vsm_choice(short h, short *choice)
{
    short c[16] = { 30, 0, 0, 0, 0, 0, h }, io[1] = { 0 };
    icall(c, NULL, NULL, io, NULL);
    if (c[4])
        *choice = io[0];
    return c[4];
}

/* The keys as UTF-8 into str (max < 0: each key's character, its scan
 * code dropped). */
static short string_call(short h, short max, short echo, short *echo_xy, char *str)
{
    short c[16] = { 31, 1, 0, 2, 0, 0, h }, in[2] = { max, echo }, io[256];
    int n = max < 0 ? -max : max;
    if (n > 255)
        in[0] = (short)(max < 0 ? -255 : 255);
    icall(c, in, echo_xy, io, NULL);
    for (int k = 0; k < c[4]; k++)
        io[k] = (short)(max < 0 ? io[k] & 0xFF : io[k]);
    char *s = vdi_utf8(io, c[4]);
    strcpy(str, s ? s : "");
    free(s);
    return c[4];
}

void vrq_string(short h, short max, short echo, short *echo_xy, char *str)
{
    string_call(h, max, echo, echo_xy, str);
}

short vsm_string(short h, short max, short echo, short *echo_xy, char *str)
{
    return string_call(h, max, echo, echo_xy, str);
}

void vsc_form(short h, MFORM *form)
{
    short c[16] = { 111, 0, 0, 37, 0, 0, h };
    icall(c, (short *)form, NULL, NULL, NULL);
}

void v_show_c(short h, short reset)
{
    short c[16] = { 122, 0, 0, 1, 0, 0, h }, in[1] = { reset };
    icall(c, in, NULL, NULL, NULL);
}

void v_hide_c(short h)
{
    short c[16] = { 123, 0, 0, 0, 0, 0, h };
    icall(c, NULL, NULL, NULL, NULL);
}

void vq_mouse(short h, short *status, short *x, short *y)
{
    short c[16] = { 124, 0, 0, 0, 0, 0, h }, io[1] = { 0 }, po[2] = { 0 };
    icall(c, NULL, NULL, io, po);
    *status = io[0];
    *x = po[0];
    *y = po[1];
}

static short exchange(short op, short h, void *new_vec, void **old_vec)
{
    short c[16] = { op, 0, 0, 0, 0, 0, h }, io[1] = { 0 };
    vec_put(c + 7, new_vec);
    icall(c, NULL, NULL, io, NULL);
    *old_vec = vec_at(c + 11);
    return io[0];
}

void vex_butv(short h, void *new_vec, void **old_vec) { exchange(125, h, new_vec, old_vec); }
void vex_motv(short h, void *new_vec, void **old_vec) { exchange(126, h, new_vec, old_vec); }
void vex_curv(short h, void *new_vec, void **old_vec) { exchange(127, h, new_vec, old_vec); }

void vex_timv(short h, void *new_vec, void **old_vec, short *tim_conv)
{
    *tim_conv = exchange(118, h, new_vec, old_vec);
}

void vq_key_s(short h, short *state)
{
    short c[16] = { 128, 0, 0, 0, 0, 0, h }, io[1] = { 0 };
    icall(c, NULL, NULL, io, NULL);
    *state = io[0];
}

/* the escapes */
static void esc(short h, short sub, short npt, short *pt, short nin, short *in, short *io)
{
    short c[16] = { 5, npt, 0, nin, 0, sub, h };
    icall(c, in, pt, io, NULL);
}

void vq_chcells(short h, short *rows, short *cols)
{
    short io[2] = { 0 };
    esc(h, 1, 0, NULL, 0, NULL, io);
    *rows = io[0];
    *cols = io[1];
}

void v_exit_cur(short h) { esc(h, 2, 0, NULL, 0, NULL, NULL); }
void v_enter_cur(short h) { esc(h, 3, 0, NULL, 0, NULL, NULL); }
void v_curup(short h) { esc(h, 4, 0, NULL, 0, NULL, NULL); }
void v_curdown(short h) { esc(h, 5, 0, NULL, 0, NULL, NULL); }
void v_curright(short h) { esc(h, 6, 0, NULL, 0, NULL, NULL); }
void v_curleft(short h) { esc(h, 7, 0, NULL, 0, NULL, NULL); }
void v_curhome(short h) { esc(h, 8, 0, NULL, 0, NULL, NULL); }
void v_eeos(short h) { esc(h, 9, 0, NULL, 0, NULL, NULL); }
void v_eeol(short h) { esc(h, 10, 0, NULL, 0, NULL, NULL); }
void v_rvon(short h) { esc(h, 13, 0, NULL, 0, NULL, NULL); }
void v_rvoff(short h) { esc(h, 14, 0, NULL, 0, NULL, NULL); }
void v_hardcopy(short h) { esc(h, 17, 0, NULL, 0, NULL, NULL); }
void v_rmcur(short h) { esc(h, 19, 0, NULL, 0, NULL, NULL); }

void vs_curaddress(short h, short row, short col)
{
    short in[2] = { row, col };
    esc(h, 11, 0, NULL, 2, in, NULL);
}

void v_curtext(short h, const char *s)
{
    short in[512];
    esc(h, 12, 0, NULL, (short)vdi_codes(s, in, 512), in, NULL);
}

void vq_curaddress(short h, short *row, short *col)
{
    short io[2] = { 0 };
    esc(h, 15, 0, NULL, 0, NULL, io);
    *row = io[0];
    *col = io[1];
}

short vq_tabstatus(short h)
{
    short io[1] = { 0 };
    esc(h, 16, 0, NULL, 0, NULL, io);
    return io[0];
}

void v_dspcur(short h, short x, short y)
{
    short pt[2] = { x, y };
    esc(h, 18, 1, pt, 0, NULL, NULL);
}
