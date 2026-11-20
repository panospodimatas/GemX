/* gdkprivate-gemx.h -- GemX's GDK backend: its types and the calls its
 * files make of each other.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  GDK's "gemx" backend runs libgdk-3 on GEM: the AES's
 * windows and the VDI's blits, in the program itself (AES.SLB, VDI.SLB).
 * It is modelled on GTK's own Broadway backend, with GEM in place of
 * broadwayd: a toplevel or temporary GdkWindow is an AES window, a child
 * GdkWindow stays client-side, and each toplevel draws into a cairo image
 * surface of its own whose pixels the VDI copies to the screen.
 *
 * This header holds the backend's object types (the display, the screen,
 * a window's implementation, the devices, the cursor, the monitor, the
 * visual) and the functions one file of the backend calls in another.
 * It names no AES or VDI type: aes.h and vdi.h define short macros (NAME,
 * NORMAL, ROOT ...) that are kept away from GDK's own headers, so only the
 * .c files include them, last.
 */
#ifndef __GDK_PRIVATE_GEMX_H__
#define __GDK_PRIVATE_GEMX_H__

#include <gdk/gdkcursor.h>
#include <gdk/gdkprivate.h>
#include <gdk/gdkinternals.h>
#include "gdkdisplayprivate.h"
#include "gdkscreenprivate.h"
#include "gdkwindowimpl.h"
#include "gdkdeviceprivate.h"
#include "gdkdevicemanagerprivate.h"
#include "gdkmonitorprivate.h"
#include "gdkvisualprivate.h"
#include "gdkcursorprivate.h"

G_BEGIN_DECLS

/* ---- the display ---- */

#define GDK_TYPE_GEMX_DISPLAY       (gdk_gemx_display_get_type ())
#define GDK_GEMX_DISPLAY(o)         (G_TYPE_CHECK_INSTANCE_CAST ((o), GDK_TYPE_GEMX_DISPLAY, GdkGemxDisplay))
#define GDK_IS_GEMX_DISPLAY(o)      (G_TYPE_CHECK_INSTANCE_TYPE ((o), GDK_TYPE_GEMX_DISPLAY))

typedef struct _GdkGemxDisplay      GdkGemxDisplay;
typedef struct _GdkGemxDisplayClass GdkGemxDisplayClass;

struct _GdkGemxDisplay
{
  GdkDisplay parent_instance;

  GdkScreen *screen;
  GdkMonitor *monitor;
  GdkKeymap *keymap;
  GSource *event_source;
  GList *toplevels;               /* the GdkWindows that have an AES window (or will have) */
  gulong serial;                  /* the next event's: grabs are measured by it */

  /* the pointer as the event source last saw it */
  gint mx, my, mb, ks;            /* graf_mkstate's: position, buttons, shift keys */
  GdkWindow *under;               /* our toplevel whose work area has the pointer */
  GdkWindow *press_window;        /* the toplevel a button went down in, while any is held */
  gint delivered;                 /* the buttons whose press GTK was given (GEM's bits) */
  GdkWindow *pointer_grab;        /* an explicit pointer grab's native window */
  gboolean grab_owner_events;
  GdkWindow *keyboard_grab;
  GdkWindow *focus;               /* the toplevel that has the keyboard */
  gint cursor_shape;              /* graf_mouse's shape in force, -1 none yet */
  gint64 last_pump;               /* when the AES was last asked, in microseconds */
  guint flush_id;
};

struct _GdkGemxDisplayClass
{
  GdkDisplayClass parent_class;
};

GType gdk_gemx_display_get_type (void);

/* The AES's and the VDI's: the workstation, the desktop's work area (where
 * windows go), the screen's size; one GEM program, one display. */
extern short _gdk_gemx_vh;
extern GdkRectangle _gdk_gemx_desk;
extern gint _gdk_gemx_screen_w, _gdk_gemx_screen_h;
extern GdkDisplay *_gdk_gemx_display;

GdkDisplay *_gdk_gemx_display_open        (const gchar *display_name);
guint32     _gdk_gemx_time                (void);
void        _gdk_gemx_display_queue_event (GdkDisplay *display,
                                             GdkEvent   *event);
