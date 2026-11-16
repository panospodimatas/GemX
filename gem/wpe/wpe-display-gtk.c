/* wpe-display-gtk.c - WPE WebKit's views inside a GTK 3 program's widgets (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See wpe-display-gtk.h.  WPEPlatform's public API only, as the GEM windows' module
 * (wpe-platform-gemx.c), whose shape this follows:
 *
 *   the display   made in the program, WPE's primary one (so WebKit never connects the GEM windows' module,
 *                 whose AES polling would take GTK's events); frames on the CPU (no EGL), one screen the
 *                 size of GDK's, GDK's keymap;
 *   a toplevel    one per view, no window of its own: active while the widget's GTK window is, its size
 *                 the widget's;
 *   a view        drawn into its widget: each frame (shared memory, XRGB) copied into a cairo image and the
 *                 widget asked to redraw; its cursor the widget's; GDK's events from the widget as WPE's.
 */
#include <string.h>
#include "wpe-display-gtk.h"

#define WIDGET_EVENTS (GDK_EXPOSURE_MASK | GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK | GDK_BUTTON_PRESS_MASK | \
                       GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK | GDK_KEY_RELEASE_MASK | \
                       GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK | GDK_FOCUS_CHANGE_MASK)

/* ---- types ---- */

typedef struct _WPEClipboardGemGtk WPEClipboardGemGtk;
typedef struct { WPEDisplay parent; WPEKeymap *keymap; WPEScreen *screen; WPEClipboardGemGtk *clipboard; } WPEDisplayGemGtk;
typedef struct { WPEDisplayClass parent; } WPEDisplayGemGtkClass;
typedef struct { WPEToplevel parent; } WPEToplevelGemGtk;
typedef struct { WPEToplevelClass parent; } WPEToplevelGemGtkClass;
typedef struct {
    WPEView parent;
    GtkWidget *widget;                  /* where the view is drawn, its input from */
    GtkWidget *window;                  /* the widget's GTK window, for the toplevel's active state */
    cairo_surface_t *frame;             /* the last frame, the view's size */
    gulong window_handler;
    void (*menu)(WPEView *view, double x, double y, gpointer data);
    gpointer menu_data;
    double x, y;                        /* the pointer, for the moves' deltas */
} WPEViewGemGtk;
typedef struct { WPEViewClass parent; } WPEViewGemGtkClass;
typedef struct { WPEKeymap parent; } WPEKeymapGemGtk;
typedef struct { WPEKeymapClass parent; } WPEKeymapGemGtkClass;
typedef struct { WPEScreen parent; } WPEScreenGemGtk;
typedef struct { WPEScreenClass parent; } WPEScreenGemGtkClass;

G_DEFINE_TYPE(WPEDisplayGemGtk, wpe_display_gem_gtk, WPE_TYPE_DISPLAY)
G_DEFINE_TYPE(WPEToplevelGemGtk, wpe_toplevel_gem_gtk, WPE_TYPE_TOPLEVEL)
G_DEFINE_TYPE(WPEViewGemGtk, wpe_view_gem_gtk, WPE_TYPE_VIEW)
G_DEFINE_TYPE(WPEKeymapGemGtk, wpe_keymap_gem_gtk, WPE_TYPE_KEYMAP)
G_DEFINE_TYPE(WPEScreenGemGtk, wpe_screen_gem_gtk, WPE_TYPE_SCREEN)

#define DISPLAY(o)  ((WPEDisplayGemGtk *)(o))
#define VIEW(o)     ((WPEViewGemGtk *)(o))
#define IS_VIEW(o)  G_TYPE_CHECK_INSTANCE_TYPE((o), wpe_view_gem_gtk_get_type())

/* ---- modifiers and keys: GDK's ---- */

