/* gtkgemx-menu.c - the menu bridge: a window's GtkMenuBar shown as the
 * program's GEM menu bar (N7f)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7f).  A GEM program has one menu bar, at the top of the
 * screen, which GEM.PRG draws and opens from an OBJECT tree the program
 * gives it (menu_bar).  A GTK program has a GtkMenuBar in its window.  The
 * bridge takes the GtkMenuBar of the program's active window, hides it in
 * the window, and gives GEM a tree made of it:
 *
 *   - Which bar: an emission hook on GtkWidget's "map" sees each GtkMenuBar
 *     shown in a toplevel GtkWindow; the bar is adopted from an idle
 *     callback (not within its own map), hidden (gtk_widget_hide, and
 *     no_show_all so that gtk_widget_show_all leaves it so; shown again
 *     by the program, it is hidden again).  The window whose bar GEM shows
 *     is the last of them to be active (notify::is-active); a window
 *     without a bar -- a dialog -- leaves the bar as it is.  When the last
 *     window with a bar goes, the program's bar is taken away
 *     (MENU_HIDE): GEM.PRG shows the bar it covered.
 *
 *   - The tree (GEM's convention, the bare-metal edition's D123, D130): the program's name
 *     first (g_get_application_name; ot_menu_title tells GEM.PRG the same
 *     name), its drop-down "About <name>..." -- the program's own About
 *     item (a label starting "About", stock gtk-about, an action named
 *     ...about) or, if it has none, the words disabled; then the bar's
 *     titles, their mnemonics' underscores gone.  A drop-down lists its
 *     items: the words, the accelerator at the right in GEM's way ("^S",
 *     "Shift+^F", "Alt+F4"), separators as disabled lines (none first,
 *     last or two together), insensitive items disabled, check and radio
 *     items checked when active, hidden items left out.  The strings carry
 *     what the bare-metal edition's object library draws (objc.c, D130): \x01 before the
 *     words of an item (drawn past the check mark; GEM.PRG puts it there
 *     itself for the first 48 items of a bar's drop-down, the first 256 of
 *     the bar, so the bridge puts it only where GEM.PRG will not), a tab,
 *     three digits and the key for the key's column.  The key is in no
 *     form GEM.PRG reads as a menu's key, so GEM.PRG leaves the key to
 *     the program: GTK's own accelerators go on working, and in the window
 *     that has the keyboard (a dialog's Ctrl+V is the dialog's).
 *     Accelerators of items under a hidden GtkMenuBar would not activate
 *     (GTK asks the bar, which must be drawable); the bridge answers the
 *     bar's can-activate-accel itself: yes while its window is mapped and
 *     the bar sensitive.  A program that handles its keys itself (Geany)
 *     is not concerned.
 *
 *   - Submenus: an item of a drop-down with a submenu gets an AES submenu
 *     (menu_attach: GEM.PRG opens it to the item's right) -- 32 at most,
 *     the AES's number; a submenu's own submenus, and those after the
 *     32nd, are shown in place, under a disabled heading, their items
 *     indented.  A drop-down longer than the screen is laid out in
 *     columns.  GEM.PRG's copy of the bar has room for about a thousand
 *     objects and 32 KB of text; past that the longest lists are cut short
 *     ("...").
 *
 *   - Keeping it in step: the bar's items, their labels and their menus
 *     are watched (notify, accel-closures-changed, insert, remove), and a
 *     change makes the tree again 60 ms later.  If only states differ
 *     (sensitive, checked), they are copied into the tree GEM.PRG has and
 *     it is told once (MENU_CHANGED); if the tree differs, the new one is
 *     given in two steps, so that the AES's submenus are attached in a
 *     known order: the new bar first without submenus, then the old
 *     submenus detached, the new ones attached to a second copy of the
 *     bar, which is given last.
 *
 *   - Choosing: GDK's event source hands MN_SELECTED to the bridge's hook
 *     (gdkgemx.h): the title, the item in its tree, and its box as
 *     GEM.PRG numbers its copy -- the bar's objects, then each submenu's
 *     tree in the order attached -- which says which tree the item is in.
 *     The GtkMenuItem is looked up at once; an idle callback then sets the
 *     title normal again (menu_tnormal) and activates the item
 *     (gtk_menu_item_activate: a check item toggles).
 *
 * With GTK_GEMX_MENU_TRACE set, the bridge says where GEM shows each
 * title and item (their middles, from objc_offset on the trees and where
 * GEM.PRG opens a drop-down and a submenu), for the gates:
 *   GTKGEM: menu TITLE at X,Y
 *   GTKGEM: item TITLE/LABEL at X,Y      (TITLE/SUBMENU/LABEL in a submenu)
 *   GTKGEM: activated LABEL
 */
#include "config.h"
#include <gtk/gtk.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gdkgemx.h"
#include "gtkgemx.h"

#undef G_ICON                   /* GIO's cast macro; aes.h names an object type so */
#include <aes.h>

short aes_text_width (const char *s);   /* AES.SLB's: a string's width in the system font (aes_int.h) */

#define BAR_H       19          /* the menu bar */
#define TITLE_Y     1
#define TITLE_H     17
#define DROP_Y      (TITLE_Y + TITLE_H)     /* where GEM.PRG opens a drop-down */
#define DESK_X      4           /* GEM.PRG puts the program's name there */
#define IH          18          /* an item's height, the Desktop's */
#define WORDS_X     22          /* the words' indent, past the check mark (objc.c) */
#define KEY_GAP     16
#define ARROW_W     16          /* a submenu's arrow */
#define MIN_COL_W   140
#define MAX_SUBS    32          /* the AES's submenus (gemmenu.h) */
#define MAX_OBJS    960         /* GEM.PRG's copy: about 1015 objects; a margin kept */
#define MAX_TEXT    30000       /* ... and 32 KB of text */
#define SRV_BOX     48          /* GEM.PRG marks the first 48 items of a bar's drop-down */
#define SRV_TEXTS   256         /* ... the first 256 of the bar */
#define MAX_WORDS   96
#define MAX_NEST    6
#define SYNC_MS     60

static const gchar line_text[] = "------------------------------";
static const gchar nbsp2[] = "\xc2\xa0\xc2\xa0";

typedef enum
{
  ROW_ITEM,
  ROW_LINE,
  ROW_HEAD,                     /* a submenu shown in place: its words, disabled */
  ROW_SUB                       /* an item with a GEM submenu; a bar's title */
} RowKind;

