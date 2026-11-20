/* gdkkeys-gemx.c -- GemX's keys: the AES's key codes as GDK's keyvals,
 * and the GdkKeymap that goes with them.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  The AES gives a key as its ST scan code (high byte) and
 * its character (low byte) in the keyboard layout's Atari character set,
 * and (N7j) the character as Unicode beside it, which is what GDK takes:
 * a byte past 0x7F is that set's (ATARICP's: ST, KM, L2, RU, GR or TR,
 * ST by default), codepages.h giving its Unicode.  The scan code is the
 * key's hardware keycode, made the key's own where GEM changed it (the
 * ST's Control+Home and Control+arrows, Shift+F1..F10 as F11..F20, Alt
 * with the top row): GDK's keyval is the key's, its state says the rest.
 *
 * A key's keyval is, in order: the named key its scan code is (Escape,
 * BackSpace, Tab, Return, the keypad, Delete, Insert, Home, the arrows,
 * F1..F10, Help; GEM's Undo the PC's End ...); its character, if it has a printable one
 * (gdk_unicode_to_keyval); with Control and a code 1..26, that letter;
 * else what the keymap has for the key.  GEM says no more than that about
 * the layout, so the keymap starts as a US keyboard's (the ST's scan
 * codes are the PC's) and learns each key's character, unshifted and
 * shifted, as it is typed -- what GTK's accelerators and key bindings
 * need to find a keyval's key and the other way round.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkkeysprivate.h"
#include "gdkkeysyms.h"

#include <stdlib.h>
#include <string.h>

#include <aes.h>
#include "codepages.h"                  /* the Atari character sets */

#define KS_SHIFT    0x0003              /* evnt_multi's shift state */
#define KS_CTRL     0x0004
#define KS_ALT      0x0008
#define KS_CAPS     0x0010

typedef struct _GdkGemxKeymap      GdkGemxKeymap;
typedef struct _GdkGemxKeymapClass GdkGemxKeymapClass;

#define GDK_TYPE_GEMX_KEYMAP  (gdk_gemx_keymap_get_type ())
#define GDK_GEMX_KEYMAP(o)    (G_TYPE_CHECK_INSTANCE_CAST ((o), GDK_TYPE_GEMX_KEYMAP, GdkGemxKeymap))

static GType gdk_gemx_keymap_get_type (void);

struct _GdkGemxKeymap
{
  GdkKeymap parent_instance;
  guint keys[256][2];                   /* each scan code's keyval, unshifted and shifted */
};

struct _GdkGemxKeymapClass
{
  GdkKeymapClass keymap_class;
};

G_DEFINE_TYPE (GdkGemxKeymap, gdk_gemx_keymap, GDK_TYPE_KEYMAP)

/* the keys that are named, not characters: the same shifted or not */
static const struct { guchar scan; guint keyval; } named[] = {
  { 0x01, GDK_KEY_Escape }, { 0x0E, GDK_KEY_BackSpace }, { 0x0F, GDK_KEY_Tab }, { 0x1C, GDK_KEY_Return },
  { 0x72, GDK_KEY_KP_Enter }, { 0x53, GDK_KEY_Delete }, { 0x52, GDK_KEY_Insert }, { 0x47, GDK_KEY_Home },
  { 0x4F, GDK_KEY_End }, { 0x49, GDK_KEY_Page_Up }, { 0x51, GDK_KEY_Page_Down }, { 0x48, GDK_KEY_Up },
  { 0x50, GDK_KEY_Down }, { 0x4B, GDK_KEY_Left }, { 0x4D, GDK_KEY_Right }, { 0x62, GDK_KEY_Help },
  /* GEM's Undo (0x61) is the PC's End key, as the bare-metal edition maps it: End for GTK */
  { 0x61, GDK_KEY_End }, { 0x3B, GDK_KEY_F1 }, { 0x3C, GDK_KEY_F2 }, { 0x3D, GDK_KEY_F3 },
  { 0x3E, GDK_KEY_F4 }, { 0x3F, GDK_KEY_F5 }, { 0x40, GDK_KEY_F6 }, { 0x41, GDK_KEY_F7 },
  { 0x42, GDK_KEY_F8 }, { 0x43, GDK_KEY_F9 }, { 0x44, GDK_KEY_F10 },
  { 0x2A, GDK_KEY_Shift_L }, { 0x36, GDK_KEY_Shift_R }, { 0x1D, GDK_KEY_Control_L }, { 0x38, GDK_KEY_Alt_L },
  { 0x3A, GDK_KEY_Caps_Lock },
  /* the ST's keypad */
  { 0x63, GDK_KEY_parenleft }, { 0x64, GDK_KEY_parenright }, { 0x65, GDK_KEY_KP_Divide },
  { 0x66, GDK_KEY_KP_Multiply }, { 0x67, GDK_KEY_KP_7 }, { 0x68, GDK_KEY_KP_8 }, { 0x69, GDK_KEY_KP_9 },
  { 0x4A, GDK_KEY_KP_Subtract }, { 0x6A, GDK_KEY_KP_4 }, { 0x6B, GDK_KEY_KP_5 }, { 0x6C, GDK_KEY_KP_6 },
  { 0x4E, GDK_KEY_KP_Add }, { 0x6D, GDK_KEY_KP_1 }, { 0x6E, GDK_KEY_KP_2 }, { 0x6F, GDK_KEY_KP_3 },
  { 0x70, GDK_KEY_KP_0 }, { 0x71, GDK_KEY_KP_Decimal },
};

