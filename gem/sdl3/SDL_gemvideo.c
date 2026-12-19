/* GemX -- SDL 3's video on GEM, libSDL3.so.0's "gem" driver (N6h).
 * SPDX-License-Identifier: Zlib (as SDL's)
 *
 * The bare-metal edition's driver (its SDL video driver, G12, D64), on GemX:
 * SDL's own build, unpatched, takes it as its private driver
 * (SDL_VIDEO_DRIVER_PRIVATE, PRIVATE_bootstrap, the first SDL tries).  A
 * key past ASCII comes from GemX's AES as its Unicode (ot_key_char; a
 * byte past 0x7F GemX's PC code page's, CODEPAGE, D33) as text.
 *
 * The program is a GEM program of its own (AES.SLB, VDI.SLB).  An SDL
 * window is an AES window, its work area the window's pixels: a
 * framebuffer of the library's, XRGB8888, rows a multiple of 16 pixels as
 * VDI.SLB's 32-plane memory forms have them, copied to the screen by
 * vro_cpyfm, clipped to each of the window's visible rectangles.  Events
 * are evnt_multi's: the window's messages (redraw, topped, moved, sized,
 * fulled, closed), the keys (a key down and up each, its ST/PC scan code
 * as SDL's through the Linux table -- the same codes -- its text as UTF-8,
 * on GemX the layout's Atari character's), the shift keys as
 * SDL's modifier keys from GEM's shift state, and the mouse as
 * graf_mkstate sees it each time events are pumped.  A window larger
 * than the desktop is made as large as it.  Full screen is the program's
 * own screen, as a TOS game takes it: the screen and the mouse held
 * (wind_update's BEG_UPDATE and BEG_MCTRL), so that nothing else draws,
 * the framebuffer the screen's size copied to it whole, what was there
 * kept and put back after, as form_dial's FMD_START and FMD_FINISH do.
 */
#include "SDL_internal.h"

#ifdef SDL_VIDEO_DRIVER_PRIVATE

#include "video/SDL_sysvideo.h"
#include "video/SDL_pixels_c.h"
#include "events/SDL_events_c.h"
#include "events/SDL_keyboard_c.h"
#include "events/SDL_mouse_c.h"
#include "events/SDL_windowevents_c.h"
#include "events/scancodes_linux.h"

#include <aes.h>
#include <vdi.h>
#include "codepages.h"     /* the Atari character sets */

/* GemX calls a libaes may lack: weak, declared before their first use */
extern long ot_key_pc(void) __attribute__((weak));
extern short ot_screen_own(short on) __attribute__((weak));   /* (X15b: a libaes without it: shown at each frame's end) */

#define GEM_NAME "gem"

/* evnt_multi's and graf_mkstate's shift state */
#ifndef K_RSHIFT
#define K_RSHIFT    0x0001
#define K_LSHIFT    0x0002
#define K_CTRL      0x0004
#define K_ALT       0x0008
#endif

struct SDL_WindowData {
    short handle;
    short kind;
    GRECT work;
    bool open;
    Uint32 *pixels;
    int stride;                             /* bytes a row: a multiple of 64 (16 pixels) */
    int w, h;
    bool full;                              /* the program's own screen */
};

static short ap = -1, vh;
static GRECT desk;
static short scr_w, scr_h;
static char utf8[8];
static short last_x = -1, last_y = -1, last_b;

static SDL_Window *window_of(SDL_VideoDevice *_this, short handle)
{
    for (SDL_Window *w = _this->windows; w; w = w->next)
        if (w->internal && w->internal->handle == handle)
            return w;
    return NULL;
}

