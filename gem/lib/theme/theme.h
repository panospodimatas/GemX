/*
 * GemX -- the appearance theme: how the system looks, as data (G6c,
 * design.md D73).
 * SPDX-License-Identifier: MIT
 *
 * GEM-NT's theme engine, the same author's, made GemX's.  One file says
 * what every part of the screen the SYSTEM draws looks like -- GEM.PRG's
 * menu bar and window frames, the AES's objects and dialogs, AESXCL's
 * widgets, the Desktop's windows and dock -- and all of them read the
 * same file through this code, so they cannot disagree:
 *
 *   /System/GEM/share/themes/<name>.theme   a theme (the bare-metal edition: C:\GEM\THEMES)
 *   /System/GEM/share/themes/current        the machine's choice
 *   ~/.config/gemx/THEME.INF             the person's, written by the settings
 *   OT_THEME=<name or path>        a theme outright; neither is read
 *   OT_SCHEME=light|dark           and these two apply over whichever
 *   OT_ACCENT=<name or #rrggbb>    theme was chosen
 *
 * THE CHOICE is GNOME's three: which theme, LIGHT OR DARK, and which
 * ACCENT colour, as keys --
 *
 *   theme  = platinum
 *   scheme = dark
 *   accent = teal
 *
 * A scheme is a theme of its own: a theme file names its dark twin as
 * `variant.dark = NAME`.  The accent is one colour, and the
 * colours that FOLLOW it say so in the theme instead of naming a value:
 *
 *   color.selected  = accent
 *   color.fm-plate  = mix(accent, #ffffff, 0.8)    (GTK's mix: 80% white)
 *   color.dock-mark = alpha(accent, 0.5)
 *
 * The format is `key = value`, one per line, `#` comments.  EVERY KEY HAS
 * A DEFAULT, compiled in: FlatLaf Light's values, so a missing file,
 * key or value falls back to them.  The theme used when nobody chose one
 * is tos4 (gem/themes/tos4.theme; theme_choose).  Fonts are FAMILY, optional STYLE words, and POINTS at 96
 * dpi, looked up as the VDI looks up every face.  A legacy GEM program's
 * own colours are not the theme's business: what it gives the AES is
 * GEM's PAPER and INK, the selection and the buttons.
 */
#ifndef GEMX_THEME_H
#define GEMX_THEME_H

#include <stddef.h>

#define THEME_DIR       "/System/GEM/share/themes"  /* the system's themes (plan, section 5) */
#define THEME_DIR_ROM   "/System/GEM/share/themes"
#define THEME_USER_FILE ".config/gemx/THEME.INF"   /* the person's choice (D58), in $HOME */
#define THEME_DPI      96

enum theme_color {
    /* The display server. */
    TC_SCREEN,              /* behind everything                          */
    TC_SELECTION,           /* a menu's lit item, an open title, the bee  */
    TC_SELECTION_TEXT,
    TC_BAR, TC_BAR_TEXT, TC_BAR_RULE,
    TC_MENU, TC_MENU_TEXT, TC_MENU_DISABLED, TC_MENU_SEPARATOR, TC_MENU_FRAME,
    TC_SHADOW,
    TC_TITLE_ACTIVE, TC_TITLE_INACTIVE, TC_TITLE_TEXT,
    TC_WINDOW, TC_WINDOW_FRAME,
    TC_DOCK, TC_DOCK_FRAME, TC_DOCK_TILE, TC_DOCK_TILE_FOCUS, TC_DOCK_MARK,
    TC_ACCENT, TC_CLICK,
    /* The AES. */
    TC_PAPER, TC_INK,
    TC_BUTTON, TC_BUTTON_TEXT, TC_BUTTON_FRAME,
    TC_BUTTON_SELECTED, TC_BUTTON_SELECTED_TEXT,
    TC_BUTTON_DEFAULT, TC_BUTTON_DEFAULT_TEXT, TC_BUTTON_DEFAULT_FRAME,
    TC_SELECTED, TC_SELECTED_TEXT,
    TC_SCROLL_TROUGH, TC_SCROLL_BUTTON, TC_SCROLL_THUMB, TC_SCROLL_LINE,
    TC_DIALOG_FRAME,        /* a dialog panel's frame, where GEM said ink */
    TC_LIGHT, TC_DARK,      /* a bevel's lit and shaded edges (metric.bevel) */
    /* The GEM Desktop. */
    TC_DESKTOP, TC_DESKTOP_TEXT,
    TC_FM_SELECTION, TC_FM_SIDE, TC_FM_BAR, TC_FM_PLATE, TC_FM_LINE,
    TC_FM_HEAD, TC_FM_DIM,
    TC_TITLE_LINES,         /* N7i: the top window's title pinstripes; title-text's if not given */
    TC_COUNT
};