/* a US keyboard's characters, unshifted then shifted, from scan code 0x02 */
static const char us_lower[] = "1234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
static const char us_upper[] = "!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";

static void
gdk_gemx_keymap_init (GdkGemxKeymap *keymap)
{
  gsize i;

  for (i = 0; i < sizeof (us_lower) - 1; i++)
    if (us_lower[i])
      {
        keymap->keys[0x02 + i][0] = gdk_unicode_to_keyval ((guchar) us_lower[i]);
        keymap->keys[0x02 + i][1] = gdk_unicode_to_keyval ((guchar) us_upper[i]);
      }
  keymap->keys[0x39][0] = keymap->keys[0x39][1] = GDK_KEY_space;
  for (i = 0; i < G_N_ELEMENTS (named); i++)
    keymap->keys[named[i].scan][0] = keymap->keys[named[i].scan][1] = named[i].keyval;
  keymap->keys[0x0F][1] = GDK_KEY_ISO_Left_Tab;
}

GdkKeymap *
_gdk_gemx_display_get_keymap (GdkDisplay *display)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  if (!gd->keymap)
    {
      gd->keymap = g_object_new (GDK_TYPE_GEMX_KEYMAP, NULL);
      gd->keymap->display = display;
    }
  return gd->keymap;
}

static gboolean
is_named (guint scan)
{
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (named); i++)
    if (named[i].scan == scan)
      return TRUE;
  return FALSE;
}

/* the key's own scan code, where GEM gave another for it */
static guint
key_of (guint scan)
{
  if (scan == 0x77)
    return 0x47;                        /* Control+Home */
  if (scan == 0x73)
    return 0x4B;                        /* Control+Left */
  if (scan == 0x74)
    return 0x4D;                        /* Control+Right */
  if (scan >= 0x54 && scan <= 0x5D)
    return scan - 0x19;                 /* Shift+F1..F10 */
  if (scan >= 0x78 && scan <= 0x83)
    return scan - 0x76;                 /* Alt and the top row */
  return scan;
}

static gsize
utf8_of (gunichar u, gchar *text, gsize size)
{
  gchar buf[8];
  gint n = g_unichar_to_utf8 (u, buf);

  if (!text || (gsize) n + 1 > size)
    return 0;
  memcpy (text, buf, n);
  text[n] = 0;
  return n;
}

