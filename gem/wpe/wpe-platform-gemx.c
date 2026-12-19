/* wpe-platform-gemx.c - GemX's WPEPlatform: WPE WebKit's views as GEM windows (N12b, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A GIO module WPEPlatform loads from /System/lib/wpe-platform-2.0/modules ("gemx", ahead of the
 * built-in headless one), written to WPEPlatform's public API only, so WebKit itself is not changed.
 * In the program that shows the pages (WebKit's UI process), not in the web processes:
 *
 *   the display   the program's connection to GEM.PRG: appl_init if it has not been made, the screen's
 *                 size from the AES's desk, a keymap, and the AES's events (below);
 *   a toplevel    a GEM window (name, closer, fuller, mover, sizer), its frame the server's (D19's look),
 *                 its work area the view's size; WM_MOVED, WM_SIZED, WM_FULLED, WM_TOPPED, WM_CLOSED;
 *   a view        WebKit's frames as they come: buffers in shared memory, Skia's CPU rendering (no
 *                 DMA-BUF formats are offered, so WebKit renders into memory), each put on the window's
 *                 visible rectangles through libaes's present (ot_egl_window_present: the VDI's copy, as
 *                 Mesa's GemX EGL platform puts GL frames), and again on WM_REDRAW.
 *
 * The AES's events are asked for as GTK's GEM backend asks (gem/gdk/gdkeventsource-gemx.c): a GSource
 * on the main context, evnt_multi with a timer of 0 at most every 10 ms, then graf_mkstate for the mouse.
 * The mouse in a view's work area moves and clicks there; keys go to the top window's view: a named key's
 * symbol (Escape, the arrows, F1..F10 ...), else the character the server made of the key (ot_key_char,
 * D19's one keyboard path) as its key symbol (libxkbcommon's).  The AES is not thread-safe: all of this
 * runs on the main thread, as WebKit's UI process does.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gio/gio.h>
#include <wpe/wpe-platform.h>
#include <xkbcommon/xkbcommon.h>
#include "aes.h"

/* libaes (gem/lib/aes/egl.c): a w x h XRGB8888 frame onto window win's visible rectangles */
void ot_egl_window_present(long win, const void *pixels, int stride, int w, int h);

#define POLL_US     10000               /* the AES asked at most every 10 ms */
#define KS_SHIFT    0x0003              /* evnt_multi's shift state */
#define KS_CTRL     0x0004
#define KS_ALT      0x0008
#define KS_CAPS     0x0010
#define WIN_KIND    (NAME | CLOSER | FULLER | MOVER | SIZER)

/* ---- types ---- */

typedef struct { WPEDisplay parent; GSource *events; WPEKeymap *keymap; WPEScreen *screen; GList *toplevels;
                 short mx, my, mb, ks; } WPEDisplayGemx;
typedef struct { WPEDisplayClass parent; } WPEDisplayGemxClass;
typedef struct { WPEToplevel parent; short win; gboolean opened, full, moved; short px, py, pw, ph; } WPEToplevelGemx;
typedef struct { WPEToplevelClass parent; } WPEToplevelGemxClass;
typedef struct { WPEView parent; WPEBuffer *shown; gboolean inside; } WPEViewGemx;
typedef struct { WPEViewClass parent; } WPEViewGemxClass;
typedef struct { WPEKeymap parent; guint keys[128][2]; } WPEKeymapGemx;
typedef struct { WPEKeymapClass parent; } WPEKeymapGemxClass;
typedef struct { WPEScreen parent; } WPEScreenGemx;
typedef struct { WPEScreenClass parent; } WPEScreenGemxClass;

G_DEFINE_DYNAMIC_TYPE(WPEDisplayGemx, wpe_display_gemx, WPE_TYPE_DISPLAY)
G_DEFINE_DYNAMIC_TYPE(WPEToplevelGemx, wpe_toplevel_gemx, WPE_TYPE_TOPLEVEL)
G_DEFINE_DYNAMIC_TYPE(WPEViewGemx, wpe_view_gemx, WPE_TYPE_VIEW)
G_DEFINE_DYNAMIC_TYPE(WPEKeymapGemx, wpe_keymap_gemx, WPE_TYPE_KEYMAP)
G_DEFINE_DYNAMIC_TYPE(WPEScreenGemx, wpe_screen_gemx, WPE_TYPE_SCREEN)

