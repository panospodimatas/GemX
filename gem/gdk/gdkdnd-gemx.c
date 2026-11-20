/* gdkdnd-gemx.c -- GemX's drag and drop: the GdkDragContext class,
 * without a protocol yet.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  As Broadway's: a drag can be begun, so that GTK's code
 * that starts one works, but it finds no window to drop on and ends with
 * nothing done.  Neither GEM's AP_DRAGDROP between programs nor drops
 * between the program's own windows are made yet.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkdndprivate.h"

#define GDK_TYPE_GEMX_DRAG_CONTEXT  (gdk_gemx_drag_context_get_type ())

typedef struct _GdkGemxDragContext      GdkGemxDragContext;
typedef struct _GdkGemxDragContextClass GdkGemxDragContextClass;

static GType gdk_gemx_drag_context_get_type (void);

struct _GdkGemxDragContext
{
  GdkDragContext context;
};

struct _GdkGemxDragContextClass
{
  GdkDragContextClass parent_class;
};

G_DEFINE_TYPE (GdkGemxDragContext, gdk_gemx_drag_context, GDK_TYPE_DRAG_CONTEXT)

static void
gdk_gemx_drag_context_init (GdkGemxDragContext *context)
{
}

GdkDragContext *
_gdk_gemx_window_drag_begin (GdkWindow *window,
                               GdkDevice *device,
                               GList     *targets,
                               gint       x_root,
                               gint       y_root)
{
  GdkDragContext *context = g_object_new (GDK_TYPE_GEMX_DRAG_CONTEXT, NULL);

  context->display = gdk_window_get_display (window);
  return context;
}

GdkDragProtocol
_gdk_gemx_window_get_drag_protocol (GdkWindow  *window,
                                      GdkWindow **target)
{
  return GDK_DRAG_PROTO_NONE;
}

void
_gdk_gemx_window_register_dnd (GdkWindow *window)
{
}

static GdkWindow *
gdk_gemx_drag_context_find_window (GdkDragContext  *context,
                                     GdkWindow       *drag_window,
                                     GdkScreen       *screen,
                                     gint             x_root,
                                     gint             y_root,
                                     GdkDragProtocol *protocol)
{
  if (protocol)
    *protocol = GDK_DRAG_PROTO_NONE;
  return NULL;
}

static gboolean
gdk_gemx_drag_context_drag_motion (GdkDragContext  *context,
                                     GdkWindow       *dest_window,
                                     GdkDragProtocol  protocol,
                                     gint             x_root,
                                     gint             y_root,
                                     GdkDragAction    suggested_action,
                                     GdkDragAction    possible_actions,
                                     guint32          time)
{
  return FALSE;
}

static void
gdk_gemx_drag_context_time (GdkDragContext *context,
                              guint32         time)
{
}

static void
gdk_gemx_drag_context_drag_status (GdkDragContext *context,
                                     GdkDragAction   action,
                                     guint32         time)
{
}

static void
gdk_gemx_drag_context_drop_reply (GdkDragContext *context,
                                    gboolean        ok,
                                    guint32         time)
{
}

static GdkAtom
gdk_gemx_drag_context_get_selection (GdkDragContext *context)
{
  return GDK_NONE;
}

static gboolean
gdk_gemx_drag_context_drop_status (GdkDragContext *context)
{
  return FALSE;
}

static void
gdk_gemx_drag_context_class_init (GdkGemxDragContextClass *klass)
{
  GdkDragContextClass *context_class = GDK_DRAG_CONTEXT_CLASS (klass);

  context_class->find_window = gdk_gemx_drag_context_find_window;
  context_class->drag_status = gdk_gemx_drag_context_drag_status;
  context_class->drag_motion = gdk_gemx_drag_context_drag_motion;
  context_class->drag_abort = gdk_gemx_drag_context_time;
  context_class->drag_drop = gdk_gemx_drag_context_time;
  context_class->drop_reply = gdk_gemx_drag_context_drop_reply;
  context_class->drop_finish = gdk_gemx_drag_context_drop_reply;
  context_class->drop_status = gdk_gemx_drag_context_drop_status;
  context_class->get_selection = gdk_gemx_drag_context_get_selection;
}