enum theme_font { TF_UI, TF_MONO, TF_COUNT };

enum theme_metric {
    TM_BAR_HEIGHT, TM_TITLE_HEIGHT, TM_MENU_ITEM_HEIGHT,
    TM_MENU_SEPARATOR_HEIGHT, TM_MENU_PADDING,
    TM_WINDOW_RADIUS, TM_MENU_RADIUS,
    /*
     * The AES's shapes.  A radius rounds a button's corners; a frame
     * width of 0 keeps GEM's own rule -- one pixel, one more for EXIT,
     * one more for DEFAULT, and a panel as thick as its resource says --
     * which is what the classic theme and every gate measuring GEM's
     * frames want, and any other width is that many pixels.
     */
    TM_BUTTON_RADIUS, TM_BUTTON_FRAME, TM_BUTTON_DEFAULT_FRAME, TM_DIALOG_FRAME,
    /*
     * GemX's (D73): BEVEL, the depth in pixels of the 3D edges TOS 4
     * drew (OF_FL3DIND, OF_FL3DACT, OF_FL3DBAK) -- 0 flat, 1 Classic's;
     * DESKTOP_PATTERN, GEM's fill pattern for the desktop's ground (0
     * solid, 4 GEM's own); TITLE_LINES, the top window's name bar lined
     * as GEM lined it (0 or 1); TROUGH_PATTERN, GEM's pattern for a
     * scroll bar's trough (0 solid, 1 GEM's dots).
     */
    TM_BEVEL, TM_DESKTOP_PATTERN, TM_TITLE_LINES, TM_TROUGH_PATTERN,
    /* BOX_STYLE: how a bevel is drawn -- 0 TOS 4's one-pixel edges, 2 TOS4's:
     * TOS 4 as TOS-X4 draws it, everything (tosbox.h; TOS4, D100).  1, FLTK's
     * gtk+ boxes, went with ClassicPlus (NetBSD edition) */
    TM_BOX_STYLE,
    /* The sizes of the AES's widgets, in pixels, 0 for a widget's own (the
     * ones a theme does not set): Classic takes Windows 2000's (ReactOS's,
     * doc/metrics-reactos.md) -- SLIDER_THUMB the knob's length across the
     * track, TAB_PAD_X a tab's text from its sides, ARROW_W a combo box's
     * arrow and an up-down's width, TREE_INDENT a tree's level, HEADER_PAD a
     * list header's space above and below its text, PROGRESS_THICK a
     * regular progress bar's thickness */
    TM_SLIDER_THUMB, TM_TAB_PAD_X, TM_ARROW_W, TM_TREE_INDENT, TM_HEADER_PAD, TM_PROGRESS_THICK,
    /* WINDOW_STYLE: BOX_STYLE's values for GEM.PRG's window parts alone (their frames, closer, fuller, sizer,
     * scroll arrows); a theme that does not say is BOX_STYLE's throughout (D93) */
    TM_WINDOW_STYLE,
    TM_COUNT
};

/* font.hinting and font.antialias: what the system says, or a choice. */
#define THEME_FONTCONFIG  (-1)
enum { THEME_HINT_NONE, THEME_HINT_SLIGHT, THEME_HINT_MEDIUM, THEME_HINT_FULL };
enum { THEME_AA_NONE, THEME_AA_GRAY, THEME_AA_SUBPIXEL };