#define DISPLAY(o)  ((WPEDisplayGemx *)(o))
#define TOPLEVEL(o) ((WPEToplevelGemx *)(o))
#define VIEW(o)     ((WPEViewGemx *)(o))
#define KEYMAP(o)   ((WPEKeymapGemx *)(o))

/* ---- the keys ---- */

/* the keys that are named, not characters (XKB's key symbols, as GDK's keyvals) */
static const struct { guchar scan; guint sym; } named[] = {
    { 0x01, XKB_KEY_Escape }, { 0x0E, XKB_KEY_BackSpace }, { 0x0F, XKB_KEY_Tab }, { 0x1C, XKB_KEY_Return },
    { 0x72, XKB_KEY_KP_Enter }, { 0x53, XKB_KEY_Delete }, { 0x52, XKB_KEY_Insert }, { 0x47, XKB_KEY_Home },
    { 0x4F, XKB_KEY_End }, { 0x49, XKB_KEY_Page_Up }, { 0x51, XKB_KEY_Page_Down }, { 0x48, XKB_KEY_Up },
    { 0x50, XKB_KEY_Down }, { 0x4B, XKB_KEY_Left }, { 0x4D, XKB_KEY_Right }, { 0x62, XKB_KEY_Help },
    { 0x61, XKB_KEY_End }, { 0x3B, XKB_KEY_F1 }, { 0x3C, XKB_KEY_F2 }, { 0x3D, XKB_KEY_F3 }, { 0x3E, XKB_KEY_F4 },
    { 0x3F, XKB_KEY_F5 }, { 0x40, XKB_KEY_F6 }, { 0x41, XKB_KEY_F7 }, { 0x42, XKB_KEY_F8 }, { 0x43, XKB_KEY_F9 },
    { 0x44, XKB_KEY_F10 },
};

/* the key's own scan code, where GEM gave another for it (as gem/gdk/gdkkeys-gemx.c) */
static guint key_of(guint scan)
{
    if (scan == 0x77)
        return 0x47;                    /* Control+Home */
    if (scan == 0x73)
        return 0x4B;                    /* Control+Left */
    if (scan == 0x74)
        return 0x4D;                    /* Control+Right */
    if (scan >= 0x54 && scan <= 0x5D)
        return scan - 0x19;             /* Shift+F1..F10 */
    if (scan >= 0x78 && scan <= 0x83)
        return scan - 0x76;             /* Alt and the top row */
    return scan;
}

static WPEModifiers modifiers_of(short ks, short mb)
{
    WPEModifiers m = 0;
    if (ks & KS_SHIFT)
        m |= WPE_MODIFIER_KEYBOARD_SHIFT;
    if (ks & KS_CTRL)
        m |= WPE_MODIFIER_KEYBOARD_CONTROL;
    if (ks & KS_ALT)
        m |= WPE_MODIFIER_KEYBOARD_ALT;
    if (ks & KS_CAPS)
        m |= WPE_MODIFIER_KEYBOARD_CAPS_LOCK;
    if (mb & 1)
        m |= WPE_MODIFIER_POINTER_BUTTON1;
    if (mb & 2)
        m |= WPE_MODIFIER_POINTER_BUTTON3;
    return m;
}

/* a key word of evnt_multi's as a key symbol; *scan its key's scan code */
static guint sym_for_key(WPEKeymapGemx *km, short key, short ks, guint *scan)
{
    guint s = key_of(((guint)key >> 8) & 0xFF), u;
    int level = (ks & KS_SHIFT) ? 1 : 0;

    *scan = s;
    for (gsize i = 0; i < G_N_ELEMENTS(named); i++)
        if (named[i].scan == s)
            return named[i].sym;
    u = (guint)ot_key_char(key);        /* the server's character for the key (D19) */
    if (u >= 0x20 && u != 0x7F) {
        guint sym = xkb_utf32_to_keysym(u);
        if (s < 128 && !(ks & (KS_CTRL | KS_ALT | KS_CAPS)))
            km->keys[s][level] = sym;   /* learnt: the layout's character on this key */
        return sym;
    }
    if ((ks & KS_CTRL) && (key & 0xFF) >= 1 && (key & 0xFF) <= 26)
        return (level ? 'A' : 'a') + (key & 0xFF) - 1;
    return s < 128 ? km->keys[s][level] : 0;
}