static WPEModifiers modifiers_of(guint state)
{
    WPEModifiers m = 0;
    if (state & GDK_SHIFT_MASK)
        m |= WPE_MODIFIER_KEYBOARD_SHIFT;
    if (state & GDK_CONTROL_MASK)
        m |= WPE_MODIFIER_KEYBOARD_CONTROL;
    if (state & GDK_MOD1_MASK)
        m |= WPE_MODIFIER_KEYBOARD_ALT;
    if (state & (GDK_META_MASK | GDK_SUPER_MASK))
        m |= WPE_MODIFIER_KEYBOARD_META;
    if (state & GDK_LOCK_MASK)
        m |= WPE_MODIFIER_KEYBOARD_CAPS_LOCK;
    if (state & GDK_BUTTON1_MASK)
        m |= WPE_MODIFIER_POINTER_BUTTON1;
    if (state & GDK_BUTTON2_MASK)
        m |= WPE_MODIFIER_POINTER_BUTTON2;
    if (state & GDK_BUTTON3_MASK)
        m |= WPE_MODIFIER_POINTER_BUTTON3;
    return m;
}

static guint gdk_state_of(WPEModifiers m)
{
    guint s = 0;
    if (m & WPE_MODIFIER_KEYBOARD_SHIFT)
        s |= GDK_SHIFT_MASK;
    if (m & WPE_MODIFIER_KEYBOARD_CONTROL)
        s |= GDK_CONTROL_MASK;
    if (m & WPE_MODIFIER_KEYBOARD_ALT)
        s |= GDK_MOD1_MASK;
    if (m & WPE_MODIFIER_KEYBOARD_CAPS_LOCK)
        s |= GDK_LOCK_MASK;
    return s;
}

static GdkKeymap *gdk_keymap(void)
{
    return gdk_keymap_get_for_display(gdk_display_get_default());
}

static gboolean keymap_entries_for_keyval(WPEKeymap *keymap, guint keyval, WPEKeymapEntry **entries, guint *n)
{
    GdkKeymapKey *keys = NULL;
    gint nk = 0;

    (void)keymap;
    *entries = NULL;
    *n = 0;
    if (!gdk_keymap_get_entries_for_keyval(gdk_keymap(), keyval, &keys, &nk) || nk <= 0)
        return FALSE;
    *entries = g_new(WPEKeymapEntry, nk);
    for (gint i = 0; i < nk; i++) {
        (*entries)[i].keycode = keys[i].keycode;
        (*entries)[i].group = keys[i].group;
        (*entries)[i].level = keys[i].level;
    }
    *n = (guint)nk;
    g_free(keys);
    return TRUE;
}

static gboolean keymap_translate(WPEKeymap *keymap, guint keycode, WPEModifiers modifiers, int group, guint *keyval,
                                 int *effective_group, int *level, WPEModifiers *consumed)
{
    GdkModifierType used = 0;
    guint kv = 0;
    gint eg = 0, lv = 0;
    gboolean ok;

    (void)keymap;
    ok = gdk_keymap_translate_keyboard_state(gdk_keymap(), keycode, gdk_state_of(modifiers), group, &kv, &eg, &lv,
                                             &used);
    if (keyval)
        *keyval = kv;
    if (effective_group)
        *effective_group = eg;
    if (level)
        *level = lv;
    if (consumed)
        *consumed = modifiers_of(used);
    return ok;
}

static WPEModifiers keymap_modifiers(WPEKeymap *keymap)
{
    (void)keymap;
    return modifiers_of(gdk_keymap_get_modifier_state(gdk_keymap()));
}

static void wpe_keymap_gem_gtk_init(WPEKeymapGemGtk *km)
{
    (void)km;
}

static void wpe_keymap_gem_gtk_class_init(WPEKeymapGemGtkClass *klass)
{
    WPEKeymapClass *k = WPE_KEYMAP_CLASS(klass);
    k->get_entries_for_keyval = keymap_entries_for_keyval;
    k->translate_keyboard_state = keymap_translate;
    k->get_modifiers = keymap_modifiers;
}

/* ---- the screen ---- */

static void wpe_screen_gem_gtk_init(WPEScreenGemGtk *s)
{
    (void)s;
}