guint
_gdk_gemx_keyval_for_key (GdkDisplay *display,
                            gint        key,
                            gint        kstate,
                            guint16    *keycode,
                            gchar      *text,
                            gsize       text_size)
{
  GdkGemxKeymap *keymap = GDK_GEMX_KEYMAP (_gdk_gemx_display_get_keymap (display));
  guint scan = key_of (((guint) key >> 8) & 0xFF);
  guchar c = (guchar) key;
  gunichar u = 0;
  guint keyval;
  gint level = (kstate & KS_SHIFT) ? 1 : 0;

  if (text && text_size)
    text[0] = 0;
  if (keycode)
    *keycode = (guint16) scan;

  if (scan && is_named (scan))
    {
      keyval = keymap->keys[scan][level] ? keymap->keys[scan][level] : keymap->keys[scan][0];
      u = gdk_keyval_to_unicode (keyval);
      if (u >= 0x20 && !(kstate & (KS_CTRL | KS_ALT)))
        utf8_of (u, text, text_size); /* the keypad's characters */
      return keyval;
    }

  /* N7j (D19's one keyboard path): the character the server made of the key -- its layout's, a dead key's
   * or Compose's, as Unicode (ot_key_char); a composed one outside the layout's set has no byte at all */
  u = (gunichar) ot_key_char ((short) key);
  if (u < 0x20 || u == 0x7F)
    u = 0;
  (void) c;

  if (u)
    {
      keyval = gdk_unicode_to_keyval (u);
      if (!(kstate & (KS_CTRL | KS_ALT)))
        utf8_of (u, text, text_size);
      if (scan && !(kstate & (KS_CTRL | KS_ALT | KS_CAPS)))
        keymap->keys[scan][level] = keyval;   /* learnt: the layout's character on this key */
      return keyval;
    }

  if ((kstate & KS_CTRL) && c >= 1 && c <= 26 && !(scan >= 0x02 && scan <= 0x0D))
    return (level ? 'A' : 'a') + c - 1;

  if (scan)
    return keymap->keys[scan][level] ? keymap->keys[scan][level] : keymap->keys[scan][0];
  return 0;
}

/* ---- the keymap's class ---- */

static PangoDirection
gdk_gemx_keymap_get_direction (GdkKeymap *keymap)
{
  return PANGO_DIRECTION_NEUTRAL;
}

static gboolean
gdk_gemx_keymap_have_bidi_layouts (GdkKeymap *keymap)
{
  return FALSE;
}

static gboolean
gdk_gemx_keymap_get_caps_lock_state (GdkKeymap *keymap)
{
  return keymap->display && (GDK_GEMX_DISPLAY (keymap->display)->ks & KS_CAPS) != 0;
}

static gboolean
gdk_gemx_keymap_get_lock_state (GdkKeymap *keymap)
{
  return FALSE;
}

static guint
gdk_gemx_keymap_get_modifier_state (GdkKeymap *keymap)
{
  if (!keymap->display)
    return 0;
  return _gdk_gemx_state (0, GDK_GEMX_DISPLAY (keymap->display)->ks);
}

static gboolean
gdk_gemx_keymap_get_entries_for_keyval (GdkKeymap     *keymap,
                                          guint          keyval,
                                          GdkKeymapKey **keys,
                                          gint          *n_keys)
{
  GdkGemxKeymap *km = GDK_GEMX_KEYMAP (keymap);
  GArray *a = g_array_new (FALSE, FALSE, sizeof (GdkKeymapKey));
  gint scan, level;

  for (scan = 1; scan < 256; scan++)
    for (level = 0; level < 2; level++)
      if (km->keys[scan][level] == keyval && (level == 0 || km->keys[scan][0] != keyval))
        {
          GdkKeymapKey k = { (guint) scan, 0, level };

          g_array_append_val (a, k);
        }
  gint n = (gint) a->len;

  if (n_keys)
    *n_keys = n;
  if (keys && n)
    *keys = (GdkKeymapKey *) g_array_free (a, FALSE);
  else
    {
      if (keys)
        *keys = NULL;
      g_array_free (a, TRUE);
    }
  return n > 0;
}