/* the window's pixels in rect (work-area coordinates) onto the screen */
static void blit(SDL_WindowData *d, SDL_Rect r)
{
    if (!d->open || !d->pixels)
        return;
    if (r.x < 0) r.w += r.x, r.x = 0;
    if (r.y < 0) r.h += r.y, r.y = 0;
    if (r.x + r.w > d->w) r.w = d->w - r.x;
    if (r.y + r.h > d->h) r.h = d->h - r.y;
    if (r.w <= 0 || r.h <= 0)
        return;
    MFDB src = { d->pixels, (short)(d->stride / 4), (short)d->h, (short)(d->stride / 64), 0, 32, 0, 0, 0 };
    MFDB scr = { 0 };
    if (d->full) {                          /* the screen is the program's: no windows to clip to */
        short pxy[8] = { (short)r.x, (short)r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1),
                         (short)r.x, (short)r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1) };
        graf_mouse(M_OFF, NULL);
        vro_cpyfm(vh, S_ONLY, pxy, &src, &scr);
        graf_mouse(M_ON, NULL);
        if (!ot_screen_own) {               /* a libaes without it: the update let go and taken again, the frame shown */
            wind_update(END_UPDATE);
            wind_update(BEG_UPDATE);
        }
        return;
    }
    GRECT want = { (short)(d->work.g_x + r.x), (short)(d->work.g_y + r.y), (short)r.w, (short)r.h }, v;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(d->handle, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    while (v.g_w && v.g_h) {
        short x1 = v.g_x > want.g_x ? v.g_x : want.g_x, y1 = v.g_y > want.g_y ? v.g_y : want.g_y;
        short x2 = (short)((v.g_x + v.g_w < want.g_x + want.g_w ? v.g_x + v.g_w : want.g_x + want.g_w) - 1);
        short y2 = (short)((v.g_y + v.g_h < want.g_y + want.g_h ? v.g_y + v.g_h : want.g_y + want.g_h) - 1);
        if (x1 <= x2 && y1 <= y2) {
            short clip[4] = { x1, y1, x2, y2 };
            vs_clip(vh, 1, clip);
            short pxy[8] = { (short)(x1 - d->work.g_x), (short)(y1 - d->work.g_y), (short)(x2 - d->work.g_x),
                             (short)(y2 - d->work.g_y), x1, y1, x2, y2 };
            vro_cpyfm(vh, S_ONLY, pxy, &src, &scr);
        }
        wind_get(d->handle, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
    short none[4] = { 0, 0, 0, 0 };
    vs_clip(vh, 0, none);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/* ---- the framebuffer ---- */

static bool GEM_CreateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, SDL_PixelFormat *format,
                                           void **pixels, int *pitch)
{
    SDL_WindowData *d = window->internal;
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    SDL_free(d->pixels);
    d->stride = ((w + 15) & ~15) * 4;
    d->pixels = SDL_calloc((size_t)d->stride, (size_t)(h > 0 ? h : 1));
    if (!d->pixels)
        return false;
    d->w = w, d->h = h;
    *format = SDL_PIXELFORMAT_XRGB8888;
    *pixels = d->pixels;
    *pitch = d->stride;
    return true;
}

static bool GEM_UpdateWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, const SDL_Rect *rects,
                                           int numrects)
{
    SDL_WindowData *d = window->internal;
    for (int i = 0; i < numrects; i++)
        blit(d, rects[i]);
    return true;
}

static void GEM_DestroyWindowFramebuffer(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (d) {
        SDL_free(d->pixels);
        d->pixels = NULL;
    }
}

/* ---- windows ---- */

static void outer_of(SDL_WindowData *d, int x, int y, int w, int h, GRECT *o)
{
    if (!d->kind) {                         /* SDL_WINDOW_BORDERLESS: no frame */
        *o = (GRECT){ (short)x, (short)y, (short)w, (short)h };
        return;
    }
    wind_calc(WC_BORDER, d->kind, (short)x, (short)y, (short)w, (short)h, &o->g_x, &o->g_y, &o->g_w, &o->g_h);
}

static bool GEM_CreateWindow(SDL_VideoDevice *_this, SDL_Window *window, SDL_PropertiesID props)
{
    SDL_WindowData *d = SDL_calloc(1, sizeof(*d));
    if (!d)
        return false;
    d->kind = (window->flags & SDL_WINDOW_BORDERLESS) ? 0 :
        (short)(NAME | MOVER | CLOSER | ((window->flags & SDL_WINDOW_RESIZABLE) ? (SIZER | FULLER) : 0));
    int w = window->windowed.w > 0 ? window->windowed.w : window->w;
    int h = window->windowed.h > 0 ? window->windowed.h : window->h;
    int x = window->x, y = window->y;       /* full screen comes after: SetWindowFullscreen */
    GRECT o;
    outer_of(d, 0, 0, w, h, &o);
    if (o.g_w > desk.g_w)                   /* larger than the desktop: as large as it, frame and all */
        w -= o.g_w - desk.g_w, o.g_w = desk.g_w;
    if (o.g_h > desk.g_h)
        h -= o.g_h - desk.g_h, o.g_h = desk.g_h;
    if (SDL_WINDOWPOS_ISUNDEFINED(window->x) || SDL_WINDOWPOS_ISCENTERED(window->x) || x + o.g_x < desk.g_x ||
        x + o.g_x + o.g_w > desk.g_x + desk.g_w)
        x = desk.g_x + (desk.g_w > o.g_w ? (desk.g_w - o.g_w) / 2 : 0) - o.g_x;
    if (SDL_WINDOWPOS_ISUNDEFINED(window->y) || SDL_WINDOWPOS_ISCENTERED(window->y) || y + o.g_y < desk.g_y ||
        y + o.g_y + o.g_h > desk.g_y + desk.g_h)
        y = desk.g_y + (desk.g_h > o.g_h ? (desk.g_h - o.g_h) / 2 : 0) - o.g_y;
    outer_of(d, x, y, w, h, &o);
    d->handle = wind_create(d->kind, o.g_x, o.g_y, o.g_w, o.g_h);
    if (d->handle <= 0) {
        SDL_free(d);
        return SDL_SetError("no AES window left");
    }
    d->work = (GRECT){ (short)x, (short)y, (short)w, (short)h };
    window->x = x, window->y = y, window->w = w, window->h = h;
    window->floating = window->windowed = (SDL_Rect){ x, y, w, h };
    window->internal = d;
    if (d->kind)
        wind_set_str(d->handle, WF_NAME, window->title ? window->title : "SDL");
    return true;
}

static void GEM_SetWindowTitle(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (d && d->kind)
        wind_set_str(d->handle, WF_NAME, window->title ? window->title : "");
}

static void GEM_ShowWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (!d || d->open)
        return;
    GRECT o;
    outer_of(d, d->work.g_x, d->work.g_y, d->work.g_w, d->work.g_h, &o);
    wind_open(d->handle, o.g_x, o.g_y, o.g_w, o.g_h);
    wind_get(d->handle, WF_WORKXYWH, &d->work.g_x, &d->work.g_y, &d->work.g_w, &d->work.g_h);
    d->open = true;
    SDL_SetMouseFocus(window);
    SDL_SetKeyboardFocus(window);
}