static void wpe_screen_gem_gtk_class_init(WPEScreenGemGtkClass *klass)
{
    (void)klass;
}

/* ---- the toplevel: the widget's GTK window, no window of its own ---- */

static gboolean toplevel_resize(WPEToplevel *toplevel, int width, int height)
{
    (void)toplevel;
    (void)width;
    (void)height;
    return FALSE;                       /* the program's window decides the size */
}

static void wpe_toplevel_gem_gtk_init(WPEToplevelGemGtk *t)
{
    (void)t;
}

static void wpe_toplevel_gem_gtk_class_init(WPEToplevelGemGtkClass *klass)
{
    WPE_TOPLEVEL_CLASS(klass)->resize = toplevel_resize;
}

/* ---- the view ---- */

static gboolean view_render_buffer(WPEView *view, WPEBuffer *buffer, const WPERectangle *damage, guint n_damage,
                                   GError **error)
{
    WPEViewGemGtk *v = VIEW(view);
    int w = wpe_buffer_get_width(buffer), h = wpe_buffer_get_height(buffer);
    GBytes *data;
    gsize size;
    const guchar *src;
    guint stride;

    (void)damage;
    (void)n_damage;
    if (!WPE_IS_BUFFER_SHM(buffer)) {
        g_set_error_literal(error, WPE_VIEW_ERROR, WPE_VIEW_ERROR_RENDER_FAILED,
                            "this display shows buffers in shared memory only");
        return FALSE;
    }
    data = wpe_buffer_shm_get_data(WPE_BUFFER_SHM(buffer));
    stride = wpe_buffer_shm_get_stride(WPE_BUFFER_SHM(buffer));
    src = data ? g_bytes_get_data(data, &size) : NULL;
    if (src && w > 0 && h > 0 && size >= (gsize)stride * (gsize)h) {
        if (!v->frame || cairo_image_surface_get_width(v->frame) != w || cairo_image_surface_get_height(v->frame) != h) {
            if (v->frame)
                cairo_surface_destroy(v->frame);
            v->frame = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
        }
        cairo_surface_flush(v->frame);
        {
            guchar *dst = cairo_image_surface_get_data(v->frame);
            int ds = cairo_image_surface_get_stride(v->frame), row = MIN((int)stride, ds);
            for (int y = 0; y < h; y++)
                memcpy(dst + (gsize)y * ds, src + (gsize)y * stride, row);
        }
        cairo_surface_mark_dirty(v->frame);
        if (v->widget)
            gtk_widget_queue_draw(v->widget);
    }
    /* shown (copied): WebKit may draw the next frame, and this buffer is free again */
    wpe_view_buffer_rendered(view, buffer);
    wpe_view_buffer_released(view, buffer);
    return TRUE;
}

static void view_set_cursor_from_name(WPEView *view, const char *name)
{
    WPEViewGemGtk *v = VIEW(view);
    GdkWindow *win = v->widget ? gtk_widget_get_window(v->widget) : NULL;
    GdkCursor *c;

    if (!win)
        return;
    if (GTK_IS_LAYOUT(v->widget))
        win = gtk_layout_get_bin_window(GTK_LAYOUT(v->widget));
    c = (name && strcmp(name, "default")) ? gdk_cursor_new_from_name(gdk_window_get_display(win), name) : NULL;
    gdk_window_set_cursor(win, c);
    if (c)
        g_object_unref(c);
}

static gboolean view_can_be_mapped(WPEView *view)
{
    return VIEW(view)->widget != NULL;
}

static void detach(WPEViewGemGtk *v)
{
    if (v->window && v->window_handler)
        g_signal_handler_disconnect(v->window, v->window_handler);
    v->window_handler = 0;
    v->window = NULL;
    if (v->widget) {
        g_signal_handlers_disconnect_by_data(v->widget, v);
        g_object_remove_weak_pointer(G_OBJECT(v->widget), (gpointer *)&v->widget);
        v->widget = NULL;
    }
}