static gboolean
gdk_gemx_keymap_get_entries_for_keycode (GdkKeymap     *keymap,
                                           guint          hardware_keycode,
                                           GdkKeymapKey **keys,
                                           guint        **keyvals,
                                           gint          *n_entries)
{
  GdkGemxKeymap *km = GDK_GEMX_KEYMAP (keymap);
  gint n = 0, level;

  if (hardware_keycode < 256 && km->keys[hardware_keycode][0])
    n = 2;
  if (n_entries)
    *n_entries = n;
  if (keys)
    *keys = n ? g_new0 (GdkKeymapKey, n) : NULL;
  if (keyvals)
    *keyvals = n ? g_new0 (guint, n) : NULL;
  for (level = 0; level < n; level++)
    {
      if (keys)
        {
          (*keys)[level].keycode = hardware_keycode;
          (*keys)[level].level = level;
        }
      if (keyvals)
        (*keyvals)[level] = km->keys[hardware_keycode][level] ? km->keys[hardware_keycode][level]
                                                              : km->keys[hardware_keycode][0];
    }
  return n > 0;
}

static guint
gdk_gemx_keymap_lookup_key (GdkKeymap          *keymap,
                              const GdkKeymapKey *key)
{
  GdkGemxKeymap *km = GDK_GEMX_KEYMAP (keymap);

  if (key->keycode >= 256 || key->group != 0 || key->level < 0 || key->level > 1)
    return 0;
  return km->keys[key->keycode][key->level];
}

static gboolean
gdk_gemx_keymap_translate_keyboard_state (GdkKeymap       *keymap,
                                            guint            hardware_keycode,
                                            GdkModifierType  state,
                                            gint             group,
                                            guint           *keyval,
                                            gint            *effective_group,
                                            gint            *level,
                                            GdkModifierType *consumed_modifiers)
{
  GdkGemxKeymap *km = GDK_GEMX_KEYMAP (keymap);
  guint lower, upper, kv;
  gint lv;
  GdkModifierType consumed = 0;

  if (hardware_keycode >= 256 || !km->keys[hardware_keycode][0])
    return FALSE;
  lower = km->keys[hardware_keycode][0];
  upper = km->keys[hardware_keycode][1] ? km->keys[hardware_keycode][1] : lower;
  lv = (state & GDK_SHIFT_MASK) && upper != lower ? 1 : 0;
  kv = lv ? upper : lower;
  if (upper != lower)
    consumed |= GDK_SHIFT_MASK;
  if ((state & GDK_LOCK_MASK) && gdk_keyval_is_lower (kv) && gdk_keyval_to_upper (kv) != kv)
    {
      kv = gdk_keyval_to_upper (kv);
      consumed |= GDK_LOCK_MASK;
    }
  if (keyval)
    *keyval = kv;
  if (effective_group)
    *effective_group = 0;
  if (level)
    *level = lv;
  if (consumed_modifiers)
    *consumed_modifiers = consumed;
  return TRUE;
}

static void
gdk_gemx_keymap_add_virtual_modifiers (GdkKeymap       *keymap,
                                         GdkModifierType *state)
{
}

static gboolean
gdk_gemx_keymap_map_virtual_modifiers (GdkKeymap       *keymap,
                                         GdkModifierType *state)
{
  return TRUE;
}

static void
gdk_gemx_keymap_class_init (GdkGemxKeymapClass *klass)
{
  GdkKeymapClass *keymap_class = GDK_KEYMAP_CLASS (klass);

  keymap_class->get_direction = gdk_gemx_keymap_get_direction;
  keymap_class->have_bidi_layouts = gdk_gemx_keymap_have_bidi_layouts;
  keymap_class->get_caps_lock_state = gdk_gemx_keymap_get_caps_lock_state;
  keymap_class->get_num_lock_state = gdk_gemx_keymap_get_lock_state;
  keymap_class->get_scroll_lock_state = gdk_gemx_keymap_get_lock_state;
  keymap_class->get_modifier_state = gdk_gemx_keymap_get_modifier_state;
  keymap_class->get_entries_for_keyval = gdk_gemx_keymap_get_entries_for_keyval;
  keymap_class->get_entries_for_keycode = gdk_gemx_keymap_get_entries_for_keycode;
  keymap_class->lookup_key = gdk_gemx_keymap_lookup_key;
  keymap_class->translate_keyboard_state = gdk_gemx_keymap_translate_keyboard_state;
  keymap_class->add_virtual_modifiers = gdk_gemx_keymap_add_virtual_modifiers;
  keymap_class->map_virtual_modifiers = gdk_gemx_keymap_map_virtual_modifiers;
}