static void GEM_HideWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (d && d->open) {
        wind_close(d->handle);
        d->open = false;
    }
}

static void GEM_RaiseWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (d && d->open)
        wind_set(d->handle, WF_TOP, 0, 0, 0, 0);
}

static void move_to(SDL_WindowData *d, int x, int y, int w, int h)
{
    GRECT o;
    outer_of(d, x, y, w, h, &o);
    wind_set(d->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
    if (d->open)
        wind_get(d->handle, WF_WORKXYWH, &d->work.g_x, &d->work.g_y, &d->work.g_w, &d->work.g_h);
    else
        d->work = (GRECT){ (short)x, (short)y, (short)w, (short)h };
}

static bool GEM_SetWindowPosition(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    move_to(d, window->pending.x, window->pending.y, d->work.g_w, d->work.g_h);
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_MOVED, d->work.g_x, d->work.g_y);
    return true;
}

static void GEM_SetWindowSize(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    move_to(d, d->work.g_x, d->work.g_y, window->pending.w, window->pending.h);
    SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, d->work.g_w, d->work.g_h);
}

/* ---- the pointer (X15d) ----
 * GEM's pointer is the screen's one: a program that hides its pointer (SDL_HideCursor -- Hatari, a game drawing
 * its own) hides GEM's while the screen is its own (full screen); in a window GEM's stays, the desktop's too.
 * graf_mouse's M_OFF and M_ON are counted, so a blit's own pair nests inside. */
static bool ptr_want_hidden, ptr_hidden, screen_full;

static void pointer_apply(void)
{
    bool h = ptr_want_hidden && screen_full;
    if (h && !ptr_hidden)
        graf_mouse(M_OFF, NULL);
    else if (!h && ptr_hidden)
        graf_mouse(M_ON, NULL);
    ptr_hidden = h;
}