static void view_dispose(GObject *object)
{
    WPEViewGemGtk *v = VIEW(object);
    detach(v);
    if (v->frame) {
        cairo_surface_destroy(v->frame);
        v->frame = NULL;
    }
    G_OBJECT_CLASS(wpe_view_gem_gtk_parent_class)->dispose(object);
}

static void wpe_view_gem_gtk_init(WPEViewGemGtk *v)
{
    (void)v;
}

static void wpe_view_gem_gtk_class_init(WPEViewGemGtkClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = view_dispose;
    WPE_VIEW_CLASS(klass)->render_buffer = view_render_buffer;
    WPE_VIEW_CLASS(klass)->set_cursor_from_name = view_set_cursor_from_name;
    WPE_VIEW_CLASS(klass)->can_be_mapped = view_can_be_mapped;
}

/* ---- the widget's events as the view's ---- */

static void send(WPEView *view, WPEEvent *e)
{
    wpe_view_event(view, e);
    wpe_event_unref(e);
}

static gboolean on_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data)
{
    WPEViewGemGtk *v = data;
    (void)w;
    send(WPE_VIEW(v), wpe_event_pointer_move_new(WPE_EVENT_POINTER_MOVE, WPE_VIEW(v), WPE_INPUT_SOURCE_MOUSE, ev->time,
                                                 modifiers_of(ev->state), ev->x, ev->y, ev->x - v->x, ev->y - v->y));
    v->x = ev->x;
    v->y = ev->y;
    gdk_event_request_motions(ev);      /* the widget may ask for motion hints only (NetSurf's layout) */
    return TRUE;
}

static gboolean on_crossing(GtkWidget *w, GdkEventCrossing *ev, gpointer data)
{
    WPEViewGemGtk *v = data;
    (void)w;
    send(WPE_VIEW(v), wpe_event_pointer_move_new(ev->type == GDK_ENTER_NOTIFY ? WPE_EVENT_POINTER_ENTER
                                                                               : WPE_EVENT_POINTER_LEAVE,
                                                 WPE_VIEW(v), WPE_INPUT_SOURCE_MOUSE, ev->time, modifiers_of(ev->state),
                                                 ev->x, ev->y, 0, 0));
    return FALSE;
}

static gboolean on_button(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    WPEViewGemGtk *v = data;
    WPEView *view = WPE_VIEW(v);
    gboolean down = ev->type != GDK_BUTTON_RELEASE;
    guint count = 0;

    if (ev->type == GDK_2BUTTON_PRESS || ev->type == GDK_3BUTTON_PRESS)
        return TRUE;                    /* WPE counts the clicks itself, from the presses */
    if (ev->button > 3)
        return FALSE;                   /* back and forward: the program's */
    if (down && !gtk_widget_has_focus(w))
        gtk_widget_grab_focus(w);
    if (ev->button == 3 && v->menu) {
        if (down)
            v->menu(view, ev->x, ev->y, v->menu_data);
        return TRUE;
    }
    if (down)
        count = wpe_view_compute_press_count(view, ev->x, ev->y, ev->button, ev->time);
    send(view, wpe_event_pointer_button_new(down ? WPE_EVENT_POINTER_DOWN : WPE_EVENT_POINTER_UP, view,
                                            WPE_INPUT_SOURCE_MOUSE, ev->time, modifiers_of(ev->state), ev->button,
                                            ev->x, ev->y, count));
    return TRUE;
}

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data)
{
    WPEViewGemGtk *v = data;
    double dx = 0, dy = 0;

    (void)w;
    switch (ev->direction) {            /* WPE's steps: up and left positive, as its Wayland seat's */
    case GDK_SCROLL_UP:
        dy = 1;
        break;
    case GDK_SCROLL_DOWN:
        dy = -1;
        break;
    case GDK_SCROLL_LEFT:
        dx = 1;
        break;
    case GDK_SCROLL_RIGHT:
        dx = -1;
        break;
    case GDK_SCROLL_SMOOTH:
        dx = -ev->delta_x;
        dy = -ev->delta_y;
        break;
    default:
        return FALSE;
    }
    send(WPE_VIEW(v), wpe_event_scroll_new(WPE_VIEW(v), WPE_INPUT_SOURCE_MOUSE, ev->time, modifiers_of(ev->state), dx,
                                           dy, FALSE, FALSE, ev->x, ev->y));
    return TRUE;
}