typedef struct _Row Row;
struct _Row
{
  RowKind kind;
  GtkWidget *item;              /* its GtkMenuItem, a reference; NULL for a line or a heading */
  gchar *words;                 /* as shown */
  gchar *path;                  /* TITLE/.../WORDS, the trace's */
  gchar *key;                   /* the accelerator, GEM's way, or NULL */
  gboolean disabled, checked;
  gint indent;                  /* under how many headings */
  GPtrArray *sub;               /* ROW_SUB: its rows (borrowed) */
  gint sub_index;               /* ROW_SUB: its GEM submenu */
};

typedef struct
{
  OBJECT *o;
  gint n, size;
} Tree;

typedef struct
{
  Tree tree;
  gint at;                      /* the bar's item it hangs on */
  GPtrArray *map;               /* object -> Row */
  gint x, y;                    /* where GEM.PRG shows it */
} Sub;

typedef struct
{
  Tree bar;
  GPtrArray *map;               /* the bar's objects -> Row */
  Sub sub[MAX_SUBS];
  gint nsub;
  GPtrArray *rows;              /* every Row, owned */
  GPtrArray *strings;           /* every text the trees point to, owned */
} MenuSet;

typedef struct
{
  gint title;
  GtkWidget *item;
  gchar *words;
} Chosen;

static gboolean trace;
static GList *windows;          /* the windows with a bar, the last active first */
static GtkWidget *current;      /* the one whose bar GEM shows */
static gboolean want_show;      /* current was activated: the bar GEM's again if another's is shown */
static MenuSet *shown;          /* the trees GEM.PRG has */
static guint sync_id, adopt_id, chosen_id;
static GSList *pending_bars;
static GQueue chosen_q = G_QUEUE_INIT;
static GHashTable *widths;

/* ---- texts ---- */

static gint
text_w (const gchar *s)
{
  gpointer v;
  gint w;

  if (!widths)
    widths = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  if (g_hash_table_lookup_extended (widths, s, NULL, &v))
    return GPOINTER_TO_INT (v);
  if (g_hash_table_size (widths) > 4096)
    g_hash_table_remove_all (widths);
  w = aes_text_width (s);
  g_hash_table_insert (widths, g_strdup (s), GINT_TO_POINTER (w));
  return w;
}

/* blanks as one blank, none at the ends; a mnemonic's underscore gone; not too long */
static gchar *
clean_words (const gchar *s,
             gboolean     mnemonic)
{
  GString *g = g_string_new (NULL);
  gboolean blank = FALSE;

  for (; s && *s; s++)
    {
      gchar c = *s;

      if (mnemonic && c == '_')
        {
          if (s[1] != '_')
            continue;
          s++;
        }
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
          if (g->len && !blank)
            g_string_append_c (g, ' ');
          blank = TRUE;
          continue;
        }
      blank = FALSE;
      g_string_append_c (g, c);
    }
  while (g->len && g->str[g->len - 1] == ' ')
    g_string_truncate (g, g->len - 1);
  if (g->len > MAX_WORDS)
    {
      const gchar *end = g_utf8_find_prev_char (g->str, g->str + MAX_WORDS - 3);

      g_string_truncate (g, end ? (gsize) (end - g->str) : 0);
      g_string_append (g, "...");
    }
  return g_string_free (g, FALSE);
}

static GtkWidget *
find_label (GtkWidget *w)
{
  GtkWidget *found = NULL;
  GList *kids, *l;

  if (!w)
    return NULL;
  if (GTK_IS_LABEL (w))
    return w;
  if (!GTK_IS_CONTAINER (w))
    return NULL;
  kids = gtk_container_get_children (GTK_CONTAINER (w));
  for (l = kids; l && !found; l = l->next)
    found = find_label (l->data);
  g_list_free (kids);
  return found;
}

static gchar *
item_words (GtkWidget *item)
{
  GtkWidget *label = find_label (gtk_bin_get_child (GTK_BIN (item)));
  const gchar *t = label ? gtk_label_get_text (GTK_LABEL (label)) : NULL;

  if (t && *t)
    return clean_words (t, FALSE);
  t = gtk_menu_item_get_label (GTK_MENU_ITEM (item));
  return clean_words (t ? t : "", TRUE);
}

/* a key as GEM's menus show it: Shift+, Alt+, then ^ for Control, then the key */
static gchar *
key_words (guint           key,
           GdkModifierType mods)
{
  GString *g = g_string_new (NULL);
  gunichar u = gdk_keyval_to_unicode (gdk_keyval_to_upper (key));

  if (mods & GDK_SHIFT_MASK)
    g_string_append (g, "Shift+");
  if (mods & GDK_MOD1_MASK)
    g_string_append (g, "Alt+");
  if (mods & GDK_SUPER_MASK)
    g_string_append (g, "Super+");
  if (mods & GDK_CONTROL_MASK)
    g_string_append_c (g, '^');
  if (u > 0x20 && u != 0x7F && g_unichar_isprint (u))
    g_string_append_unichar (g, g_unichar_toupper (u));
  else
    {
      const gchar *n = gdk_keyval_name (key);
      gsize start = g->len;
      const gchar *c;

      for (c = n ? n : "?"; *c; c++)
        g_string_append_c (g, *c == '_' ? ' ' : *c);
      if (g->len > start)
        g->str[start] = g_ascii_toupper (g->str[start]);
    }
  return g_string_free (g, FALSE);
}

static gboolean
same_closure (GtkAccelKey *key,
              GClosure    *closure,
              gpointer     data)
{
  return closure == data;
}

/* the item's accelerator, as its GtkAccelLabel shows it, or NULL */
static gchar *
item_key (GtkWidget *item)
{
  GtkWidget *label = find_label (gtk_bin_get_child (GTK_BIN (item)));
  guint key = 0;
  GdkModifierType mods = 0;
  GList *closures, *l;

  if (label && GTK_IS_ACCEL_LABEL (label))
    gtk_accel_label_get_accel (GTK_ACCEL_LABEL (label), &key, &mods);     /* one set by hand (GMenuModel's) */
  if (!key)
    {
      closures = gtk_widget_list_accel_closures (item);
      for (l = closures; l && !key; l = l->next)
        {
          GtkAccelGroup *group = gtk_accel_group_from_accel_closure (l->data);
          GtkAccelKey *k = group ? gtk_accel_group_find (group, same_closure, l->data) : NULL;

          if (k && k->accel_key && (k->accel_flags & GTK_ACCEL_VISIBLE))
            {
              key = k->accel_key;
              mods = k->accel_mods;
            }
        }
      g_list_free (closures);
    }
  return key ? key_words (key, mods) : NULL;
}