static gboolean keymap_entries_for_keyval(WPEKeymap *keymap, guint keyval, WPEKeymapEntry **entries, guint *n)
{
    WPEKeymapGemx *km = KEYMAP(keymap);
    GArray *a = g_array_new(FALSE, FALSE, sizeof(WPEKeymapEntry));

    for (guint k = 0; k < 128; k++)
        for (int l = 0; l < 2; l++)
            if (km->keys[k][l] == keyval) {
                WPEKeymapEntry e = { k, 0, l };
                g_array_append_val(a, e);
            }
    for (gsize i = 0; i < G_N_ELEMENTS(named); i++)
        if (named[i].sym == keyval) {
            WPEKeymapEntry e = { named[i].scan, 0, 0 };
            g_array_append_val(a, e);
        }
    *n = a->len;
    *entries = (WPEKeymapEntry *)g_array_free(a, a->len == 0);
    return *n > 0;
}

static gboolean keymap_translate(WPEKeymap *keymap, guint keycode, WPEModifiers modifiers, int group, guint *keyval,
                                 int *effective_group, int *level, WPEModifiers *consumed)
{
    WPEKeymapGemx *km = KEYMAP(keymap);
    int l = (modifiers & WPE_MODIFIER_KEYBOARD_SHIFT) ? 1 : 0;
    guint sym = 0;

    for (gsize i = 0; i < G_N_ELEMENTS(named); i++)
        if (named[i].scan == keycode)
            sym = named[i].sym;
    if (!sym && keycode < 128)
        sym = km->keys[keycode][l] ? km->keys[keycode][l] : km->keys[keycode][0];
    if (keyval)
        *keyval = sym;
    if (effective_group)
        *effective_group = 0;
    if (level)
        *level = l;
    if (consumed)
        *consumed = l ? WPE_MODIFIER_KEYBOARD_SHIFT : 0;
    (void)group;
    return sym != 0;
}

static WPEModifiers keymap_modifiers(WPEKeymap *keymap)
{
    short mx, my, mb, ks;
    (void)keymap;
    graf_mkstate(&mx, &my, &mb, &ks);
    return modifiers_of(ks, 0);
}

static void wpe_keymap_gemx_init(WPEKeymapGemx *km)
{
    /* a US keyboard's characters to begin with (the ST's scan codes are the PC's); the layout's are learnt */
    static const char lower[] = "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
    static const char upper[] = "!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";
    for (gsize i = 0; i < sizeof(lower) - 1; i++) {
        km->keys[0x02 + i][0] = (guchar)lower[i];
        km->keys[0x02 + i][1] = (guchar)upper[i];
    }
    km->keys[0x39][0] = km->keys[0x39][1] = ' ';
}

static void wpe_keymap_gemx_class_init(WPEKeymapGemxClass *klass)
{
    WPEKeymapClass *k = WPE_KEYMAP_CLASS(klass);
    k->get_entries_for_keyval = keymap_entries_for_keyval;
    k->translate_keyboard_state = keymap_translate;
    k->get_modifiers = keymap_modifiers;
}

static void wpe_keymap_gemx_class_finalize(WPEKeymapGemxClass *klass)
{
    (void)klass;
}

/* ---- the screen ---- */

static void wpe_screen_gemx_init(WPEScreenGemx *s)
{
    (void)s;
}

static void wpe_screen_gemx_class_init(WPEScreenGemxClass *klass)
{
    (void)klass;
}

static void wpe_screen_gemx_class_finalize(WPEScreenGemxClass *klass)
{
    (void)klass;
}

/* ---- the view ---- */

static WPEToplevelGemx *toplevel_of(WPEView *view)
{
    WPEToplevel *t = wpe_view_get_toplevel(view);
    return t ? TOPLEVEL(t) : NULL;
}

static void present(WPEView *view)
{
    WPEViewGemx *v = VIEW(view);
    WPEToplevelGemx *t = toplevel_of(view);
    GBytes *data;

    if (!t || !t->opened || !v->shown || !WPE_IS_BUFFER_SHM(v->shown))
        return;
    data = wpe_buffer_shm_get_data(WPE_BUFFER_SHM(v->shown));
    if (data)
        ot_egl_window_present(t->win, g_bytes_get_data(data, NULL), (int)wpe_buffer_shm_get_stride(WPE_BUFFER_SHM(v->shown)),
                              wpe_buffer_get_width(v->shown), wpe_buffer_get_height(v->shown));
}