static gboolean on_key(GtkWidget *w, GdkEventKey *ev, gpointer data)
{
    WPEViewGemGtk *v = data;
    (void)w;
    if (ev->type == GDK_KEY_PRESS && (((ev->state & GDK_CONTROL_MASK) && (ev->keyval == GDK_KEY_v || ev->keyval == GDK_KEY_V)) ||
                                      ((ev->state & GDK_SHIFT_MASK) && ev->keyval == GDK_KEY_Insert)))
        wpe_gtk_clipboard_sync();       /* a paste: whose the clipboard is now */
    send(WPE_VIEW(v), wpe_event_keyboard_new(ev->type == GDK_KEY_PRESS ? WPE_EVENT_KEYBOARD_KEY_DOWN
                                                                         : WPE_EVENT_KEYBOARD_KEY_UP,
                                             WPE_VIEW(v), WPE_INPUT_SOURCE_KEYBOARD, ev->time, modifiers_of(ev->state),
                                             ev->hardware_keycode, ev->keyval));
    return TRUE;
}

static gboolean on_focus(GtkWidget *w, GdkEventFocus *ev, gpointer data)
{
    (void)w;
    if (ev->in) {
        wpe_gtk_clipboard_sync();       /* back from another program, which may have copied */
        wpe_view_focus_in(WPE_VIEW(data));
    } else
        wpe_view_focus_out(WPE_VIEW(data));
    return FALSE;
}

static void resize(WPEViewGemGtk *v, int w, int h)
{
    WPEToplevel *t = wpe_view_get_toplevel(WPE_VIEW(v));
    if (w <= 0 || h <= 0)
        return;
    if (t)
        wpe_toplevel_resized(t, w, h);  /* only noted there: the view itself is told too */
    if (wpe_view_get_width(WPE_VIEW(v)) != w || wpe_view_get_height(WPE_VIEW(v)) != h)
        wpe_view_resized(WPE_VIEW(v), w, h);
}

static void on_size(GtkWidget *w, GtkAllocation *a, gpointer data)
{
    (void)w;
    resize(data, a->width, a->height);
}

static void window_active(GObject *window, GParamSpec *pspec, gpointer data)
{
    WPEToplevel *t = wpe_view_get_toplevel(WPE_VIEW(data));
    (void)pspec;
    if (t)
        wpe_toplevel_state_changed(t, gtk_window_is_active(GTK_WINDOW(window)) ? WPE_TOPLEVEL_STATE_ACTIVE : 0);
}

static void on_map(GtkWidget *w, gpointer data)
{
    WPEViewGemGtk *v = data;
    GtkWidget *top = gtk_widget_get_toplevel(w);

    if (GTK_IS_WINDOW(top) && top != v->window) {
        if (v->window && v->window_handler)
            g_signal_handler_disconnect(v->window, v->window_handler);
        v->window = top;
        v->window_handler = g_signal_connect(top, "notify::is-active", G_CALLBACK(window_active), v);
        window_active(G_OBJECT(top), NULL, v);
    }
    resize(v, gtk_widget_get_allocated_width(w), gtk_widget_get_allocated_height(w));
    wpe_view_map(WPE_VIEW(v));
}

static void on_unmap(GtkWidget *w, gpointer data)
{
    (void)w;
    wpe_view_unmap(WPE_VIEW(data));
}