static gboolean
is_about (GtkWidget   *item,
          const gchar *words)
{
  const gchar *label = gtk_menu_item_get_label (GTK_MENU_ITEM (item));
  const gchar *action = GTK_IS_ACTIONABLE (item) ? gtk_actionable_get_action_name (GTK_ACTIONABLE (item)) : NULL;

  if (!g_ascii_strncasecmp (words, "About", 5))
    return TRUE;
  if (label && !strcmp (label, "gtk-about"))
    return TRUE;
  return action && g_str_has_suffix (action, ".about");
}

/* the program's name: its application name, else its prgname with a capital ("geany": "Geany"), else --
 * GDK's "<unknown>" for a program that gave GTK no argv (NAppGUI's GtkApplication) -- its file's name, an
 * extension off and an 8.3 file's capitals lowered ("NOTEPAD.PRG": "Notepad") */
static const gchar *
app_name (void)
{
  static gchar *name;
  const gchar *n = g_get_application_name (), *prg = g_get_prgname ();

  if (name)
    return name;
  if (n && !strcmp (n, "<unknown>"))
    n = NULL;
  if (prg && !strcmp (prg, "<unknown>"))
    prg = NULL;
  if (!n || !*n)
    n = prg;
  if (!n || !*n)
    {
      extern char *program_invocation_short_name;  /* GemX: musl's getprogname, argv[0]'s last part */
      const gchar *file = program_invocation_short_name;
      gchar *dot;

      if (!file || !*file)
        file = "GTK";
      name = g_strdup (file);
      if ((dot = strrchr (name, '.')) && dot != name)
        *dot = 0;
      gboolean caps = TRUE;
      for (const gchar *c = name; *c; c++)
        caps = caps && !g_ascii_islower (*c);
      if (caps)                                          /* all capitals: an Atari's name */
        for (gchar *c = name + 1; *c; c++)
          *c = g_ascii_tolower (*c);
      return name;
    }
  name = g_strdup (n);
  if (prg && !strcmp (n, prg))
    name[0] = g_ascii_toupper (name[0]);
  return name;
}

/* the name as GEM.PRG shows it in the bar (menu.c name_of): "\x02 name ", an 8.3 file's capitals lowered */
static gchar *
bar_name (const gchar *name)
{
  gchar *n = g_strndup (name, 39), *s;
  gboolean upper = TRUE;
  gchar *c;

  g_strchomp (n);
  for (c = n; *c; c++)
    if ((*c >= 'a' && *c <= 'z') || *c == '.' || *c == ' ' || *c == '(')
      upper = FALSE;
  for (c = n + (*n ? 1 : 0); upper && *c; c++)
    if (*c >= 'A' && *c <= 'Z')
      *c = (gchar) (*c + 32);
  s = g_strdup_printf ("\x02 %s ", n);
  g_free (n);
  if (strlen (s) > 47)
    s[47] = 0;
  return s;
}

/* ---- the rows of GTK's menus ---- */

static void schedule_sync (void);

static void
on_notify (GObject    *object,
           GParamSpec *pspec,
           gpointer    data)
{
  schedule_sync ();
}

static void
on_accels (GtkWidget *widget,
           gpointer   data)
{
  schedule_sync ();
}

static void
on_insert (GtkMenuShell *shell,
           GtkWidget    *child,
           gint          position,
           gpointer      data)
{
  schedule_sync ();
}

static void
on_remove (GtkContainer *container,
           GtkWidget    *child,
           gpointer      data)
{
  schedule_sync ();
}

/* a change of this item, label or menu: the tree made again */
static void
watch (gpointer object)
{
  if (!object || g_object_get_data (object, "gtkgem-watched"))
    return;
  g_object_set_data (object, "gtkgem-watched", GINT_TO_POINTER (1));
  if (GTK_IS_MENU_SHELL (object))
    {
      g_signal_connect_after (object, "insert", G_CALLBACK (on_insert), NULL);
      g_signal_connect_after (object, "remove", G_CALLBACK (on_remove), NULL);
      return;
    }
  g_signal_connect (object, "notify", G_CALLBACK (on_notify), NULL);
  if (GTK_IS_MENU_ITEM (object))
    g_signal_connect (object, "accel-closures-changed", G_CALLBACK (on_accels), NULL);
}

static void
row_free (gpointer data)
{
  Row *r = data;

  if (r->item)
    g_object_unref (r->item);
  g_free (r->words);
  g_free (r->path);
  g_free (r->key);
  if (r->sub)
    g_ptr_array_unref (r->sub);
  g_free (r);
}

static Row *
row_new (MenuSet     *set,
         RowKind      kind,
         GtkWidget   *item,
         gchar       *words,     /* taken */
         const gchar *parent_path)
{
  Row *r = g_new0 (Row, 1);

  r->kind = kind;
  r->item = item ? g_object_ref (item) : NULL;
  r->words = words ? words : g_strdup ("");
  r->path = parent_path ? g_strdup_printf ("%s/%s", parent_path, r->words) : g_strdup (r->words);
  r->sub_index = -1;
  g_ptr_array_add (set->rows, r);
  return r;
}

/* no line first, last, or after another */
static void
tidy (GPtrArray *rows)
{
  guint i = 0;

  while (i < rows->len)
    {
      Row *r = g_ptr_array_index (rows, i);
      gboolean drop = FALSE;

      if (r->kind == ROW_LINE)
        drop = i == 0 || i + 1 == rows->len ||
               ((Row *) g_ptr_array_index (rows, i - 1))->kind == ROW_LINE;
      if (drop)
        g_ptr_array_remove_index (rows, i);
      else
        i++;
    }
  while (rows->len && ((Row *) g_ptr_array_index (rows, rows->len - 1))->kind == ROW_LINE)
    g_ptr_array_remove_index (rows, rows->len - 1);
}

/* menu's items into rows: at depth 0 (a drop-down's) a submenu is a ROW_SUB with rows of its own; deeper, a heading
 * and its items after it, indented */
