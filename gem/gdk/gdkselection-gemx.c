/* gdkselection-gemx.c -- GemX's selections and window properties:
 * the clipboard within the program, and GEM's scrap folder.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d, N7f).  As Broadway's, selections live in the program: GDK
 * keeps who owns each one, and GTK, seeing the owner is one of its own
 * windows, converts the data itself without asking the backend -- which
 * is how copy and paste between the program's widgets work.
 *
 * The CLIPBOARD selection is joined to GEM's clipboard, the scrap folder
 * (N7f): the folder the AES tells programs (scrp_read; GEM.PRG's default
 * is ~/.local/share/gemx/clipboard/, and that is used when the AES says none), and
 * in it SCRAP.TXT, the text GEM's programs share, kept as UTF-8.
 *   - When a window of the program takes CLIPBOARD, GTK's side of GEM
 *     (gem/gtk) is told through its hook; it asks GTK for the clipboard's
 *     text and hands it back to _gdk_gemx_scrap_put_text, which empties
 *     the folder of SCRAP.* (scrp_clear, GEM's rule) and writes SCRAP.TXT
 *     anew (a file of its own, renamed into place).
 *   - What SCRAP.TXT was when the program took CLIPBOARD, or last wrote
 *     it, is kept (its device, inode, size and time).  When another
 *     program has written it since, the program's ownership is over: GDK
 *     forgets it and tells the owner (GDK_SELECTION_CLEAR), so that GTK
 *     asks the backend instead of its own widget.
 *   - Asking for CLIPBOARD when nobody in the program owns it is answered
 *     from SCRAP.TXT: TARGETS, UTF8_STRING, TEXT and text/plain;charset=
 *     utf-8 as UTF-8, STRING and text/plain as Latin-1 -- a
 *     GDK_SELECTION_NOTIFY queued at once with a property, whose data
 *     gdk_selection_property_get then takes (one reply waiting for each
 *     request, in order).  A text that is not UTF-8 is read as Latin-1;
 *     CR LF becomes LF.
 * Any other selection nobody in the program owns, or no SCRAP.TXT, gets
 * at once the answer "no data" (a GDK_SELECTION_NOTIFY with no property),
 * so GTK does not wait for a reply that cannot come.  Windows have no
 * properties of a window system's (there is none to keep them).
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkgemx.h"
#include "gdkselection.h"
#include "gdkproperty.h"

#include <string.h>
#include <sys/stat.h>
#include <glib/gstdio.h>

#include <aes.h>

typedef struct
{
  GdkAtom selection;
  GdkWindow *owner;
} OwnerInfo;

static GSList *owner_list;

/* ---- the scrap folder (N7f) ---- */

typedef struct
{
  gboolean exists;
  dev_t dev;
  ino_t ino;
  off_t size;
  time_t mtime;
} ScrapStamp;

typedef struct
{
  GdkWindow *requestor;
  GdkAtom type;
  gint format;
  guchar *data;                         /* g_malloc'ed, a NUL after it: GTK frees it */
  gint length;                          /* in bytes */
} Reply;

static GdkGemxClipboardHook clipboard_hook;
static ScrapStamp clipboard_stamp;      /* SCRAP.TXT when CLIPBOARD was taken or last written */
static GQueue replies = G_QUEUE_INIT;   /* the answers a requestor has yet to take */

static GdkAtom
clipboard_atom (void)
{
  return gdk_atom_intern_static_string ("CLIPBOARD");
}

void
_gdk_gemx_set_clipboard_hook (GdkGemxClipboardHook hook)
{
  clipboard_hook = hook;
}

/* the scrap folder: the AES's, else ~/.local/share/gemx/clipboard; made if asked */
static gchar *
scrap_dir (gboolean make)
{
  char dir[256];
  gchar *d;

  memset (dir, 0, sizeof (dir));
  if (scrp_read (dir) && dir[0])
    d = g_strdup (dir);
  else
    d = g_build_filename (g_get_home_dir (), ".local", "share", "gemx", "clipboard", NULL);   /* N11b */
  if (make)
    g_mkdir_with_parents (d, 0700);
  return d;
}