void wpe_gtk_view_attach(WPEView *view, GtkWidget *widget)
{
    WPEViewGemGtk *v;

    g_return_if_fail(IS_VIEW(view));
    v = VIEW(view);
    detach(v);
    v->widget = widget;
    g_object_add_weak_pointer(G_OBJECT(widget), (gpointer *)&v->widget);
    gtk_widget_add_events(widget, WIDGET_EVENTS);
    gtk_widget_set_can_focus(widget, TRUE);
    g_signal_connect(widget, "motion-notify-event", G_CALLBACK(on_motion), v);
    g_signal_connect(widget, "enter-notify-event", G_CALLBACK(on_crossing), v);
    g_signal_connect(widget, "leave-notify-event", G_CALLBACK(on_crossing), v);
    g_signal_connect(widget, "button-press-event", G_CALLBACK(on_button), v);
    g_signal_connect(widget, "button-release-event", G_CALLBACK(on_button), v);
    g_signal_connect(widget, "scroll-event", G_CALLBACK(on_scroll), v);
    g_signal_connect(widget, "key-press-event", G_CALLBACK(on_key), v);
    g_signal_connect(widget, "key-release-event", G_CALLBACK(on_key), v);
    g_signal_connect(widget, "focus-in-event", G_CALLBACK(on_focus), v);
    g_signal_connect(widget, "focus-out-event", G_CALLBACK(on_focus), v);
    g_signal_connect(widget, "size-allocate", G_CALLBACK(on_size), v);
    g_signal_connect(widget, "map", G_CALLBACK(on_map), v);
    g_signal_connect(widget, "unmap", G_CALLBACK(on_unmap), v);
    if (gtk_widget_get_mapped(widget))
        on_map(widget, v);
}