static gboolean view_render_buffer(WPEView *view, WPEBuffer *buffer, const WPERectangle *damage, guint n_damage,
                                   GError **error)
{
    WPEViewGemx *v = VIEW(view);
    WPEBuffer *old = v->shown;

    (void)damage;
    if (g_getenv("GEMX_WPE_DEBUG"))           /* each frame WebKit hands over, on standard error */
        fprintf(stderr, "wpe-gemx: frame %s %dx%d, %u damaged\n", G_OBJECT_TYPE_NAME(buffer),
                wpe_buffer_get_width(buffer), wpe_buffer_get_height(buffer), n_damage);
    if (!WPE_IS_BUFFER_SHM(buffer)) {
        g_set_error_literal(error, WPE_VIEW_ERROR, WPE_VIEW_ERROR_RENDER_FAILED,
                            "GemX's platform shows buffers in shared memory only");
        return FALSE;
    }
    v->shown = g_object_ref(buffer);
    present(view);
    wpe_view_buffer_rendered(view, buffer);
    if (old) {
        wpe_view_buffer_released(view, old);
        g_object_unref(old);
    }
    return TRUE;
}

static gboolean view_can_be_mapped(WPEView *view)
{
    WPEToplevelGemx *t = toplevel_of(view);
    return t && t->opened;
}

static void view_dispose(GObject *object)
{
    g_clear_object(&VIEW(object)->shown);
    G_OBJECT_CLASS(wpe_view_gemx_parent_class)->dispose(object);
}

static void view_toplevel_changed(WPEView *view, GParamSpec *pspec, gpointer data)
{
    WPEToplevel *t = wpe_view_get_toplevel(view);
    int w, h;

    (void)pspec;
    (void)data;
    if (!t) {
        wpe_view_unmap(view);
        return;
    }
    wpe_toplevel_get_size(t, &w, &h);
    if (w && h)
        wpe_view_resized(view, w, h);
    wpe_view_map(view);
}

static void view_constructed(GObject *object)
{
    G_OBJECT_CLASS(wpe_view_gemx_parent_class)->constructed(object);
    g_signal_connect(object, "notify::toplevel", G_CALLBACK(view_toplevel_changed), NULL);
}

static void wpe_view_gemx_init(WPEViewGemx *v)
{
    (void)v;
}

static void wpe_view_gemx_class_init(WPEViewGemxClass *klass)
{
    G_OBJECT_CLASS(klass)->constructed = view_constructed;
    G_OBJECT_CLASS(klass)->dispose = view_dispose;
    WPE_VIEW_CLASS(klass)->render_buffer = view_render_buffer;
    WPE_VIEW_CLASS(klass)->can_be_mapped = view_can_be_mapped;
}

static void wpe_view_gemx_class_finalize(WPEViewGemxClass *klass)
{
    (void)klass;
}

/* ---- the toplevel: a GEM window ---- */

static gboolean first_view(WPEToplevel *toplevel, WPEView *view, gpointer data)
{
    (void)toplevel;
    *(WPEView **)data = view;
    return TRUE;                        /* the first one is enough */
}

static WPEView *view_of(WPEToplevelGemx *t)
{
    WPEView *v = NULL;
    wpe_toplevel_foreach_view(WPE_TOPLEVEL(t), first_view, &v);
    return v;
}

static gboolean resize_view(WPEToplevel *toplevel, WPEView *view, gpointer data)
{
    int w, h;
    (void)data;
    wpe_toplevel_get_size(toplevel, &w, &h);
    wpe_view_resized(view, w, h);
    return FALSE;
}

/* the window's work area as the toplevel's size and its views' (wpe_toplevel_resized only notes it) */
static void work_size(WPEToplevelGemx *t)
{
    short x, y, w, h;
    if (wind_get(t->win, WF_WORKXYWH, &x, &y, &w, &h)) {
        wpe_toplevel_resized(WPE_TOPLEVEL(t), w, h);
        wpe_toplevel_foreach_view(WPE_TOPLEVEL(t), resize_view, NULL);
    }
}