static gchar *
scrap_text_path (gboolean make)
{
  gchar *d = scrap_dir (make), *p = g_build_filename (d, "SCRAP.TXT", NULL);

  g_free (d);
  return p;
}

static ScrapStamp
scrap_stamp (void)
{
  ScrapStamp st;
  gchar *p = scrap_text_path (FALSE);
  struct stat sb;

  memset (&st, 0, sizeof (st));
  if (g_stat (p, &sb) == 0)
    {
      st.exists = TRUE;
      st.dev = sb.st_dev;
      st.ino = sb.st_ino;
      st.size = sb.st_size;
      st.mtime = sb.st_mtime;
    }
  g_free (p);
  return st;
}

static gboolean
same_stamp (const ScrapStamp *a,
            const ScrapStamp *b)
{
  if (a->exists != b->exists)
    return FALSE;
  return !a->exists ||
         (a->dev == b->dev && a->ino == b->ino && a->size == b->size && a->mtime == b->mtime);
}

/* the clipboard's text as SCRAP.TXT, for GEM's programs (GTK's side of GEM calls it) */
gboolean
_gdk_gemx_scrap_put_text (const gchar *text,
                            gssize       length)
{
  GError *error = NULL;
  gchar *p;
  gboolean ok;

  if (!text)
    return FALSE;
  if (length < 0)
    length = strlen (text);
  p = scrap_text_path (TRUE);
  scrp_clear ();                        /* GEM's rule: the folder's SCRAP.* gone first */
  ok = g_file_set_contents (p, text, length, &error);
  if (!ok)
    {
      g_warning ("GemX: the scrap folder's %s not written: %s", p, error->message);
      g_error_free (error);
    }
  g_free (p);
  clipboard_stamp = scrap_stamp ();
  return ok;
}

/* SCRAP.TXT as UTF-8 with LF line ends, NULL if there is none */
static gchar *
scrap_read_text (void)
{
  gchar *p = scrap_text_path (FALSE), *raw = NULL, *text;
  gsize len = 0, i, j;

  if (!g_file_get_contents (p, &raw, &len, NULL))
    {
      g_free (p);
      return NULL;
    }
  g_free (p);
  if (g_utf8_validate (raw, len, NULL))
    text = raw;
  else
    {
      text = g_convert (raw, len, "UTF-8", "ISO-8859-1", NULL, &len, NULL);
      g_free (raw);
      if (!text)
        return NULL;
    }
  for (i = j = 0; i < len; i++)         /* CR LF as LF; a NUL ends it */
    {
      if (!text[i])
        break;
      if (text[i] == '\r' && i + 1 < len && text[i + 1] == '\n')
        continue;
      text[j++] = text[i];
    }
  text[j] = 0;
  return text;
}

static void
reply_free (Reply *r)
{
  g_free (r->data);
  g_free (r);
}

/* the reply to CLIPBOARD's target from SCRAP.TXT, or NULL */
static Reply *
scrap_reply (GdkWindow *requestor,
             GdkAtom    target)
{
  GdkAtom utf8 = gdk_atom_intern_static_string ("UTF8_STRING"),
          text_atom = gdk_atom_intern_static_string ("TEXT"),
          plain_utf8 = gdk_atom_intern_static_string ("text/plain;charset=utf-8"),
          plain = gdk_atom_intern_static_string ("text/plain"),
          targets = gdk_atom_intern_static_string ("TARGETS");
  gchar *text;
  Reply *r;

  if (target != targets && target != utf8 && target != text_atom && target != plain_utf8 &&
      target != GDK_TARGET_STRING && target != plain)
    return NULL;
  text = scrap_read_text ();
  if (!text)
    return NULL;
  r = g_new0 (Reply, 1);
  r->requestor = requestor;
  if (target == targets)
    {
      GdkAtom list[6] = { targets, utf8, text_atom, plain_utf8, GDK_TARGET_STRING, plain };

      r->type = GDK_SELECTION_TYPE_ATOM;
      r->format = 32;
      r->length = sizeof (list);
      r->data = g_malloc0 (sizeof (list) + 1);
      memcpy (r->data, list, sizeof (list));
      g_free (text);
    }
  else if (target == GDK_TARGET_STRING || target == plain)
    {
      gsize n = 0;
      gchar *latin1 = g_convert_with_fallback (text, -1, "ISO-8859-1", "UTF-8", "?", NULL, &n, NULL);

      g_free (text);
      if (!latin1)
        {
          g_free (r);
          return NULL;
        }
      r->type = GDK_TARGET_STRING;
      r->format = 8;
      r->length = (gint) n;
      r->data = (guchar *) latin1;      /* g_convert's: a NUL after it */
    }
  else
    {
      r->type = utf8;
      r->format = 8;
      r->length = (gint) strlen (text);
      r->data = (guchar *) text;
    }
  return r;
}