gboolean wpe_gtk_view_draw(WPEView *view, cairo_t *cr)
{
    WPEViewGemGtk *v;

    g_return_val_if_fail(IS_VIEW(view), FALSE);
    v = VIEW(view);
    if (!v->frame)
        return FALSE;
    cairo_save(cr);
    cairo_set_source_surface(cr, v->frame, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_restore(cr);
    return TRUE;
}

void wpe_gtk_view_set_context_menu(WPEView *view, void (*menu)(WPEView *view, double x, double y, gpointer data),
                                   gpointer data)
{
    g_return_if_fail(IS_VIEW(view));
    VIEW(view)->menu = menu;
    VIEW(view)->menu_data = data;
}

/* ---- the clipboard: GTK's CLIPBOARD, which GDK keeps in step with GEM's scrap folder (N7f) ----
 *
 * WebKit's copy (WPEClipboard's changed, local) is offered as GTK's clipboard by this object: GDK writes its
 * text to SCRAP.TXT for GEM's programs, GTK's widgets paste it, and WebKit pastes its own content while it
 * is still the clipboard.  Otherwise the clipboard is another's -- a widget of the program's, or another
 * program's copy, which GDK sees in SCRAP.TXT -- and WebKit is told so: text, read through GTK (read).  That
 * is looked at when GTK takes the clipboard back (clear), when a view gets the focus, at a paste key and
 * at the program's own Paste (wpe_gtk_clipboard_sync). */

struct _WPEClipboardGemGtk {
    WPEClipboard parent;
    WPEClipboardContent *content;       /* WebKit's copy while it is GTK's clipboard, else NULL */
    gboolean setting;
};
typedef struct { WPEClipboardClass parent; } WPEClipboardGemGtkClass;
G_DEFINE_TYPE(WPEClipboardGemGtk, wpe_clipboard_gem_gtk, WPE_TYPE_CLIPBOARD)

static GtkClipboard *gtk_clip(void)
{
    return gtk_clipboard_get_for_display(gdk_display_get_default(), GDK_SELECTION_CLIPBOARD);
}

/* the clipboard another's: its text, whenever WebKit reads it */
static void clipboard_other(WPEClipboardGemGtk *c)
{
    GPtrArray *f = g_ptr_array_new_null_terminated(2, NULL, TRUE);

    g_clear_pointer(&c->content, wpe_clipboard_content_unref);
    g_ptr_array_add(f, (gpointer)g_intern_static_string("text/plain;charset=utf-8"));
    g_ptr_array_add(f, (gpointer)g_intern_static_string("text/plain"));
    WPE_CLIPBOARD_CLASS(wpe_clipboard_gem_gtk_parent_class)->changed(WPE_CLIPBOARD(c), f, FALSE, NULL);
    g_ptr_array_unref(f);
}

static void clipboard_get(GtkClipboard *cb, GtkSelectionData *sel, guint info, gpointer owner)
{
    WPEClipboardGemGtk *c = owner;
    (void)cb;
    if (!c->content)
        return;
    if (info == 1) {
        GBytes *html = wpe_clipboard_content_get_bytes(c->content, "text/html");
        gsize n = 0;
        const guchar *d = html ? g_bytes_get_data(html, &n) : NULL;
        if (d)
            gtk_selection_data_set(sel, gdk_atom_intern_static_string("text/html"), 8, d, (gint)n);
    } else if (wpe_clipboard_content_get_text(c->content))
        gtk_selection_data_set_text(sel, wpe_clipboard_content_get_text(c->content), -1);
}

static void clipboard_clear(GtkClipboard *cb, gpointer owner)
{
    WPEClipboardGemGtk *c = owner;
    (void)cb;
    if (!c->setting && c->content)
        clipboard_other(c);             /* GTK's clipboard taken by another */
}

static void clipboard_changed(WPEClipboard *clipboard, GPtrArray *formats, gboolean is_local, WPEClipboardContent *content)
{
    WPEClipboardGemGtk *c = (WPEClipboardGemGtk *)clipboard;
    GtkTargetList *list;
    GtkTargetEntry *table;
    gint n = 0;

    WPE_CLIPBOARD_CLASS(wpe_clipboard_gem_gtk_parent_class)->changed(clipboard, formats, is_local, content);
    if (!is_local)
        return;
    g_clear_pointer(&c->content, wpe_clipboard_content_unref);
    if (!content)
        return;                         /* WebKit emptied its own: GTK's clipboard left as it is */
    c->content = wpe_clipboard_content_ref(content);
    list = gtk_target_list_new(NULL, 0);
    if (wpe_clipboard_content_get_text(content))
        gtk_target_list_add_text_targets(list, 0);
    if (wpe_clipboard_content_get_bytes(content, "text/html"))
        gtk_target_list_add(list, gdk_atom_intern_static_string("text/html"), 0, 1);
    table = gtk_target_table_new_from_list(list, &n);
    c->setting = TRUE;
    if (n > 0 && !gtk_clipboard_set_with_owner(gtk_clip(), table, (guint)n, clipboard_get, clipboard_clear, G_OBJECT(c)))
        g_clear_pointer(&c->content, wpe_clipboard_content_unref);
    c->setting = FALSE;
    gtk_target_table_free(table, n);
    gtk_target_list_unref(list);
}

static GBytes *clipboard_read(WPEClipboard *clipboard, const char *format)
{
    char *text;
    (void)clipboard;
    if (!g_str_has_prefix(format, "text/plain"))
        return NULL;
    text = gtk_clipboard_wait_for_text(gtk_clip());     /* a widget's, or SCRAP.TXT's through GDK */
    return text ? g_bytes_new_take(text, strlen(text)) : NULL;
}

static void clipboard_dispose(GObject *object)
{
    WPEClipboardGemGtk *c = (WPEClipboardGemGtk *)object;
    if (c->content && gtk_clipboard_get_owner(gtk_clip()) == object) {
        gtk_clipboard_store(gtk_clip());
        gtk_clipboard_clear(gtk_clip());
    }
    g_clear_pointer(&c->content, wpe_clipboard_content_unref);
    G_OBJECT_CLASS(wpe_clipboard_gem_gtk_parent_class)->dispose(object);
}

static void wpe_clipboard_gem_gtk_init(WPEClipboardGemGtk *c)
{
    (void)c;
}

static void wpe_clipboard_gem_gtk_class_init(WPEClipboardGemGtkClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = clipboard_dispose;
    WPE_CLIPBOARD_CLASS(klass)->changed = clipboard_changed;
    WPE_CLIPBOARD_CLASS(klass)->read = clipboard_read;
}

void wpe_gtk_clipboard_sync(void)
{
    WPEDisplay *display = wpe_display_get_primary();
    WPEClipboardGemGtk *c;

    if (!display || !G_TYPE_CHECK_INSTANCE_TYPE(display, wpe_display_gem_gtk_get_type()))
        return;
    c = DISPLAY(display)->clipboard;
    if (!c || !c->content)
        return;
    /* GDK forgets the program's ownership when SCRAP.TXT changed since (another program's copy) */
    if (gdk_selection_owner_get_for_display(gdk_display_get_default(), GDK_SELECTION_CLIPBOARD) &&
        gtk_clipboard_get_owner(gtk_clip()) == G_OBJECT(c))
        return;
    clipboard_other(c);
}

/* ---- the display ---- */

static gboolean display_connect(WPEDisplay *display, GError **error)
{
    WPEDisplayGemGtk *d = DISPLAY(display);
    GdkDisplay *gd = gdk_display_get_default();
    GdkMonitor *mon = gd ? gdk_display_get_monitor(gd, 0) : NULL;
    GdkRectangle geo = { 0, 0, 1024, 768 };

    (void)error;
    if (mon)
        gdk_monitor_get_geometry(mon, &geo);
    /* the web processes draw with Skia on the CPU into shared memory (they inherit the environment): this
     * display has no EGL (as the GEM windows' module, wpe-platform-gemx.c) */
    g_setenv("WEBKIT_SKIA_ENABLE_CPU_RENDERING", "1", FALSE);
    d->screen = g_object_new(wpe_screen_gem_gtk_get_type(), "id", 1, NULL);
    wpe_screen_set_position(d->screen, 0, 0);
    wpe_screen_set_size(d->screen, geo.width, geo.height);
    wpe_screen_set_scale(d->screen, 1.0);
    wpe_screen_set_refresh_rate(d->screen, 60000);
    d->keymap = g_object_new(wpe_keymap_gem_gtk_get_type(), NULL);
    return TRUE;
}

static WPEView *display_create_view(WPEDisplay *display)
{
    return g_object_new(wpe_view_gem_gtk_get_type(), "display", display, NULL);
}

static WPEToplevel *display_create_toplevel(WPEDisplay *display, guint max_views)
{
    (void)max_views;
    return g_object_new(wpe_toplevel_gem_gtk_get_type(), "display", display, "max-views", 1, NULL);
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
                        "this display renders on the CPU (buffers in shared memory)");
    return NULL;
}