static void
collect (MenuSet     *set,
         GtkWidget   *menu,
         GPtrArray   *rows,
         const gchar *path,
         gint         indent,
         gint         depth,
         gboolean     off,
         Row        **about)
{
  GList *kids = gtk_container_get_children (GTK_CONTAINER (menu)), *l;

  for (l = kids; l; l = l->next)
    {
      GtkWidget *w = l->data, *submenu;
      gboolean disabled;
      Row *r;

      if (!GTK_IS_MENU_ITEM (w))
        continue;
      watch (w);
      G_GNUC_BEGIN_IGNORE_DEPRECATIONS
      if (!gtk_widget_get_visible (w) || GTK_IS_TEAROFF_MENU_ITEM (w))
        continue;
      G_GNUC_END_IGNORE_DEPRECATIONS
      if (GTK_IS_SEPARATOR_MENU_ITEM (w))
        {
          r = row_new (set, ROW_LINE, NULL, NULL, NULL);
          g_ptr_array_add (rows, r);
          continue;
        }
      watch (find_label (gtk_bin_get_child (GTK_BIN (w))));
      disabled = off || !gtk_widget_is_sensitive (w);
      submenu = gtk_menu_item_get_submenu (GTK_MENU_ITEM (w));
      if (submenu && depth < MAX_NEST)
        {
          watch (submenu);
          if (depth == 0)
            {
              r = row_new (set, ROW_SUB, w, item_words (w), path);
              r->disabled = disabled;
              r->sub = g_ptr_array_new ();
              collect (set, submenu, r->sub, r->path, 0, depth + 1, disabled, about);
              tidy (r->sub);
              if (!r->sub->len)
                {
                  r->kind = ROW_ITEM;   /* an empty submenu: its item, disabled */
                  r->disabled = TRUE;
                }
              r->indent = indent;
              g_ptr_array_add (rows, r);
            }
          else
            {
              r = row_new (set, ROW_HEAD, NULL, item_words (w), path);
              r->indent = indent;
              g_ptr_array_add (rows, r);
              collect (set, submenu, rows, r->path, indent + 1, depth + 1, disabled, about);
            }
          continue;
        }
      r = row_new (set, ROW_ITEM, w, item_words (w), path);
      r->indent = indent;
      r->disabled = disabled || submenu != NULL;
      r->key = item_key (w);
      r->checked = GTK_IS_CHECK_MENU_ITEM (w) && gtk_check_menu_item_get_active (GTK_CHECK_MENU_ITEM (w));
      if (about && !*about && !submenu && is_about (w, r->words))
        *about = r;
      g_ptr_array_add (rows, r);
    }
  g_list_free (kids);
}

/* ---- the trees ---- */

static gint
tree_add (Tree        *t,
          gint         parent,
          guint        type,
          guint        state,
          const gchar *text,
          glong        spec,
          gint         x,
          gint         y,
          gint         w,
          gint         h)
{
  OBJECT *o;
  gint i;

  if (t->n == t->size)
    {
      t->size = t->size ? t->size * 2 : 64;
      t->o = g_renew (OBJECT, t->o, t->size);
    }
  i = t->n++;
  o = &t->o[i];
  memset (o, 0, sizeof (*o));
  o->ob_next = o->ob_head = o->ob_tail = -1;
  o->ob_type = (unsigned short) type;
  o->ob_flags = 0;
  o->ob_state = (unsigned short) state;
  if (text)
    o->ob_spec.free_string = (char *) text;
  else
    o->ob_spec.index = spec;
  o->ob_x = (short) x;
  o->ob_y = (short) y;
  o->ob_width = (short) w;
  o->ob_height = (short) h;
  if (parent >= 0)
    {
      o->ob_next = (short) parent;
      if (t->o[parent].ob_tail >= 0)
        t->o[t->o[parent].ob_tail].ob_next = (short) i;
      else
        t->o[parent].ob_head = (short) i;
      t->o[parent].ob_tail = (short) i;
    }
  return i;
}

static void
tree_done (Tree *t)
{
  if (t->n)
    t->o[t->n - 1].ob_flags |= OF_LASTOB;
}

static const gchar *
set_text (MenuSet *set,
          gchar   *s)      /* taken */
{
  g_ptr_array_add (set->strings, s);
  return s;
}

static void
map_set (GPtrArray *map,
         gint       i,
         Row       *r)
{
  if ((gint) map->len <= i)
    g_ptr_array_set_size (map, i + 1);
  g_ptr_array_index (map, i) = r;
}

/* rows as a drop-down box under parent at (x, y), in columns of max_rows at most; srv: a bar's, where GEM.PRG marks
 * the items itself (*srv_total the bar's marked so far) */
static gint
layout_rows (MenuSet   *set,
             Tree      *t,
             GPtrArray *map,
             gint       parent,
             GPtrArray *rows,
             gint       x,
             gint       y,
             gint       sw,
             gint       max_rows,
             gboolean   srv,
             gint      *srv_total,
             gint      *box_w_out)
{
  gint n = rows->len, ncols, per, c, i, box, box_w = 0, bx, e = 0, g0 = srv_total ? *srv_total : 0;
  gchar **words = g_new0 (gchar *, n + 1), **text = g_new0 (gchar *, n + 1);
  gint *colw, *colx;

  if (max_rows < 4)
    max_rows = 4;
  ncols = n ? (n + max_rows - 1) / max_rows : 1;
  per = n ? (n + ncols - 1) / ncols : 0;
  colw = g_new0 (gint, ncols);
  colx = g_new0 (gint, ncols);

  for (i = 0; i < n; i++)
    {
      Row *r = g_ptr_array_index (rows, i);
      GString *g = g_string_new (NULL);
      gint k;

      if (r->kind == ROW_LINE)
        {
          g_string_free (g, TRUE);
          continue;
        }
      for (k = 0; k < r->indent; k++)
        g_string_append (g, nbsp2);
      /* never empty, never a blank or a dash first: GEM.PRG would take it for a line */
      if (!r->words[0] || r->words[0] == '-' || r->words[0] == ' ')
        g_string_prepend (g, "\xc2\xa0");
      g_string_append (g, r->words);
      words[i] = g_string_free (g, FALSE);
    }

  for (c = 0; c < ncols; c++)
    {
      gint maxw = 0, maxk = 0, kx, cw, last = MIN (n, (c + 1) * per);
      gboolean arrow = FALSE;

      for (i = c * per; i < last; i++)
        {
          Row *r = g_ptr_array_index (rows, i);

          if (!words[i])
            continue;
          maxw = MAX (maxw, text_w (words[i]));
          if (r->key)
            maxk = MAX (maxk, text_w (r->key));
          if (r->kind == ROW_SUB)
            arrow = TRUE;
        }
      kx = MIN (WORDS_X + maxw + KEY_GAP, 999);
      cw = maxk ? kx + maxk + 10 : WORDS_X + maxw + 10;
      for (i = c * per; i < last; i++)
        {
          Row *r = g_ptr_array_index (rows, i);

          if (!words[i])
            continue;
          text[i] = r->key ? g_strdup_printf ("%s\t%03d%s", words[i], kx, r->key) : g_strdup (words[i]);
          cw = MAX (cw, WORDS_X + text_w (text[i]) + 10);     /* GEM.PRG widens a box to fit so */
        }
      if (arrow)
        cw += ARROW_W;
      colw[c] = MAX (cw, ncols == 1 ? MIN_COL_W : 60);
      colx[c] = box_w;
      box_w += colw[c];
    }

  bx = x;
  if (bx + box_w > sw)
    bx = MAX (0, sw - box_w);
  box = tree_add (t, parent, G_BOX, 0, NULL, 0xFF1100L, bx, y, box_w, per * IH);

  for (i = 0; i < n; i++)
    {
      Row *r = g_ptr_array_index (rows, i);
      gint col = per ? i / per : 0, o;
      guint state = 0;
      const gchar *s;

      if (r->kind == ROW_LINE)
        {
          s = line_text;
          state = OS_DISABLED;
        }
      else
        {
          gboolean marked = srv && e < SRV_BOX && g0 + e < SRV_TEXTS;   /* GEM.PRG puts the \x01 there */

          e++;
          s = set_text (set, marked ? g_strdup (text[i]) : g_strconcat ("\x01", text[i], NULL));
          if (r->disabled || r->kind == ROW_HEAD)
            state |= OS_DISABLED;
          if (r->checked)
            state |= OS_CHECKED;
        }
      o = tree_add (t, box, G_STRING, state, s, 0, colx[col], (i % MAX (per, 1)) * IH, colw[col], IH);
      map_set (map, o, r);
    }
  if (srv_total)
    *srv_total = MIN (SRV_TEXTS, g0 + MIN (e, SRV_BOX));
  if (box_w_out)
    *box_w_out = box_w;
  for (i = 0; i < n; i++)               /* (a line's are NULL) */
    {
      g_free (words[i]);
      g_free (text[i]);
    }
  g_free (words);
  g_free (text);
  g_free (colw);
  g_free (colx);
  return box;
}