/* ---- the selections ---- */

void
_gdk_gemx_selection_window_destroyed (GdkWindow *window)
{
  GSList *l = owner_list;
  GList *q;

  while (l)
    {
      OwnerInfo *info = l->data;

      l = l->next;
      if (info->owner == window)
        {
          owner_list = g_slist_remove (owner_list, info);
          g_free (info);
        }
    }
  for (q = replies.head; q; )
    {
      Reply *r = q->data;
      GList *next = q->next;

      if (r->requestor == window)
        {
          g_queue_delete_link (&replies, q);
          reply_free (r);
        }
      q = next;
    }
}

gboolean
_gdk_gemx_display_set_selection_owner (GdkDisplay *display,
                                         GdkWindow  *owner,
                                         GdkAtom     selection,
                                         guint32     time,
                                         gboolean    send_event)
{
  GSList *l;

  if (gdk_display_is_closed (display))
    return FALSE;

  for (l = owner_list; l; l = l->next)
    {
      OwnerInfo *info = l->data;

      if (info->selection == selection)
        {
          owner_list = g_slist_remove (owner_list, info);
          g_free (info);
          break;
        }
    }

  if (owner)
    {
      OwnerInfo *info = g_new (OwnerInfo, 1);

      info->owner = owner;
      info->selection = selection;
      owner_list = g_slist_prepend (owner_list, info);
      if (selection == clipboard_atom ())
        {
          clipboard_stamp = scrap_stamp ();     /* what another program's copy would change */
          if (clipboard_hook)
            clipboard_hook ();                  /* GTK's side: the text into SCRAP.TXT, later */
        }
    }
  return TRUE;
}

GdkWindow *
_gdk_gemx_display_get_selection_owner (GdkDisplay *display,
                                         GdkAtom     selection)
{
  GSList *l;

  if (gdk_display_is_closed (display))
    return NULL;
  for (l = owner_list; l; l = l->next)
    {
      OwnerInfo *info = l->data;
      ScrapStamp now;

      if (info->selection != selection)
        continue;
      if (selection != clipboard_atom ())
        return info->owner;
      now = scrap_stamp ();
      if (same_stamp (&now, &clipboard_stamp))
        return info->owner;
      /* another program copied since: the program's clipboard is over */
      {
        GdkEvent *event = gdk_event_new (GDK_SELECTION_CLEAR);

        event->selection.window = g_object_ref (info->owner);
        event->selection.send_event = FALSE;
        event->selection.selection = selection;
        event->selection.time = _gdk_gemx_time ();
        _gdk_gemx_display_queue_event (display, event);
      }
      owner_list = g_slist_remove (owner_list, info);
      g_free (info);
      return NULL;
    }
  return NULL;
}

/* nobody in the program has it: CLIPBOARD from SCRAP.TXT, else "no data" -- at once */
void
_gdk_gemx_display_convert_selection (GdkDisplay *display,
                                       GdkWindow  *requestor,
                                       GdkAtom     selection,
                                       GdkAtom     target,
                                       guint32     time)
{
  GdkEvent *event = gdk_event_new (GDK_SELECTION_NOTIFY);
  Reply *r = selection == clipboard_atom () ? scrap_reply (requestor, target) : NULL;

  if (r)
    g_queue_push_tail (&replies, r);
  event->selection.window = g_object_ref (requestor);
  event->selection.send_event = FALSE;
  event->selection.selection = selection;
  event->selection.target = target;
  event->selection.property = r ? gdk_atom_intern_static_string ("GDK_SELECTION") : GDK_NONE;
  event->selection.time = time;
  event->selection.requestor = g_object_ref (requestor);  /* gdk_event_free lets it go too */
  _gdk_gemx_display_queue_event (display, event);
}