void        _gdk_gemx_display_flush_all   (GdkDisplay *display);
void        _gdk_gemx_display_forget_window (GdkDisplay *display,
                                               GdkWindow  *window);

/* ---- the monitor ---- */

#define GDK_TYPE_GEMX_MONITOR       (gdk_gemx_monitor_get_type ())
typedef struct _GdkGemxMonitor      GdkGemxMonitor;
typedef struct _GdkGemxMonitorClass GdkGemxMonitorClass;

struct _GdkGemxMonitor
{
  GdkMonitor parent;
};

struct _GdkGemxMonitorClass
{
  GdkMonitorClass parent_class;
};

GType gdk_gemx_monitor_get_type (void);

/* ---- the screen and its visuals ---- */

#define GDK_TYPE_GEMX_SCREEN        (gdk_gemx_screen_get_type ())
#define GDK_GEMX_SCREEN(o)          (G_TYPE_CHECK_INSTANCE_CAST ((o), GDK_TYPE_GEMX_SCREEN, GdkGemxScreen))

typedef struct _GdkGemxScreen       GdkGemxScreen;
typedef struct _GdkGemxScreenClass  GdkGemxScreenClass;

struct _GdkGemxScreen
{
  GdkScreen parent_instance;

  GdkDisplay *display;
  GdkWindow *root_window;
  gint width, height;

  GdkVisual *system_visual;       /* 24 bits, TrueColor: XRGB8888 */
  GdkVisual *rgba_visual;         /* 32 bits, the same pixels with alpha */
  gint depths[2];
  GdkVisualType types[1];
};

struct _GdkGemxScreenClass
{
  GdkScreenClass parent_class;
};

GType      gdk_gemx_screen_get_type (void);
GdkScreen *_gdk_gemx_screen_new     (GdkDisplay *display);

#define GDK_TYPE_GEMX_VISUAL        (gdk_gemx_visual_get_type ())
typedef struct _GdkGemxVisual       GdkGemxVisual;
typedef struct _GdkGemxVisualClass  GdkGemxVisualClass;
GType gdk_gemx_visual_get_type (void);

/* ---- windows ---- */

#define GDK_TYPE_GEMX_WINDOW        (gdk_gemx_window_get_type ())
#define GDK_IS_GEMX_WINDOW(o)       (G_TYPE_CHECK_INSTANCE_TYPE ((o), GDK_TYPE_GEMX_WINDOW))
typedef struct _GdkGemxWindow       GdkGemxWindow;
typedef struct _GdkGemxWindowClass  GdkGemxWindowClass;
GType gdk_gemx_window_get_type (void);

#define GDK_TYPE_WINDOW_IMPL_GEMX   (gdk_window_impl_gemx_get_type ())
#define GDK_WINDOW_IMPL_GEMX(o)     (G_TYPE_CHECK_INSTANCE_CAST ((o), GDK_TYPE_WINDOW_IMPL_GEMX, GdkWindowImplGemx))
#define GDK_IS_WINDOW_IMPL_GEMX(o)  (G_TYPE_CHECK_INSTANCE_TYPE ((o), GDK_TYPE_WINDOW_IMPL_GEMX))

typedef struct _GdkWindowImplGemx      GdkWindowImplGemx;
typedef struct _GdkWindowImplGemxClass GdkWindowImplGemxClass;

struct _GdkWindowImplGemx
{
  GdkWindowImpl parent_instance;

  GdkWindow *wrapper;
  GdkScreen *screen;

  short handle;                   /* the AES window's, 0 until it is first shown */
  short kind;                     /* its frame: NAME|MOVER|... or 0, borderless */
  short sliders;                  /* the frame's arrows and sliders GTK's side asked for (N7h) */
  short slide[2], slide_size[2];  /* their knobs, horizontal and vertical: 0-1000, as the AES takes them */
  gboolean open;                  /* wind_open'ed */
  gboolean placed;                /* shown once: a decorated window is centred the first time */
  gboolean override_redirect;
  gboolean maximized;
  GdkRectangle pre_maximize;