/* objects and text GEM.PRG's copy will need */
static void
cost (GPtrArray *titles,
      gint      *objs,
      gint      *bytes)
{
  guint t, i, j;

  *objs = 4;
  *bytes = 0;
  for (t = 0; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);

      *objs += 2 + tr->sub->len;
      *bytes += strlen (tr->words) + 4;
      for (i = 0; i < tr->sub->len; i++)
        {
          Row *r = g_ptr_array_index (tr->sub, i);

          *bytes += strlen (r->words) + 4 * r->indent + (r->key ? strlen (r->key) + 5 : 0) + 4;
          if (r->kind != ROW_SUB)
            continue;
          *objs += 1 + r->sub->len;
          for (j = 0; j < r->sub->len; j++)
            {
              Row *s = g_ptr_array_index (r->sub, j);

              *bytes += strlen (s->words) + 4 * s->indent + (s->key ? strlen (s->key) + 5 : 0) + 4;
            }
        }
    }
}

/* the longest list cut to half (at least 8), "..." at its end */
static gboolean
cut_longest (MenuSet   *set,
             GPtrArray *titles)
{
  GPtrArray *longest = NULL;
  guint t, i, keep;

  for (t = 0; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);

      if (!longest || tr->sub->len > longest->len)
        longest = tr->sub;
      for (i = 0; i < tr->sub->len; i++)
        {
          Row *r = g_ptr_array_index (tr->sub, i);

          if (r->kind == ROW_SUB && r->sub->len > longest->len)
            longest = r->sub;
        }
    }
  if (!longest || longest->len <= 9)
    return FALSE;
  keep = MAX (8, longest->len / 2);
  g_ptr_array_set_size (longest, keep - 1);
  g_ptr_array_add (longest, row_new (set, ROW_HEAD, NULL, g_strdup ("..."), NULL));
  return TRUE;
}

static void
free_set (MenuSet *set)
{
  gint k;

  if (!set)
    return;
  g_free (set->bar.o);
  if (set->map)
    g_ptr_array_unref (set->map);
  for (k = 0; k < set->nsub; k++)
    {
      g_free (set->sub[k].tree.o);
      if (set->sub[k].map)
        g_ptr_array_unref (set->sub[k].map);
    }
  g_ptr_array_unref (set->rows);
  g_ptr_array_unref (set->strings);
  g_free (set);
}