/* the reply waiting for requestor, the first: its data GTK's to free */
gint
_gdk_gemx_display_get_selection_property (GdkDisplay *display,
                                            GdkWindow  *requestor,
                                            guchar    **data,
                                            GdkAtom    *ret_type,
                                            gint       *ret_format)
{
  GList *q;

  for (q = replies.head; q; q = q->next)
    {
      Reply *r = q->data;
      gint length = r->length;

      if (r->requestor != requestor)
        continue;
      g_queue_delete_link (&replies, q);
      if (ret_type)
        *ret_type = r->type;
      if (ret_format)
        *ret_format = r->format;
      if (data)
        *data = r->data;
      else
        g_free (r->data);
      g_free (r);
      return length;
    }
  if (ret_type)
    *ret_type = GDK_NONE;
  if (ret_format)
    *ret_format = 0;
  if (data)
    *data = NULL;
  return 0;
}

void
_gdk_gemx_display_send_selection_notify (GdkDisplay *display,
                                           GdkWindow  *requestor,
                                           GdkAtom     selection,
                                           GdkAtom     target,
                                           GdkAtom     property,
                                           guint32     time)
{
}

static gint
make_list (const gchar   *text,
           gint           length,
           gboolean       latin1,
           gchar       ***list)
{
  GSList *strings = NULL, *l;
  gint n_strings = 0, i;
  const gchar *p = text, *q;

  while (p < text + length)
    {
      gchar *str;

      q = p;
      while (q < text + length && *q)
        q++;
      if (latin1)
        str = g_convert (p, q - p, "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
      else
        {
          str = g_strndup (p, q - p);
          if (!g_utf8_validate (str, -1, NULL))
            g_clear_pointer (&str, g_free);
        }
      if (str)
        {
          strings = g_slist_prepend (strings, str);
          n_strings++;
        }
      p = q + 1;
    }

  if (list)
    {
      *list = g_new (gchar *, n_strings + 1);
      (*list)[n_strings] = NULL;
    }
  i = n_strings;
  for (l = strings; l; l = l->next)
    {
      if (list)
        (*list)[--i] = l->data;
      else
        g_free (l->data);
    }
  g_slist_free (strings);
  return n_strings;
}

gint
_gdk_gemx_display_text_property_to_utf8_list (GdkDisplay    *display,
                                                GdkAtom        encoding,
                                                gint           format,
                                                const guchar  *text,
                                                gint           length,
                                                gchar       ***list)
{
  g_return_val_if_fail (text != NULL, 0);
  g_return_val_if_fail (length >= 0, 0);

  if (encoding == GDK_TARGET_STRING)
    return make_list ((const gchar *) text, length, TRUE, list);
  if (encoding == gdk_atom_intern_static_string ("UTF8_STRING"))
    return make_list ((const gchar *) text, length, FALSE, list);
  if (list)
    *list = NULL;
  return 0;
}

gchar *
_gdk_gemx_display_utf8_to_string_target (GdkDisplay  *display,
                                           const gchar *str)
{
  return g_strdup (str);
}

/* ---- window properties: none ---- */

gboolean
_gdk_gemx_window_get_property (GdkWindow   *window,
                                 GdkAtom      property,
                                 GdkAtom      type,
                                 gulong       offset,
                                 gulong       length,
                                 gint         pdelete,
                                 GdkAtom     *actual_property_type,
                                 gint        *actual_format_type,
                                 gint        *actual_length,
                                 guchar     **data)
{
  return FALSE;
}

void
_gdk_gemx_window_change_property (GdkWindow    *window,
                                    GdkAtom       property,
                                    GdkAtom       type,
                                    gint          format,
                                    GdkPropMode   mode,
                                    const guchar *data,
                                    gint          nelements)
{
}

void
_gdk_gemx_window_delete_property (GdkWindow *window,
                                    GdkAtom    property)
{
}