static SDL_Cursor *GEM_NewCursor(void)      /* GEM's arrow, whatever SDL asks for: the AES has the one form */
{
    return (SDL_Cursor *)SDL_calloc(1, sizeof(SDL_Cursor));
}

static SDL_Cursor *GEM_CreateCursor(SDL_Surface *surface, int hot_x, int hot_y)
{
    (void)surface, (void)hot_x, (void)hot_y;
    return GEM_NewCursor();
}

static SDL_Cursor *GEM_CreateSystemCursor(SDL_SystemCursor id)
{
    (void)id;
    return GEM_NewCursor();
}

static void GEM_FreeCursor(SDL_Cursor *cursor)
{
    SDL_free(cursor);
}

static bool GEM_ShowCursor(SDL_Cursor *cursor)  /* NULL: hidden */
{
    ptr_want_hidden = cursor == NULL;
    pointer_apply();
    return true;
}

/* the program's own screen: taken, what was on it kept (form_dial's
 * FMD_START, which keeps 3 pixels round what it is given); given back,
 * the screen as it was put back */
static void own_screen(SDL_WindowData *d, bool take)
{
    if (take == d->full)
        return;
    if (take) {
        wind_update(BEG_UPDATE);
        wind_update(BEG_MCTRL);
        form_dial(FMD_START, 0, 0, 0, 0, 3, 3, (short)(scr_w - 6), (short)(scr_h - 6));
        d->full = true;
        if (ot_screen_own)
            ot_screen_own(1);               /* GEM.PRG shows each frame as it is drawn, the update held all along */
        screen_full = true;
        pointer_apply();
    } else {
        screen_full = false;
        pointer_apply();                    /* GEM's pointer back before the screen is */
        d->full = false;
        if (ot_screen_own)
            ot_screen_own(0);
        form_dial(FMD_FINISH, 0, 0, 0, 0, 3, 3, (short)(scr_w - 6), (short)(scr_h - 6));
        wind_update(END_MCTRL);
        wind_update(END_UPDATE);
    }
}

static SDL_FullscreenResult GEM_SetWindowFullscreen(SDL_VideoDevice *_this, SDL_Window *window,
                                                       SDL_VideoDisplay *display, SDL_FullscreenOp op)
{
    SDL_WindowData *d = window->internal;
    if (!d)
        return SDL_FULLSCREEN_FAILED;
    own_screen(d, op != SDL_FULLSCREEN_OP_LEAVE);
    if (d->full)
        SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, scr_w, scr_h);
    else
        SDL_SendWindowEvent(window, SDL_EVENT_WINDOW_RESIZED, d->work.g_w, d->work.g_h);
    return SDL_FULLSCREEN_SUCCEEDED;
}

static bool GEM_GetDisplayUsableBounds(SDL_VideoDevice *_this, SDL_VideoDisplay *display, SDL_Rect *rect)
{
    *rect = (SDL_Rect){ desk.g_x, desk.g_y, desk.g_w, desk.g_h };
    return true;
}

static void GEM_DestroyWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    SDL_WindowData *d = window->internal;
    if (!d)
        return;
    own_screen(d, false);
    if (d->open)
        wind_close(d->handle);
    wind_delete(d->handle);
    SDL_free(d->pixels);
    SDL_free(d);
    window->internal = NULL;
}

/* ---- events ---- */

/* X15: the PC's modifiers as GEM.PRG read them (ot_key_pc's PCK_*), each change a key of SDL's down or up --
 * AltGr SDL's right Alt (Hatari's shortcuts), the Windows keys its GUI keys */
static bool pc_keys;                        /* the server gives PC keys: the ST's shift state not used */
extern long ot_key_pc(void) __attribute__((weak));     /* (a libaes without it: the ST's keys, as before) */