/* the trees of menubar's menus */
static MenuSet *
build_set (GtkWidget *menubar)
{
  MenuSet *set = g_new0 (MenuSet, 1);
  GPtrArray *titles = g_ptr_array_new ();
  GList *kids, *l;
  Row *about = NULL, *desk, *r;
  const gchar *name = app_name ();
  gchar *bname;
  short dx = 0, dy = 0, dw = 0, dh = 0, px, py;
  gint sw, sh, x, objs, bytes, srv_total = 0, root, barbox, active, screen, nsub = 0;
  gint *tobj, *tx;
  guint t, i;

  set->rows = g_ptr_array_new_with_free_func (row_free);
  set->strings = g_ptr_array_new_with_free_func (g_free);
  set->map = g_ptr_array_new ();

  /* the program's name, then the bar's titles */
  desk = row_new (set, ROW_SUB, NULL, g_strdup (name), NULL);
  desk->sub = g_ptr_array_new ();
  g_ptr_array_add (titles, desk);
  kids = gtk_container_get_children (GTK_CONTAINER (menubar));
  for (l = kids; l; l = l->next)
    {
      GtkWidget *w = l->data, *submenu;
      Row *tr;

      if (!GTK_IS_MENU_ITEM (w))
        continue;
      watch (w);
      if (!gtk_widget_get_visible (w) || GTK_IS_SEPARATOR_MENU_ITEM (w))
        continue;
      watch (find_label (gtk_bin_get_child (GTK_BIN (w))));
      tr = row_new (set, ROW_SUB, w, item_words (w), NULL);
      tr->disabled = !gtk_widget_is_sensitive (w);
      tr->sub = g_ptr_array_new ();
      submenu = gtk_menu_item_get_submenu (GTK_MENU_ITEM (w));
      if (submenu)
        {
          watch (submenu);
          collect (set, submenu, tr->sub, tr->words, 0, 0, tr->disabled, &about);
        }
      else                              /* an item of the bar itself: a drop-down of its own */
        {
          r = row_new (set, ROW_ITEM, w, g_strdup (tr->words), tr->words);
          r->disabled = tr->disabled;
          r->key = item_key (w);
          g_ptr_array_add (tr->sub, r);
        }
      tidy (tr->sub);
      if (tr->sub->len)
        g_ptr_array_add (titles, tr);
    }
  g_list_free (kids);

  /* the name's drop-down: the program's About */
  r = row_new (set, about ? ROW_ITEM : ROW_HEAD, about ? about->item : NULL,
               g_strdup_printf ("About %s...", name), name);
  r->disabled = about ? about->disabled : TRUE;
  g_ptr_array_add (desk->sub, r);

  /* GEM submenus for the first 32; the others, and every deeper one, in place */
  for (t = 1; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);
      GPtrArray *out = g_ptr_array_new ();

      for (i = 0; i < tr->sub->len; i++)
        {
          r = g_ptr_array_index (tr->sub, i);
          if (r->kind == ROW_SUB && nsub >= MAX_SUBS)
            {
              Row *head = row_new (set, ROW_HEAD, NULL, g_strdup (r->words), tr->words);
              guint j;

              head->indent = r->indent;
              g_ptr_array_add (out, head);
              for (j = 0; j < r->sub->len; j++)
                {
                  Row *s = g_ptr_array_index (r->sub, j);

                  s->indent += r->indent + 1;
                  g_ptr_array_add (out, s);
                }
              continue;
            }
          if (r->kind == ROW_SUB)
            nsub++;
          g_ptr_array_add (out, r);
        }
      g_ptr_array_unref (tr->sub);
      tr->sub = out;
    }
  for (;;)
    {
      cost (titles, &objs, &bytes);
      if ((objs <= MAX_OBJS && bytes <= MAX_TEXT) || !cut_longest (set, titles))
        break;
    }

  /* the bar */
  wind_get (0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
  sw = dx + dw > 0 ? dx + dw : 640;
  sh = dy + dh > 0 ? dy + dh : 480;
  tobj = g_new0 (gint, titles->len);
  tx = g_new0 (gint, titles->len);
  root = tree_add (&set->bar, -1, G_IBOX, 0, NULL, 0, 0, 0, sw, sh);
  barbox = tree_add (&set->bar, root, G_BOX, 0, NULL, 0x1100L, 0, 0, sw, BAR_H);
  active = tree_add (&set->bar, barbox, G_IBOX, 0, NULL, 0, 0, 0, sw, BAR_H);
  x = DESK_X;
  for (t = 0; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);
      const gchar *s;
      gint w;

      if (t == 0)
        {
          bname = bar_name (name);      /* GEM.PRG's own words and width for the name (menu.c desk_menu) */
          w = text_w (bname + 1) + (gint) strlen (bname) + 2;
          s = set_text (set, bname);
        }
      else
        {
          s = set_text (set, g_strdup_printf (" %s ", tr->words));
          w = text_w (s) + 2;
        }
      tobj[t] = tree_add (&set->bar, active, G_TITLE, tr->disabled ? OS_DISABLED : 0, s, 0, x, TITLE_Y, w, TITLE_H);
      map_set (set->map, tobj[t], tr);
      tx[t] = x;
      x += w;
    }
  screen = tree_add (&set->bar, root, G_IBOX, 0, NULL, 0, 0, BAR_H, sw, sh - BAR_H);
  for (t = 0; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);

      layout_rows (set, &set->bar, set->map, screen, tr->sub, tx[t], DROP_Y - BAR_H, sw, (sh - DROP_Y - 2) / IH,
                   TRUE, &srv_total, NULL);
    }
  tree_done (&set->bar);
  g_ptr_array_set_size (set->map, set->bar.n);

  /* the submenus, each a tree of its own: where GEM.PRG opens it, to its item's right */
  for (i = 0; i < (guint) set->bar.n && set->nsub < MAX_SUBS; i++)
    {
      Row *rr = g_ptr_array_index (set->map, i);
      Sub *sub;
      gint bw = 0;

      if (!rr || rr->kind != ROW_SUB || set->bar.o[i].ob_type != G_STRING)
        continue;
      sub = &set->sub[set->nsub];
      rr->sub_index = set->nsub++;
      sub->at = (gint) i;
      sub->map = g_ptr_array_new ();
      objc_offset (set->bar.o, (short) i, &px, &py);
      layout_rows (set, &sub->tree, sub->map, -1, rr->sub, 0, 0, sw, (sh - py - 2) / IH, FALSE, NULL, &bw);
      tree_done (&sub->tree);
      g_ptr_array_set_size (sub->map, sub->tree.n);
      sub->x = px + set->bar.o[i].ob_width;
      if (sub->x + bw > sw)
        sub->x = MAX (0, sw - bw);
      sub->y = py;
    }
  g_free (tobj);
  g_free (tx);
  for (t = 0; t < titles->len; t++)
    {
      Row *tr = g_ptr_array_index (titles, t);

      for (i = 0; i < tr->sub->len; i++)
        {
          r = g_ptr_array_index (tr->sub, i);
          if (r->kind == ROW_SUB && r->sub_index < 0)
            r->kind = ROW_ITEM;         /* (none: more than 32) */
        }
    }
  g_ptr_array_unref (titles);
  return set;
}

/* ---- giving GEM the trees ---- */

static gboolean
same_tree (const Tree *a,
           const Tree *b)
{
  gint i;

  if (a->n != b->n)
    return FALSE;
  for (i = 0; i < a->n; i++)
    {
      const OBJECT *p = &a->o[i], *q = &b->o[i];
      guint ty = p->ob_type & 0xFF;

      if (p->ob_type != q->ob_type || (p->ob_flags & ~OF_SUBMENU) != (q->ob_flags & ~OF_SUBMENU) ||
          p->ob_next != q->ob_next || p->ob_head != q->ob_head || p->ob_tail != q->ob_tail ||
          p->ob_x != q->ob_x || p->ob_y != q->ob_y || p->ob_width != q->ob_width || p->ob_height != q->ob_height)
        return FALSE;
      if (ty == G_STRING || ty == G_TITLE)
        {
          if (g_strcmp0 (p->ob_spec.free_string, q->ob_spec.free_string))
            return FALSE;
        }
      else if (p->ob_spec.index != q->ob_spec.index)
        return FALSE;
    }
  return TRUE;
}

static gboolean
same_set (const MenuSet *a,
          const MenuSet *b)
{
  gint k;

  if (!same_tree (&a->bar, &b->bar) || a->nsub != b->nsub)
    return FALSE;
  for (k = 0; k < a->nsub; k++)
    if (a->sub[k].at != b->sub[k].at || !same_tree (&a->sub[k].tree, &b->sub[k].tree))
      return FALSE;
  return TRUE;
}

/* b's states into a's tree -- a title's selection (GEM.PRG's, until menu_tnormal) kept; TRUE if any changed */
static gboolean
copy_states (Tree       *a,
             const Tree *b)
{
  gboolean changed = FALSE;
  gint i;

  for (i = 0; i < a->n; i++)
    {
      unsigned short s = b->o[i].ob_state;

      if ((a->o[i].ob_type & 0xFF) == G_TITLE)
        s = (unsigned short) ((s & ~OS_SELECTED) | (a->o[i].ob_state & OS_SELECTED));
      if (s != a->o[i].ob_state)
        {
          a->o[i].ob_state = s;
          changed = TRUE;
        }
    }
  return changed;
}