struct theme_rgba { unsigned char r, g, b, a; };

/*
 * A colour as the theme wrote it, kept so the accent can change after
 * the file is read: a value, `accent`, mix(A, B, f) or alpha(A, f), where
 * A and B are each a value or `accent`.  One level, no references to other
 * keys: nothing can loop, and the file stays readable.
 */
enum { THEME_PAINT_VALUE, THEME_PAINT_MIX, THEME_PAINT_ALPHA };
struct theme_paint {
    unsigned char     op;           /* THEME_PAINT_                       */
    unsigned char     a_accent, b_accent;
    struct theme_rgba a, b;
    short             f;            /* mix's share of B, alpha: 0..1000   */
};

#define THEME_SCHEME_LIGHT  0
#define THEME_SCHEME_DARK   1

struct theme_font_spec {
    char family[64];
    int  weight;            /* fontconfig's scale: 80 regular, 200 bold   */
    int  italic;
    int  points;
};

struct theme {
    char name[64];
    char label[64];         /* as a person reads it: "TOS4", or ""        */
    char gtk_theme[64];     /* D18: the GTK theme it is paired with, "TOS-X4", or "" */
    int  gtk_colors;        /* D19: the colours it left to that theme's @define-color names */
    char path[256];         /* the file read, or "" for the defaults      */
    int  keys;              /* how many keys it set                       */
    int  unknown;           /* and how many it had that mean nothing      */
    struct theme_rgba      color[TC_COUNT];     /* resolved: what to draw  */
    struct theme_paint     paint[TC_COUNT];     /* as written              */
    struct theme_font_spec font[TF_COUNT];
    int                    hinting;     /* THEME_FONTCONFIG or THEME_HINT_ */
    int                    antialias;   /* THEME_FONTCONFIG or THEME_AA_   */
    int                    metric[TM_COUNT];
    int                    scheme;      /* what this theme IS: THEME_SCHEME_ */
    char                   variant[2][64];      /* its light and dark names */
    struct theme_rgba      accent;
    char                   accent_name[16];     /* "blue", or "#2190a4"    */
    char                   icons[16];   /* the Desktop's: GEM\ICONS\<icons>\, "TANGO2" (D100) */
    /* B14b: the person's colour scheme for editors and terminals (THEME.INF's `colors = night`: a NAME.colors in
     * ~/.config/gemx/colors or THEME_COLORS_DIR, or a path), "" none: the theme's own look.  Last, so a program
     * built against the struct without it keeps every other member where it was. */
    char                   colors[32];
};
#define THEME_HAS_COLORS 1          /* (AES-X's ax_colors_theme reads t->colors) */

/* The theme in force, read once, on first use.  Never NULL, and the
 * same pointer for the life of the program, reloads included. */
const struct theme *theme_get(void);

/*
 * Read the choice again, into the same struct theme_get returns: the
 * person changed it in Settings, and the display server said so
 * (WS_EV_THEME).  Colours, metrics and the scheme take effect at once;
 * FONTS are opened when a program first uses them, so a theme naming
 * another face shows it in programs started afterwards.
 */
const struct theme *theme_reload(void);

/*
 * The choice, made the way theme_get makes it, from anywhere: a theme
 * directory, the person's choice file (or NULL for none), and a theme
 * name (or /path), scheme and accent, each NULL or "" for "what the
 * choice files say".  theme_get is theme_choose(THEME_DIR,
 * ~/.config/gemx/THEME.INF, %OT_THEME%, %OT_SCHEME%, %OT_ACCENT%, ...).
 * Returns the keys the theme file set, or -1 when it
 * could not be opened (and *t is the defaults, with the accent still
 * applied).
 */
int theme_choose(const char *dir, const char *user, const char *name,
                 const char *scheme, const char *accent, struct theme *t);

/* The person's choice file: ~/.config/gemx/THEME.INF. */
const char *theme_user_file(void);