static void pc_mods(long pc)
{
    static const struct {
        long bit;
        unsigned raw;
        SDL_Scancode sc;
    } m[] = { { PCK_LSHIFT, 42, SDL_SCANCODE_LSHIFT }, { PCK_RSHIFT, 54, SDL_SCANCODE_RSHIFT },
              { PCK_LCTRL, 29, SDL_SCANCODE_LCTRL }, { PCK_RCTRL, 97, SDL_SCANCODE_RCTRL },
              { PCK_LALT, 56, SDL_SCANCODE_LALT }, { PCK_ALTGR, 100, SDL_SCANCODE_RALT },
              { PCK_LMETA, 125, SDL_SCANCODE_LGUI }, { PCK_RMETA, 126, SDL_SCANCODE_RGUI } };
    static long last;
    for (size_t i = 0; i < SDL_arraysize(m); i++)
        if ((pc ^ last) & m[i].bit)
            SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, m[i].raw, m[i].sc, (pc & m[i].bit) != 0);
    last = pc & (PCK_LSHIFT | PCK_RSHIFT | PCK_LCTRL | PCK_RCTRL | PCK_LALT | PCK_ALTGR | PCK_LMETA | PCK_RMETA);
}

/* X15: a key as the PC has it: its Linux keycode SDL's scancode (SDL's own Linux table), pressed or let go -- a
 * game's key held is held -- and on its press the character GEM made of it, as text */
static bool pc_key(short k)
{
    long pc = ot_key_pc ? ot_key_pc() : 0;
    unsigned code = (unsigned)(pc & PCK_CODE);
    if (!pc || !code)
        return false;
    pc_keys = true;
    pc_mods(pc);
    bool down = !(pc & PCK_UP);
    SDL_Scancode sc = code < SDL_arraysize(linux_scancode_table) ? linux_scancode_table[code] : SDL_SCANCODE_UNKNOWN;
    if (sc != SDL_SCANCODE_UNKNOWN)
        SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, code, sc, down);
    if (down && k) {
        Uint32 u = (Uint32)ot_key_char(k);
        char *o = utf8;
        if (u >= 0x800)
            *o++ = (char)(0xE0 | u >> 12), *o++ = (char)(0x80 | (u >> 6 & 0x3F)), *o++ = (char)(0x80 | (u & 0x3F));
        else if (u >= 0x80)
            *o++ = (char)(0xC0 | u >> 6), *o++ = (char)(0x80 | (u & 0x3F));
        else if (u >= 0x20 && u < 0x7F)
            *o++ = (char)u;
        *o = 0;
        if (utf8[0])
            SDL_SendKeyboardText(utf8);
    }
    return true;
}

static void key(SDL_VideoDevice *_this, short k)
{
    if (pc_key(k))
        return;
    unsigned scan = ((unsigned)k >> 8) & 0xFF;
    unsigned char c = (unsigned char)k;
    Uint32 u = (Uint32)ot_key_char(k);     /* N7j: the server's character, Unicode (D19's one keyboard path) */
    if (u >= 0x80) {                        /* past ASCII: as text in UTF-8 */
        char *o = utf8;
        if (u >= 0x800)
            *o++ = (char)(0xE0 | u >> 12), *o++ = (char)(0x80 | (u >> 6 & 0x3F)), *o++ = (char)(0x80 | (u & 0x3F));
        else if (u)
            *o++ = (char)(0xC0 | u >> 6), *o++ = (char)(0x80 | (u & 0x3F));
        *o = 0;
        if (scan) {
            SDL_Scancode sc = scan < SDL_arraysize(linux_scancode_table) ? linux_scancode_table[scan]
                                                                          : SDL_SCANCODE_UNKNOWN;
            if (sc != SDL_SCANCODE_UNKNOWN) {
                SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, (int)scan, sc, true);
                SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, (int)scan, sc, false);
            }
        }
        if (utf8[0])
            SDL_SendKeyboardText(utf8);
        return;
    }
    SDL_Scancode sc = scan < SDL_arraysize(linux_scancode_table) ? linux_scancode_table[scan] : SDL_SCANCODE_UNKNOWN;
    if (sc != SDL_SCANCODE_UNKNOWN) {
        SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, (int)scan, sc, true);
        SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, (int)scan, sc, false);
    }
    if (c >= 0x20 && c < 0x7F) {
        char t[2] = { (char)c, 0 };
        SDL_SendKeyboardText(t);
    }
}

/* the shift keys: GEM says their state, not their presses -- each change
 * a key of SDL's down or up, so that its modifiers follow */