  cairo_surface_t *surface;       /* the work area's pixels, rows a multiple of 16 pixels */
  cairo_region_t *dirty;          /* painted since the last copy to the screen */

  GdkCursor *cursor;              /* the cursor GDK set for the pointer over this window */
  gboolean decorations_set;
  GdkWMDecoration decorations;
  GdkWindowTypeHint type_hint;
  GdkGeometry geometry_hints;
  GdkWindowHints geometry_mask;
  gchar *title;
};

struct _GdkWindowImplGemxClass
{
  GdkWindowImplClass parent_class;
};

GType gdk_window_impl_gemx_get_type (void);

void       _gdk_gemx_screen_init_root_window (GdkScreen *screen);
void       _gdk_gemx_display_create_window_impl (GdkDisplay    *display,
                                                   GdkWindow     *window,
                                                   GdkWindow     *real_parent,
                                                   GdkScreen     *screen,
                                                   GdkEventMask   event_mask,
                                                   GdkWindowAttr *attributes,
                                                   gint           attributes_mask);
GdkWindow *_gdk_gemx_window_for_handle (GdkDisplay *display,
                                          short       handle);
void       _gdk_gemx_window_blit       (GdkWindow            *window,
                                          const cairo_region_t *region);
void       _gdk_gemx_window_flush      (GdkWindow *window);
void       _gdk_gemx_window_moved      (GdkWindow *window,
                                          short x, short y, short w, short h);
void       _gdk_gemx_window_fulled     (GdkWindow *window);
gboolean   _gdk_gemx_window_is_temp    (GdkWindow *window);
void       _gdk_gemx_window_grab_check_unmap   (GdkWindow *window,
                                                  gulong     serial);
void       _gdk_gemx_window_grab_check_destroy (GdkWindow *window);

/* ---- devices ---- */

#define GDK_TYPE_GEMX_DEVICE        (gdk_gemx_device_get_type ())
typedef struct _GdkGemxDevice       GdkGemxDevice;
typedef struct _GdkGemxDeviceClass  GdkGemxDeviceClass;
GType gdk_gemx_device_get_type (void);

#define GDK_TYPE_GEMX_DEVICE_MANAGER  (gdk_gemx_device_manager_get_type ())
#define GDK_GEMX_DEVICE_MANAGER(o)    (G_TYPE_CHECK_INSTANCE_CAST ((o), GDK_TYPE_GEMX_DEVICE_MANAGER, GdkGemxDeviceManager))
typedef struct _GdkGemxDeviceManager      GdkGemxDeviceManager;
typedef struct _GdkGemxDeviceManagerClass GdkGemxDeviceManagerClass;

struct _GdkGemxDeviceManager
{
  GdkDeviceManager parent_object;
  GdkDevice *core_pointer;
  GdkDevice *core_keyboard;
};

struct _GdkGemxDeviceManagerClass
{
  GdkDeviceManagerClass parent_class;
};

GType             gdk_gemx_device_manager_get_type (void);
GdkDeviceManager *_gdk_gemx_device_manager_new     (GdkDisplay *display);
GdkDevice        *_gdk_gemx_core_pointer           (GdkDisplay *display);
GdkDevice        *_gdk_gemx_core_keyboard          (GdkDisplay *display);
GdkModifierType   _gdk_gemx_state                  (gint buttons,
                                                      gint kstate);

/* ---- keys ---- */

GdkKeymap *_gdk_gemx_display_get_keymap (GdkDisplay *display);
guint      _gdk_gemx_keyval_for_key     (GdkDisplay *display,
                                           gint        key,
                                           gint        kstate,
                                           guint16    *keycode,
                                           gchar      *text,
                                           gsize       text_size);

/* ---- cursors ---- */

#define GDK_TYPE_GEMX_CURSOR        (gdk_gemx_cursor_get_type ())
typedef struct _GdkGemxCursor       GdkGemxCursor;
typedef struct _GdkGemxCursorClass  GdkGemxCursorClass;
GType gdk_gemx_cursor_get_type (void);