static WPEClipboard *display_get_clipboard(WPEDisplay *display)
{
    WPEDisplayGemGtk *d = DISPLAY(display);
    if (!d->clipboard) {
        d->clipboard = g_object_new(wpe_clipboard_gem_gtk_get_type(), "display", display, NULL);
        clipboard_other(d->clipboard);  /* at first the clipboard is whatever GTK's is: the scrap's */
    }
    return WPE_CLIPBOARD(d->clipboard);
}

static void display_dispose(GObject *object)
{
    WPEDisplayGemGtk *d = DISPLAY(object);
    g_clear_object(&d->clipboard);
    g_clear_object(&d->keymap);
    g_clear_object(&d->screen);
    G_OBJECT_CLASS(wpe_display_gem_gtk_parent_class)->dispose(object);
}

static void wpe_display_gem_gtk_init(WPEDisplayGemGtk *d)
{
    (void)d;
}

static void wpe_display_gem_gtk_class_init(WPEDisplayGemGtkClass *klass)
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
    k->get_clipboard = display_get_clipboard;
}

WPEDisplay *wpe_gtk_display(void)
{
    static WPEDisplay *display;
    GError *err = NULL;

    if (display)
        return display;
    display = g_object_new(wpe_display_gem_gtk_get_type(), NULL);
    if (!wpe_display_connect(display, &err)) {
        g_warning("wpe-display-gtk: %s", err ? err->message : "the display did not connect");
        g_clear_error(&err);
    }
    wpe_display_set_primary(display);
    return display;
}