static void mods(short ks)
{
    static const struct {
        short bit;
        unsigned raw;
        SDL_Scancode sc;
    } m[] = { { K_RSHIFT, 0x36, SDL_SCANCODE_RSHIFT }, { K_LSHIFT, 0x2A, SDL_SCANCODE_LSHIFT },
              { K_CTRL, 0x1D, SDL_SCANCODE_LCTRL }, { K_ALT, 0x38, SDL_SCANCODE_LALT } };
    static short last_ks;
    if (pc_keys)
        return;                             /* X15: the PC's modifiers given with each key (pc_mods) */
    for (size_t i = 0; i < SDL_arraysize(m); i++)
        if ((ks ^ last_ks) & m[i].bit)
            SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, m[i].raw, m[i].sc, (ks & m[i].bit) != 0);
    last_ks = ks;
}

static void mouse(SDL_VideoDevice *_this)
{
    short mx, my, mb, ks;
    graf_mkstate(&mx, &my, &mb, &ks);
    mods(ks);
    SDL_Window *top = NULL;
    for (SDL_Window *w = _this->windows; w; w = w->next)
        if (w->internal && w->internal->full)
            top = w;                        /* the screen's: the mouse is its everywhere */
    if (!top) {
        short h = wind_find(mx, my);
        if (h > 0)
            top = window_of(_this, h);
    }
    if (top && top->internal) {
        SDL_WindowData *d = top->internal;
        int ox = d->full ? 0 : d->work.g_x, oy = d->full ? 0 : d->work.g_y;
        if (mx != last_x || my != last_y) {
            SDL_SetMouseFocus(top);
            SDL_SendMouseMotion(0, top, SDL_DEFAULT_MOUSE_ID, false, (float)(mx - ox), (float)(my - oy));
        }
        for (int b = 0; b < 2; b++)
            if (((mb ^ last_b) >> b) & 1)
                SDL_SendMouseButton(0, top, SDL_DEFAULT_MOUSE_ID, b ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT,
                                    ((mb >> b) & 1) != 0);
    }
    last_x = mx, last_y = my, last_b = mb;
}