static void toplevel_open(WPEToplevelGemx *t, short ww, short wh)
{
    short dx, dy, dw, dh, x, y, w, h;
    if (t->opened)
        return;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    if (ww <= 0 || wh <= 0) {
        ww = dw * 3 / 4;
        wh = dh * 3 / 4;
    }
    wind_calc(0 /* WC_BORDER */, WIN_KIND, 0, 0, ww, wh, &x, &y, &w, &h);
    if (w > dw)
        w = dw;
    if (h > dh)
        h = dh;
    x = dx + (dw - w) / 2;
    y = dy + (dh - h) / 2;
    if (wind_open(t->win, x, y, w, h)) {
        t->opened = TRUE;
        work_size(t);
    }
}

static void toplevel_set_title(WPEToplevel *toplevel, const char *title)
{
    WPEToplevelGemx *t = TOPLEVEL(toplevel);
    char buf[128];
    g_strlcpy(buf, title && *title ? title : "Web", sizeof(buf));
    wind_set_str(t->win, WF_NAME, buf);
}

static gboolean toplevel_resize(WPEToplevel *toplevel, int width, int height)
{
    WPEToplevelGemx *t = TOPLEVEL(toplevel);
    short x, y, w, h, fx, fy, fw, fh;
    if (!t->opened) {
        toplevel_open(t, (short)width, (short)height);
        return TRUE;
    }
    wind_get(t->win, WF_WORKXYWH, &x, &y, &w, &h);
    wind_calc(0 /* WC_BORDER */, WIN_KIND, x, y, (short)width, (short)height, &fx, &fy, &fw, &fh);
    if (!t->moved) {                    /* not yet placed by the person: centred on the desk again, as opened */
        short dx, dy, dw, dh;
        wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
        fx = dx + (dw - fw) / 2;
        fy = dy + (dh - fh) / 2;
    }
    wind_set(t->win, WF_CURRXYWH, fx, fy, fw, fh);
    work_size(t);
    return TRUE;
}

static gboolean toplevel_set_maximized(WPEToplevel *toplevel, gboolean maximized)
{
    WPEToplevelGemx *t = TOPLEVEL(toplevel);
    short x, y, w, h;
    if (maximized == t->full)
        return TRUE;
    if (maximized) {
        wind_get(t->win, WF_CURRXYWH, &t->px, &t->py, &t->pw, &t->ph);
        wind_get(t->win, WF_FULLXYWH, &x, &y, &w, &h);
    } else {
        x = t->px, y = t->py, w = t->pw, h = t->ph;
    }
    wind_set(t->win, WF_CURRXYWH, x, y, w, h);
    t->full = maximized;
    wpe_toplevel_state_changed(toplevel, maximized ? WPE_TOPLEVEL_STATE_MAXIMIZED | WPE_TOPLEVEL_STATE_ACTIVE
                                                   : WPE_TOPLEVEL_STATE_ACTIVE);
    work_size(t);
    return TRUE;
}

static void toplevel_constructed(GObject *object)
{
    WPEToplevelGemx *t = TOPLEVEL(object);
    WPEDisplayGemx *d;
    short dx, dy, dw, dh;

    G_OBJECT_CLASS(wpe_toplevel_gemx_parent_class)->constructed(object);
    d = DISPLAY(wpe_toplevel_get_display(WPE_TOPLEVEL(t)));
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    t->win = wind_create(WIN_KIND, dx, dy, dw, dh);
    if (t->win > 0) {
        wind_set_str(t->win, WF_NAME, "Web");
        toplevel_open(t, 0, 0);
        wpe_toplevel_state_changed(WPE_TOPLEVEL(t), WPE_TOPLEVEL_STATE_ACTIVE);
    }
    d->toplevels = g_list_prepend(d->toplevels, t);
}

static void toplevel_dispose(GObject *object)
{
    WPEToplevelGemx *t = TOPLEVEL(object);
    WPEDisplay *display = wpe_toplevel_get_display(WPE_TOPLEVEL(t));
    if (display)
        DISPLAY(display)->toplevels = g_list_remove(DISPLAY(display)->toplevels, t);
    if (t->win > 0) {
        if (t->opened)
            wind_close(t->win);
        wind_delete(t->win);
        t->win = 0;
        t->opened = FALSE;
    }
    G_OBJECT_CLASS(wpe_toplevel_gemx_parent_class)->dispose(object);
}