/* D19, N7i: where the GTK themes are -- <dir>/<gtk_theme>/gtk-3.0/gtk.css */
#define THEME_GTK_DIR "/System/share/themes"
const char *theme_dir(void);              /* /System/GEM/share/themes, else THEME_DIR_ROM */

/*
 * What the person CHOSE, as the choice files say it -- theme, "light" or
 * "dark", accent -- which is not always what is on the screen: dark asked
 * of a theme with no dark variant is still the choice, and comes back
 * with a theme that has one.  Missing keys are "flatlaf-light", "light" and the
 * theme's own accent ("").
 */
void theme_chosen(char *theme, char *scheme, char *accent, size_t n);

/*
 * Write the person's choice -- theme, "light" or "dark", accent -- to
 * theme_user_file(), making the folder, with WritePrivateProfileStringW.
 * 0, or -1 (GetLastError says).  It changes nothing on the screen by itself: the display server
 * is told (WS_REQ_THEME), and tells everyone.
 */
int theme_save_choice(const char *theme, const char *scheme, const char *accent);

/*
 * D19, N8d: the text font of GTK's programs, chosen in the settings beside the
 * theme -- THEME.INF's `font = Noto Sans 11`, Pango's way of naming one; "" when none was chosen.  GTK follows it
 * on AP_THEME (gtk-font-name).  The AES's own text stays its system font in its cell (D53).
 */
void theme_chosen_font(char *font, size_t n);
int theme_save_font(const char *font);

/*
 * 2026-11-11: the person's desktop colour over any theme's -- THEME.INF's `desktop = #rrggbb` and
 * `desktop-text = #rrggbb` (its labels'), Appearance's Desktop colour; none: the theme's own.  theme_desktop_from
 * reads a choice file's ("" each when it has none); theme_save_desktop writes the person's ("" both: the theme's).
 */
void theme_desktop_from(const char *path, char *bg, char *fg, size_t n);
int theme_save_desktop(const char *bg, const char *fg);
/* the person's choices over the theme t (user their THEME.INF): the desktop colour, and B14b's editor and terminal
 * font and colour scheme -- theme_choose's, and every program's look (libaes look.c) */
void theme_person_desktop(struct theme *t, const char *user);

/*
 * B14b: the editor's and terminal's font and colour scheme, chosen in Appearance -- THEME.INF's
 * `mono-font = Fira Code 10` (over the theme's font.mono: TCodeEdit's, Notepad's, the console's cells) and
 * `colors = night` (t->colors).  "" each when none was chosen.  theme_save_mono writes them, the other keys kept.
 */
void theme_chosen_mono(char *font, size_t n, char *colors, size_t cn);
int theme_save_mono(const char *font, const char *colors);

/*
 * B14b: the colour schemes, NAME.colors -- AES-X's format (its B14a), `key = value`, `#rrggbb` colours, `#`
 * comments: label, dark = yes|no, editor.ground .ink .caret .caretline .selection .margin .margin-ink,
 * syntax.comment .keyword .type .string .number .preprocessor .operator .error, term.ground .ink .cursor
 * .selection .color0 ... .color15.  A key a scheme leaves out follows the theme.  The person's own in
 * ~/.config/gemx/colors first, then the system's.  A scheme is a name or a path; "" or "theme" sets nothing.
 */
#define THEME_COLORS_DIR    "/System/GEM/share/colors"
#define THEME_COLORS_USER   ".config/gemx/colors"          /* in $HOME */
int theme_colors_list(char (*names)[32], int max);          /* their names, sorted, "theme" first */
int theme_colors_get(const char *scheme, const char *key, struct theme_rgba *out);    /* 1 if it sets key */
void theme_colors_label(const char *scheme, char *out, size_t n);   /* its label, else its name */
int theme_colors_dark(const char *scheme);                  /* 1: dark = yes */

/*
 * B14b: a scheme's colours, every one, over the theme t's look -- what an editor (Notepad) and a terminal (the
 * console) draw with.  A key the scheme leaves out follows the theme: the editor's ground and ink its windows', the
 * margin and the caret's line bands of them, the syntax a light or a dark set as the ground is; the terminal's as it
 * always was, black on white and the PC's sixteen.  (*_set: the scheme gave it.)
 */