static void
attach_all (MenuSet *set)
{
  gint k;

  for (k = 0; k < set->nsub; k++)
    {
      MENU m;

      memset (&m, 0, sizeof (m));
      m.mn_tree = set->sub[k].tree.o;
      m.mn_menu = 0;
      m.mn_item = set->sub[k].tree.n > 1 ? 1 : 0;
      menu_attach (ME_ATTACH, set->bar.o, (short) set->sub[k].at, &m);
    }
}

static void
detach_all (MenuSet *set)
{
  gint k;

  for (k = set->nsub - 1; k >= 0; k--)
    menu_attach (ME_REMOVE, set->bar.o, (short) set->sub[k].at, NULL);
}

static void
say (const gchar *what,
     const gchar *words,
     gint         x,
     gint         y)
{
  printf ("GTKGEM: %s %s at %d,%d\n", what, words, x, y);
  fflush (stdout);              /* a program's stdout in a file is not flushed by line */
}

/* where GEM shows each title and item: their middles */
static void
trace_set (MenuSet *set)
{
  gint i, k;
  short x, y;

  for (i = 0; i < set->bar.n; i++)
    {
      Row *r = g_ptr_array_index (set->map, i);
      OBJECT *o = &set->bar.o[i];

      if (!r || r->kind == ROW_LINE)
        continue;
      objc_offset (set->bar.o, (short) i, &x, &y);
      if ((o->ob_type & 0xFF) == G_TITLE)
        say ("menu", r->path, x + o->ob_width / 2, y + o->ob_height / 2);
      else
        say ("item", r->path, x + o->ob_width / 2, y + o->ob_height / 2);
    }
  for (k = 0; k < set->nsub; k++)
    {
      Sub *s = &set->sub[k];

      for (i = 1; i < s->tree.n; i++)
        {
          Row *r = g_ptr_array_index (s->map, i);
          OBJECT *o = &s->tree.o[i];

          if (!r || r->kind == ROW_LINE)
            continue;
          say ("item", r->path, s->x + o->ob_x + o->ob_width / 2, s->y + o->ob_y + o->ob_height / 2);
        }
    }
  fflush (stdout);
}

/* set to GEM.PRG: only the states if the trees are the same, else the new trees */
static void
install (MenuSet *set)
{
  if (shown && same_set (shown, set))
    {
      gboolean changed = copy_states (&shown->bar, &set->bar);
      GPtrArray *swap;
      gint k;

      for (k = 0; k < shown->nsub; k++)
        {
          changed |= copy_states (&shown->sub[k].tree, &set->sub[k].tree);
          swap = shown->sub[k].map, shown->sub[k].map = set->sub[k].map, set->sub[k].map = swap;
        }
      /* the new rows (the same words, maybe other GtkMenuItems) for the trees GEM.PRG has */
      swap = shown->map, shown->map = set->map, set->map = swap;
      swap = shown->rows, shown->rows = set->rows, set->rows = swap;
      free_set (set);
      if (changed)
        menu_bar (shown->bar.o, MENU_CHANGED);
      return;
    }
  if (!shown)
    {
      ot_menu_title (app_name ());
      attach_all (set);
      menu_bar (set->bar.o, MENU_SHOW);
      want_show = FALSE;
    }
  else
    {
      /* the new bar without submenus, the old ones detached, the new ones attached to a copy given last: the
       * AES's submenus then in the order attached, which MN_SELECTED's box is counted by */
      OBJECT *interim = g_new (OBJECT, set->bar.n);

      memcpy (interim, set->bar.o, set->bar.n * sizeof (OBJECT));
      menu_bar (interim, MENU_CHANGED);
      detach_all (shown);
      attach_all (set);
      menu_bar (set->bar.o, MENU_CHANGED);
      g_free (interim);
      free_set (shown);
    }
  shown = set;
  if (trace)
    trace_set (set);
}

static void
take_away (void)
{
  if (!shown)
    return;
  menu_bar (shown->bar.o, MENU_HIDE);
  detach_all (shown);
  free_set (shown);
  shown = NULL;
}

static gboolean
sync_cb (gpointer data)
{
  GtkWidget *bar;

  sync_id = 0;
  bar = current ? g_object_get_data (G_OBJECT (current), "gtkgem-bar") : NULL;
  if (!bar)
    {
      take_away ();
      return G_SOURCE_REMOVE;
    }
  install (build_set (bar));
  if (want_show && shown)
    {
      want_show = FALSE;
      if (menu_bar (NULL, MENU_INQUIRE) != gl_apid)
        menu_bar (shown->bar.o, MENU_SHOW);       /* another program's was shown: the program's again */
    }
  return G_SOURCE_REMOVE;
}

static void
schedule_sync (void)
{
  if (!sync_id)
    sync_id = g_timeout_add_full (G_PRIORITY_DEFAULT_IDLE, SYNC_MS, sync_cb, NULL, NULL);
}

/* ---- MN_SELECTED ---- */

static Row *
row_for (MenuSet *set,
         gint     item,
         gint     box)
{
  gint first, k;

  if (box >= 0 && box < set->bar.n)
    return item > 0 && item < set->bar.n ? g_ptr_array_index (set->map, item) : NULL;
  first = set->bar.n;                   /* GEM.PRG's copy: the bar, then the submenus' trees as attached */
  for (k = 0; k < set->nsub; k++)
    {
      gint n = set->sub[k].tree.n;

      if (box >= first && box < first + n)
        return item > 0 && item < n ? g_ptr_array_index (set->sub[k].map, item) : NULL;
      first += n;
    }
  return NULL;
}

static gboolean
chosen_cb (gpointer data)
{
  GList *list = chosen_q.head, *l;

  chosen_id = 0;
  chosen_q.head = chosen_q.tail = NULL;
  chosen_q.length = 0;
  for (l = list; l; l = l->next)
    {
      Chosen *c = l->data;

      if (shown && c->title > 0 && c->title < shown->bar.n && (shown->bar.o[c->title].ob_type & 0xFF) == G_TITLE)
        menu_tnormal (shown->bar.o, (short) c->title, 1);
      if (trace)
        {
          printf ("GTKGEM: activated %s\n", c->words ? c->words : "(nothing)");
          fflush (stdout);
        }
      if (c->item && GTK_IS_MENU_ITEM (c->item) && !gtk_widget_in_destruction (c->item) &&
          gtk_widget_is_sensitive (c->item))
        gtk_menu_item_activate (GTK_MENU_ITEM (c->item));       /* (it may run a dialog: the title is back first) */
    }
  for (l = list; l; l = l->next)
    {
      Chosen *c = l->data;

      if (c->item)
        g_object_unref (c->item);
      g_free (c->words);
      g_free (c);
    }
  g_list_free (list);
  return G_SOURCE_REMOVE;
}