GdkCursor *_gdk_gemx_display_get_cursor_for_type    (GdkDisplay    *display,
                                                       GdkCursorType  cursor_type);
GdkCursor *_gdk_gemx_display_get_cursor_for_name    (GdkDisplay  *display,
                                                       const gchar *name);
GdkCursor *_gdk_gemx_display_get_cursor_for_surface (GdkDisplay      *display,
                                                       cairo_surface_t *surface,
                                                       gdouble          x,
                                                       gdouble          y);
void       _gdk_gemx_display_get_default_cursor_size (GdkDisplay *display,
                                                        guint      *width,
                                                        guint      *height);
void       _gdk_gemx_display_get_maximal_cursor_size (GdkDisplay *display,
                                                        guint      *width,
                                                        guint      *height);
gint       _gdk_gemx_cursor_shape (GdkCursor *cursor);
void       _gdk_gemx_set_shape    (GdkDisplay *display,
                                     gint        shape);

/* ---- the event source ---- */

GSource *_gdk_gemx_event_source_new (GdkDisplay *display);
void     _gdk_gemx_display_queue_events (GdkDisplay *display);
void     _gdk_gemx_set_focus (GdkDisplay *display,
                                GdkWindow  *window);

/* ---- selections, properties, drag and drop ---- */

GdkWindow *_gdk_gemx_display_get_selection_owner (GdkDisplay *display,
                                                    GdkAtom     selection);
gboolean   _gdk_gemx_display_set_selection_owner (GdkDisplay *display,
                                                    GdkWindow  *owner,
                                                    GdkAtom     selection,
                                                    guint32     time,
                                                    gboolean    send_event);
void       _gdk_gemx_display_send_selection_notify (GdkDisplay *display,
                                                      GdkWindow  *requestor,
                                                      GdkAtom     selection,
                                                      GdkAtom     target,
                                                      GdkAtom     property,
                                                      guint32     time);
gint       _gdk_gemx_display_get_selection_property (GdkDisplay *display,
                                                       GdkWindow  *requestor,
                                                       guchar    **data,
                                                       GdkAtom    *ret_type,
                                                       gint       *ret_format);
void       _gdk_gemx_display_convert_selection (GdkDisplay *display,
                                                  GdkWindow  *requestor,
                                                  GdkAtom     selection,
                                                  GdkAtom     target,
                                                  guint32     time);
gint       _gdk_gemx_display_text_property_to_utf8_list (GdkDisplay    *display,
                                                           GdkAtom        encoding,
                                                           gint           format,
                                                           const guchar  *text,
                                                           gint           length,
                                                           gchar       ***list);
gchar     *_gdk_gemx_display_utf8_to_string_target (GdkDisplay  *display,
                                                      const gchar *str);
void       _gdk_gemx_selection_window_destroyed (GdkWindow *window);
gboolean   _gdk_gemx_window_get_property (GdkWindow   *window,
                                            GdkAtom      property,
                                            GdkAtom      type,
                                            gulong       offset,
                                            gulong       length,
                                            gint         pdelete,
                                            GdkAtom     *actual_property_type,
                                            gint        *actual_format_type,
                                            gint        *actual_length,
                                            guchar     **data);
void       _gdk_gemx_window_change_property (GdkWindow    *window,
                                               GdkAtom       property,
                                               GdkAtom       type,
                                               gint          format,
                                               GdkPropMode   mode,
                                               const guchar *data,
                                               gint          nelements);
void       _gdk_gemx_window_delete_property (GdkWindow *window,
                                               GdkAtom    property);

void            _gdk_gemx_window_register_dnd (GdkWindow *window);
GdkDragContext *_gdk_gemx_window_drag_begin   (GdkWindow *window,
                                                 GdkDevice *device,
                                                 GList     *targets,
                                                 gint       x_root,
                                                 gint       y_root);
GdkDragProtocol _gdk_gemx_window_get_drag_protocol (GdkWindow  *window,
                                                      GdkWindow **target);

G_END_DECLS

#endif /* __GDK_PRIVATE_GEMX_H__ */