struct theme_colors {
    int dark;                                       /* the editor's ground is dark */
    struct theme_rgba ground, ink, caret, caretline, selection, margin, margin_ink;
    struct theme_rgba comment, keyword, type, string, number, preprocessor, operator_, error;
    struct theme_rgba term_ground, term_ink, term_cursor, term_selection, term[16];
    unsigned char term_cursor_set;                  /* else the cursor is its cell inverted */
};
void theme_colors_resolve(const struct theme *t, const char *scheme, struct theme_colors *c);

/*
 * D19, N7j: the mouse's and keyboard's settings, ~/.config/gemx/INPUT.INF -- "dclick"
 * (evnt_dclick's speed 0-4, GEM.PRG's at its start; GTK's gtk-double-click-time 150 + (4 - speed) * 80 ms)
 * and "blink" (the text cursor's, 1 or 0: the Console's and GTK's gtk-cursor-blink).  A change is told to
 * every program with AP_INPUT.
 */
int theme_input_choice(const char *key, int def);
int theme_save_input(int dclick, int blink);
#define THEME_DCLICK_MS(speed) (150 + (4 - (speed)) * 80)

/*
 * The themes a person can choose: every <dir>/<name>.theme that is not some
 * other theme's variant (flatlaf-dark is FlatLaf, dark), in name order.
 * Returns how many, at most max.
 */
struct theme_entry {
    char name[64];              /* the file's name: "flatlaf-light"       */
    char label[64];             /* its `label`: "FlatLaf"                 */
    int  has[2];                /* a light and a dark self (THEME_SCHEME_) */
};
int theme_list(const char *dir, struct theme_entry *out, int max);

/* The theme a person CHOSE, for a theme in force that is a variant:
 * "flatlaf-light" for flatlaf-dark. */
const char *theme_base_name(const struct theme *t);

/* GNOME's accents, in GNOME's order: "blue" ... "slate". */
int theme_accent_count(void);
const char *theme_accent_name(int i);
struct theme_rgba theme_accent_rgb(int i);
/* Which of them the theme's accent is, or -1 for a colour of its own. */
int theme_accent_index(const struct theme *t);
const char *theme_scheme_name(int scheme);

/* Read a file over the defaults into *t.  Returns the keys set, or -1
 * when the file cannot be opened (and *t is the defaults). */
int theme_load(const char *path, struct theme *t);

/* Make the accent `spec` (a GNOME name or #rrggbb) the theme's, and
 * recolour everything that follows it.  -1, and nothing changed, when
 * spec means no colour. */
int theme_set_accent(struct theme *t, const char *spec);

/* Every key and its resolved value, as a theme file would say it. */
void theme_dump(const struct theme *t, void (*line)(const char *, void *), void *arg);

/* The defaults alone: the Adwaita theme. */
void theme_defaults(struct theme *t);

/* Names, as the file spells them: "bar", "ui", "bar-height". */
const char *theme_color_name(int c);
const char *theme_font_name(int f);
const char *theme_metric_name(int m);

/* Points to pixels at the theme's 96 dpi -- the VDI's rule. */
int theme_px(int points);

/* One line about the theme, for a log. */
void theme_describe(const struct theme *t, char *out, int n);

/*
 * THE THEME'S COLOURS AS GEM COLOUR NUMBERS (libgem only).
 *
 * The VDI draws in palette indices, and every workstation's palette holds
 * the theme's colours from index THEME_SLOT_BASE up, one per token, set
 * when the workstation opens.  So a GEM program -- the Desktop, the AES
 * itself -- draws in the theme's selection colour with
 * vsf_color(vh, THEME_SLOT(TC_FM_SELECTION)) and nothing else, and the
 * VDI's own rule that a colour is an index is not bent.  Indices 0-15 are
 * still the ST's sixteen and whatever a program sets them to.
 */
#define THEME_SLOT_BASE  200
#define THEME_SLOT(tok)  ((short)(THEME_SLOT_BASE + (tok)))

#endif