/* GDK's hook, from its poll of the AES: the item looked up now, in the trees GEM.PRG has, activated later */
static void
menu_chosen (gint title,
             gint item,
             gint box)
{
  Row *r = shown ? row_for (shown, item, box) : NULL;
  Chosen *c = g_new0 (Chosen, 1);

  c->title = title;
  if (r && r->kind != ROW_LINE && r->kind != ROW_HEAD)
    {
      c->item = r->item ? g_object_ref (r->item) : NULL;
      c->words = g_strdup (r->words);
    }
  g_queue_push_tail (&chosen_q, c);
  if (!chosen_id)
    chosen_id = g_idle_add_full (G_PRIORITY_HIGH_IDLE, chosen_cb, NULL, NULL);
}

/* ---- the windows and their bars ---- */

static void
make_current (GtkWidget *window)
{
  windows = g_list_remove (windows, window);
  windows = g_list_prepend (windows, window);
  current = window;
  want_show = TRUE;
  schedule_sync ();
}

static void
window_active (GObject    *object,
               GParamSpec *pspec,
               gpointer    data)
{
  GtkWidget *window = GTK_WIDGET (object);

  if (gtk_window_is_active (GTK_WINDOW (window)) && g_object_get_data (object, "gtkgem-bar"))
    make_current (window);
}

static void
forget_window (GtkWidget *window)
{
  if (!g_list_find (windows, window))
    return;
  windows = g_list_remove (windows, window);
  g_object_set_data (G_OBJECT (window), "gtkgem-bar", NULL);
  if (current == window)
    {
      current = windows ? windows->data : NULL;
      want_show = current != NULL;
      schedule_sync ();
    }
}

static void
window_destroyed (GtkWidget *window,
                  gpointer   data)
{
  forget_window (window);
}

static void
bar_destroyed (GtkWidget *bar,
               gpointer   data)
{
  GtkWidget *window = g_object_get_data (G_OBJECT (bar), "gtkgem-window");

  if (window && g_object_get_data (G_OBJECT (window), "gtkgem-bar") == bar)
    forget_window (window);
}

/* shown again by the program: hidden again, GEM has it */
static void
bar_visible (GObject    *object,
             GParamSpec *pspec,
             gpointer    data)
{
  GtkWidget *bar = GTK_WIDGET (object);

  if (gtk_widget_get_visible (bar) && g_object_get_data (object, "gtkgem-window"))
    gtk_widget_hide (bar);
}

/* GTK asks the bar whether its items' accelerators may act: it must be drawable, which a hidden bar is not */
static gboolean
bar_can_activate_accel (GtkWidget *bar,
                        guint      signal_id,
                        gpointer   data)
{
  GtkWidget *top = gtk_widget_get_toplevel (bar);

  return gtk_widget_is_sensitive (bar) && GTK_IS_WINDOW (top) && gtk_widget_get_mapped (top);
}

static void
adopt (GtkWidget *bar)
{
  GtkWidget *window = gtk_widget_get_toplevel (bar);

  if (gtk_widget_in_destruction (bar) || g_object_get_data (G_OBJECT (bar), "gtkgem-window") ||
      !GTK_IS_WINDOW (window) || !gtk_widget_is_toplevel (window) ||
      gtk_window_get_window_type (GTK_WINDOW (window)) != GTK_WINDOW_TOPLEVEL ||
      g_object_get_data (G_OBJECT (window), "gtkgem-bar"))
    return;                             /* one bar a window, in a toplevel window */
  g_object_set_data (G_OBJECT (bar), "gtkgem-window", window);
  g_object_set_data (G_OBJECT (window), "gtkgem-bar", bar);
  gtk_widget_set_no_show_all (bar, TRUE);
  {
    /* the window gives the bar's height back (NetBSD edition, N8b): a program that sized its window to its content
     * and its bar (NAppGUI) would otherwise keep the bar's room, empty, under its content */
    gint bh = gtk_widget_get_mapped (bar) ? gtk_widget_get_allocated_height (bar) : 0;
    gint w = 0, h = 0;

    gtk_widget_hide (bar);
    if (bh > 1 && gtk_widget_get_mapped (window))
      {
        gtk_window_get_size (GTK_WINDOW (window), &w, &h);
        if (h > bh)
          gtk_window_resize (GTK_WINDOW (window), w, h - bh);
      }
  }
  g_signal_connect (bar, "notify::visible", G_CALLBACK (bar_visible), NULL);
  g_signal_connect (bar, "can-activate-accel", G_CALLBACK (bar_can_activate_accel), NULL);
  g_signal_connect (bar, "destroy", G_CALLBACK (bar_destroyed), NULL);
  if (!g_object_get_data (G_OBJECT (window), "gtkgem-window-watched"))
    {
      g_object_set_data (G_OBJECT (window), "gtkgem-window-watched", GINT_TO_POINTER (1));
      g_signal_connect (window, "notify::is-active", G_CALLBACK (window_active), NULL);
      g_signal_connect (window, "destroy", G_CALLBACK (window_destroyed), NULL);
    }
  watch (bar);
  windows = g_list_append (windows, window);
  if (!current || gtk_window_is_active (GTK_WINDOW (window)))
    make_current (window);
  else
    schedule_sync ();
}

static gboolean
adopt_cb (gpointer data)
{
  GSList *list = pending_bars, *l;

  adopt_id = 0;
  pending_bars = NULL;
  for (l = list; l; l = l->next)
    {
      adopt (l->data);
      g_object_unref (l->data);
    }
  g_slist_free (list);
  return G_SOURCE_REMOVE;
}

/* every widget's map: a GtkMenuBar shown, adopted soon -- not within its own map */
static gboolean
map_hook (GSignalInvocationHint *hint,
          guint                  n_values,
          const GValue          *values,
          gpointer               data)
{
  GObject *object = n_values ? g_value_get_object (&values[0]) : NULL;

  if (object && GTK_IS_MENU_BAR (object) && !g_object_get_data (object, "gtkgem-window") &&
      !g_slist_find (pending_bars, object))
    {
      pending_bars = g_slist_prepend (pending_bars, g_object_ref (object));
      if (!adopt_id)
        adopt_id = g_idle_add_full (G_PRIORITY_HIGH_IDLE, adopt_cb, NULL, NULL);
    }
  return TRUE;
}

void
_gtk_gemx_menu_init (void)
{
  trace = g_getenv ("GTK_GEMX_MENU_TRACE") != NULL;
  g_type_class_unref (g_type_class_ref (GTK_TYPE_WIDGET));
  g_signal_add_emission_hook (g_signal_lookup ("map", GTK_TYPE_WIDGET), 0, map_hook, NULL, NULL);
  _gdk_gemx_set_menu_hook (menu_chosen);
}