static void GEM_PumpEvents(SDL_VideoDevice *_this)
{
    for (int n = 0; n < 64; n++) {
        short m[8], mx, my, mb, ks, k, cl;
        short ev = evnt_multi((short)(MU_MESAG | MU_KEYBD | MU_TIMER), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 0,
                              &mx, &my, &mb, &ks, &k, &cl);
        if (ev & MU_KEYBD) {
            mods(ks);
            key(_this, k);
        }
        if (ev & MU_MESAG) {
            SDL_Window *w = window_of(_this, m[3]);
            SDL_WindowData *d = w ? w->internal : NULL;
            if (d) {
                switch (m[0]) {
                case WM_REDRAW:
                    if (d->pixels)
                        blit(d, (SDL_Rect){ m[4] - d->work.g_x, m[5] - d->work.g_y, m[6], m[7] });
                    else
                        SDL_SendWindowEvent(w, SDL_EVENT_WINDOW_EXPOSED, 0, 0);
                    break;
                case WM_TOPPED:
                    wind_set(d->handle, WF_TOP, 0, 0, 0, 0);
                    SDL_SetKeyboardFocus(w);
                    break;
                case WM_CLOSED:
                    SDL_SendWindowEvent(w, SDL_EVENT_WINDOW_CLOSE_REQUESTED, 0, 0);
                    break;
                case WM_WHEEL:                  /* the wheel: SDL's, a notch three lines, up and right positive */
                    if (m[7]) {
                        mouse(_this);           /* the mouse where it is first */
                        SDL_SendMouseWheel(0, w, SDL_DEFAULT_MOUSE_ID, (m[6] & 0x100) ? m[7] / 3.0f : 0,
                                           (m[6] & 0x100) ? 0 : -m[7] / 3.0f, SDL_MOUSEWHEEL_NORMAL);
                    }
                    break;
                case WM_MOVED:
                    wind_set(d->handle, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
                    wind_get(d->handle, WF_WORKXYWH, &d->work.g_x, &d->work.g_y, &d->work.g_w, &d->work.g_h);
                    SDL_SendWindowEvent(w, SDL_EVENT_WINDOW_MOVED, d->work.g_x, d->work.g_y);
                    break;
                case WM_SIZED:
                case WM_FULLED: {
                    GRECT r = { m[4], m[5], m[6], m[7] };
                    if (m[0] == WM_FULLED)
                        wind_get(d->handle, WF_FULLXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
                    wind_set(d->handle, WF_CURRXYWH, r.g_x, r.g_y, r.g_w, r.g_h);
                    wind_get(d->handle, WF_WORKXYWH, &d->work.g_x, &d->work.g_y, &d->work.g_w, &d->work.g_h);
                    SDL_SendWindowEvent(w, SDL_EVENT_WINDOW_RESIZED, d->work.g_w, d->work.g_h);
                    break;
                }
                default:
                    break;
                }
            }
        }
        if (!(ev & (MU_KEYBD | MU_MESAG)))
            break;
    }
    mouse(_this);
}

/* ---- the driver ---- */

static bool GEM_VideoInit(SDL_VideoDevice *_this)
{
    ap = appl_init();
    if (ap < 0)
        return SDL_SetError("no GEM: the AES did not answer appl_init");
    if (ot_key_pc)
        ot_key_pc();                        /* X15: the PC's keys asked for -- F11, F12..., each key's release */
    short wc, hc, wb, hb, wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    vh = graf_handle(&wc, &hc, &wb, &hb);
    v_opnvwk(wi, &vh, wo);
    scr_w = (short)(wo[0] + 1), scr_h = (short)(wo[1] + 1);
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    SDL_DisplayMode mode;                   /* the screen's: a full-screen window's size */
    SDL_zero(mode);
    mode.format = SDL_PIXELFORMAT_XRGB8888;
    mode.w = scr_w;
    mode.h = scr_h;
    if (SDL_AddBasicVideoDisplay(&mode) == 0)
        return false;
    SDL_Mouse *mouse = SDL_GetMouse();      /* X15d: SDL_HideCursor hides GEM's pointer on a full screen */
    mouse->CreateCursor = GEM_CreateCursor;
    mouse->CreateSystemCursor = GEM_CreateSystemCursor;
    mouse->ShowCursor = GEM_ShowCursor;
    mouse->FreeCursor = GEM_FreeCursor;
    SDL_SetDefaultCursor(GEM_NewCursor());
    return true;
}

static void GEM_VideoQuit(SDL_VideoDevice *_this)
{
    if (ap >= 0) {
        v_clsvwk(vh);
        appl_exit();
        ap = -1;
    }
}

static void GEM_DeleteDevice(SDL_VideoDevice *device)
{
    SDL_free(device);
}

static SDL_VideoDevice *GEM_CreateDevice(void)
{
    SDL_VideoDevice *device = SDL_calloc(1, sizeof(SDL_VideoDevice));
    if (!device)
        return NULL;
    device->VideoInit = GEM_VideoInit;
    device->VideoQuit = GEM_VideoQuit;
    device->PumpEvents = GEM_PumpEvents;
    device->CreateSDLWindow = GEM_CreateWindow;
    device->SetWindowTitle = GEM_SetWindowTitle;
    device->SetWindowPosition = GEM_SetWindowPosition;
    device->SetWindowSize = GEM_SetWindowSize;
    device->ShowWindow = GEM_ShowWindow;
    device->HideWindow = GEM_HideWindow;
    device->RaiseWindow = GEM_RaiseWindow;
    device->SetWindowFullscreen = GEM_SetWindowFullscreen;
    device->GetDisplayUsableBounds = GEM_GetDisplayUsableBounds;
    device->DestroyWindow = GEM_DestroyWindow;
    device->CreateWindowFramebuffer = GEM_CreateWindowFramebuffer;
    device->UpdateWindowFramebuffer = GEM_UpdateWindowFramebuffer;
    device->DestroyWindowFramebuffer = GEM_DestroyWindowFramebuffer;
    device->free = GEM_DeleteDevice;
    return device;
}

VideoBootStrap PRIVATE_bootstrap = {
    GEM_NAME, "GemX's GEM: AES windows, the VDI's blits",
    GEM_CreateDevice,
    NULL,
    false
};

#endif // SDL_VIDEO_DRIVER_PRIVATE