static void wpe_toplevel_gemx_init(WPEToplevelGemx *t)
{
    (void)t;
}

static void wpe_toplevel_gemx_class_init(WPEToplevelGemxClass *klass)
{
    G_OBJECT_CLASS(klass)->constructed = toplevel_constructed;
    G_OBJECT_CLASS(klass)->dispose = toplevel_dispose;
    WPE_TOPLEVEL_CLASS(klass)->set_title = toplevel_set_title;
    WPE_TOPLEVEL_CLASS(klass)->resize = toplevel_resize;
    WPE_TOPLEVEL_CLASS(klass)->set_maximized = toplevel_set_maximized;
}

static void wpe_toplevel_gemx_class_finalize(WPEToplevelGemxClass *klass)
{
    (void)klass;
}

/* ---- the AES's events ---- */

static WPEToplevelGemx *toplevel_for(WPEDisplayGemx *d, short win)
{
    for (GList *l = d->toplevels; l; l = l->next)
        if (TOPLEVEL(l->data)->win == win)
            return l->data;
    return NULL;
}

static guint32 now_ms(void)
{
    return (guint32)(g_get_monotonic_time() / 1000);
}

static void scroll(WPEDisplayGemx *d, short mx, short my, short lines, short ks);

static void message(WPEDisplayGemx *d, short *msg)
{
    WPEToplevelGemx *t = toplevel_for(d, msg[3]);
    WPEView *v;

    if (!t)
        return;
    v = view_of(t);
    switch (msg[0]) {
    case WM_REDRAW:
        if (v)
            present(v);
        break;
    case WM_TOPPED:
        wind_set(t->win, WF_TOP, 0, 0, 0, 0);
        if (v)
            wpe_view_focus_in(v);
        break;
    case WM_CLOSED:
        wpe_toplevel_closed(WPE_TOPLEVEL(t));
        if (v)
            wpe_view_closed(v);
        break;
    case WM_FULLED:
        toplevel_set_maximized(WPE_TOPLEVEL(t), !t->full);
        break;
    case WM_MOVED:
        t->moved = TRUE;
        wind_set(t->win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        break;
    case WM_SIZED:
        wind_set(t->win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        t->full = FALSE;
        work_size(t);
        break;
    case WM_WHEEL:
        scroll(d, msg[4], msg[5], msg[7], msg[6]);
        break;
    }
}

/* the view under the mouse, and the mouse in its work area */
static WPEView *view_at(WPEDisplayGemx *d, short mx, short my, double *x, double *y)
{
    WPEToplevelGemx *t = toplevel_for(d, wind_find(mx, my));
    short wx, wy, ww, wh;
    if (!t || !wind_get(t->win, WF_WORKXYWH, &wx, &wy, &ww, &wh) || mx < wx || my < wy || mx >= wx + ww || my >= wy + wh)
        return NULL;
    *x = mx - wx;
    *y = my - wy;
    return view_of(t);
}

/* WM_WHEEL: the view under the mouse scrolled, a step a notch (three lines), as Wayland's discrete axis gives
 * WPE's (up and left positive) */
static void scroll(WPEDisplayGemx *d, short mx, short my, short lines, short ks)
{
    double x = 0, y = 0, steps = -(double)lines / 3;
    WPEView *v = view_at(d, mx, my, &x, &y);
    if (!v || !lines)
        return;
    WPEEvent *e = wpe_event_scroll_new(v, WPE_INPUT_SOURCE_MOUSE, now_ms(), modifiers_of((short)(ks & 0xFF), d->mb),
                                       (ks & 0x100) ? steps : 0, (ks & 0x100) ? 0 : steps, FALSE, FALSE, x, y);
    wpe_view_event(v, e);
    wpe_event_unref(e);
}

static void pointer(WPEDisplayGemx *d, short mx, short my, short mb, short ks, int clicks)
{
    double x = 0, y = 0;
    WPEView *v = view_at(d, mx, my, &x, &y);
    WPEModifiers m = modifiers_of(ks, mb);

    if (!v)
        return;
    if (mx != d->mx || my != d->my) {
        WPEEvent *e = wpe_event_pointer_move_new(WPE_EVENT_POINTER_MOVE, v, WPE_INPUT_SOURCE_MOUSE, now_ms(), m, x, y,
                                                 mx - d->mx, my - d->my);
        wpe_view_event(v, e);
        wpe_event_unref(e);
    }
    for (int b = 0; b < 2; b++) {       /* GEM's left and right buttons: WPE's 1 and 3 */
        if ((mb ^ d->mb) & (1 << b)) {
            WPEEvent *e = wpe_event_pointer_button_new((mb & (1 << b)) ? WPE_EVENT_POINTER_DOWN : WPE_EVENT_POINTER_UP,
                                                       v, WPE_INPUT_SOURCE_MOUSE, now_ms(), m, b ? 3 : 1, x, y,
                                                       (mb & (1 << b)) ? (clicks > 1 ? (guint)clicks : 1) : 0);
            wpe_view_event(v, e);
            wpe_event_unref(e);
        }
    }
}

static void key(WPEDisplayGemx *d, short k, short ks)
{
    WPEToplevelGemx *t;
    WPEView *v;
    short top, d1, d2, d3;
    guint scan, sym;

    wind_get(0, WF_TOP, &top, &d1, &d2, &d3);
    t = toplevel_for(d, top);
    if (!t || !(v = view_of(t)))
        return;
    sym = sym_for_key(KEYMAP(d->keymap), k, ks, &scan);
    if (!sym)
        return;
    for (int up = 0; up < 2; up++) {
        WPEEvent *e = wpe_event_keyboard_new(up ? WPE_EVENT_KEYBOARD_KEY_UP : WPE_EVENT_KEYBOARD_KEY_DOWN, v,
                                             WPE_INPUT_SOURCE_KEYBOARD, now_ms(), modifiers_of(ks, d->mb), scan, sym);
        wpe_view_event(v, e);
        wpe_event_unref(e);
    }
}

typedef struct { GSource source; WPEDisplayGemx *display; gint64 last; } EventSource;

static void pump(WPEDisplayGemx *d)
{
    short msg[8], mx, my, mb, ks, k, clicks;
    for (int n = 0; n < 64; n++) {
        int ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 0x101, 3, (short)(d->mb & 3), 0, 0, 0, 0, 0, 0, 0,
                            0, 0, 0, msg, 0, &mx, &my, &mb, &ks, &k, &clicks);
        if (ev & MU_MESAG)
            message(d, msg);
        if (ev & MU_KEYBD)
            key(d, k, ks);
        if (ev & MU_BUTTON) {
            pointer(d, mx, my, mb, ks, clicks);
            d->mx = mx, d->my = my, d->mb = mb;
        }
        if (!(ev & (MU_MESAG | MU_KEYBD | MU_BUTTON)))
            break;
    }
    graf_mkstate(&mx, &my, &mb, &ks);
    pointer(d, mx, my, mb, ks, 1);
    d->mx = mx, d->my = my, d->mb = mb, d->ks = ks;
}

static gboolean source_prepare(GSource *source, gint *timeout)
{
    EventSource *s = (EventSource *)source;
    gint64 left = s->last + POLL_US - g_get_monotonic_time();
    *timeout = left <= 0 ? 0 : (gint)((left + 999) / 1000);
    return left <= 0;
}

static gboolean source_check(GSource *source)
{
    EventSource *s = (EventSource *)source;
    return g_get_monotonic_time() >= s->last + POLL_US;
}

static gboolean source_dispatch(GSource *source, GSourceFunc cb, gpointer data)
{
    EventSource *s = (EventSource *)source;
    (void)cb;
    (void)data;
    s->last = g_get_monotonic_time();
    pump(s->display);
    return G_SOURCE_CONTINUE;
}

static GSourceFuncs source_funcs = { source_prepare, source_check, source_dispatch, NULL, NULL, NULL };

/* ---- the display ---- */

static gboolean display_connect(WPEDisplay *display, GError **error)
{
    WPEDisplayGemx *d = DISPLAY(display);
    short dx, dy, dw, dh;

    /* frames in memory, drawn by Skia on the CPU: what this display takes for now (no DMA-BUF), said to the web
     * processes, which inherit the environment -- else each opens EGL itself and draws through Mesa (softpipe on
     * a machine without a GPU driver), into buffers this display cannot show */
    g_setenv("WEBKIT_SKIA_ENABLE_CPU_RENDERING", "1", FALSE);
    if (gl_apid <= 0 && appl_init() < 0) {
        g_set_error_literal(error, WPE_DISPLAY_ERROR, WPE_DISPLAY_ERROR_CONNECTION_FAILED, "no GEM (appl_init failed)");
        return FALSE;
    }
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    d->screen = g_object_new(wpe_screen_gemx_get_type(), "id", 1, NULL);
    wpe_screen_set_position(d->screen, 0, 0);
    wpe_screen_set_size(d->screen, dw, dy + dh);
    wpe_screen_set_scale(d->screen, 1.0);
    wpe_screen_set_refresh_rate(d->screen, 60000);
    d->keymap = g_object_new(wpe_keymap_gemx_get_type(), NULL);
    d->events = g_source_new(&source_funcs, sizeof(EventSource));
    ((EventSource *)d->events)->display = d;
    g_source_set_name(d->events, "GemX's AES events");
    g_source_set_priority(d->events, G_PRIORITY_DEFAULT);
    g_source_attach(d->events, g_main_context_get_thread_default());
    return TRUE;
}

static WPEView *display_create_view(WPEDisplay *display)
{
    return g_object_new(wpe_view_gemx_get_type(), "display", display, NULL);
}

static WPEToplevel *display_create_toplevel(WPEDisplay *display, guint max_views)
{
    (void)max_views;
    return g_object_new(wpe_toplevel_gemx_get_type(), "display", display, "max-views", 1, NULL);
}

static WPEKeymap *display_get_keymap(WPEDisplay *display)
{
    return DISPLAY(display)->keymap;
}

static guint display_n_screens(WPEDisplay *display)
{
    return DISPLAY(display)->screen ? 1 : 0;
}

static WPEScreen *display_get_screen(WPEDisplay *display, guint index)
{
    return index == 0 ? DISPLAY(display)->screen : NULL;
}

static gpointer display_get_egl_display(WPEDisplay *display, GError **error)
{
    (void)display;
    g_set_error_literal(error, WPE_EGL_ERROR, WPE_EGL_ERROR_NOT_AVAILABLE,
                        "GemX's platform renders on the CPU for now (buffers in shared memory)");
    return NULL;
}

static void display_dispose(GObject *object)
{
    WPEDisplayGemx *d = DISPLAY(object);
    if (d->events) {
        g_source_destroy(d->events);
        g_source_unref(d->events);
        d->events = NULL;
    }
    g_clear_object(&d->keymap);
    g_clear_object(&d->screen);
    G_OBJECT_CLASS(wpe_display_gemx_parent_class)->dispose(object);
}

static void wpe_display_gemx_init(WPEDisplayGemx *d)
{
    (void)d;
}

static void wpe_display_gemx_class_init(WPEDisplayGemxClass *klass)
{
    WPEDisplayClass *k = WPE_DISPLAY_CLASS(klass);
    G_OBJECT_CLASS(klass)->dispose = display_dispose;
    k->connect = display_connect;
    k->create_view = display_create_view;
    k->create_toplevel = display_create_toplevel;
    k->get_keymap = display_get_keymap;
    k->get_n_screens = display_n_screens;
    k->get_screen = display_get_screen;
    k->get_egl_display = display_get_egl_display;
}

static void wpe_display_gemx_class_finalize(WPEDisplayGemxClass *klass)
{
    (void)klass;
}

/* ---- the module ---- */

G_MODULE_EXPORT void g_io_module_load(GIOModule *module)
{
    GTypeModule *tm = G_TYPE_MODULE(module);
    g_type_module_use(tm);              /* kept: WebKit holds these types for the program's life */
    wpe_screen_gemx_register_type(tm);
    wpe_keymap_gemx_register_type(tm);
    wpe_view_gemx_register_type(tm);
    wpe_toplevel_gemx_register_type(tm);
    wpe_display_gemx_register_type(tm);
    g_io_extension_point_implement(WPE_DISPLAY_EXTENSION_POINT_NAME, wpe_display_gemx_get_type(), "gemx", 100);
}

G_MODULE_EXPORT void g_io_module_unload(GIOModule *module)
{
    (void)module;
}

G_MODULE_EXPORT char **g_io_module_query(void)
{
    char *names[] = { WPE_DISPLAY_EXTENSION_POINT_NAME, NULL };
    return g_strdupv(names);
}
