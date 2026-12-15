/*
 * GemX -- the appearance theme (G6c, design.md D73).  See theme.h.
 * SPDX-License-Identifier: MIT
 *
 * GEM-NT's theme engine ("ArmedBee GemX GL", the same author's, MIT),
 * made GemX's: its files read by stdio and its folder by opendir, the
 * person's choice a key = value file in ~/.config/gemx (D58).  Compiled into
 * GEM.PRG, AES.SLB and AESXCL, so that the menu bar, a dialog and a
 * widget are coloured by the same parser reading the same file -- and
 * into a host tool, so that a gate expecting a colour asks this code
 * what it comes to instead of working it out a second time.
 */
#include <ctype.h>
#include <dirent.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <sys/stat.h>
#include "theme.h"

static const char *const color_names[TC_COUNT] = {
    "screen", "selection", "selection-text",
    "bar", "bar-text", "bar-rule",
    "menu", "menu-text", "menu-disabled", "menu-separator", "menu-frame",
    "shadow",
    "title-active", "title-inactive", "title-text",
    "window", "window-frame",
    "dock", "dock-frame", "dock-tile", "dock-tile-focus", "dock-mark",
    "accent", "click",
    "paper", "ink",
    "button", "button-text", "button-frame",
    "button-selected", "button-selected-text",
    "button-default", "button-default-text", "button-default-frame",
    "selected", "selected-text",
    "scroll-trough", "scroll-button", "scroll-thumb", "scroll-line",
    "dialog-frame",
    "light", "dark",
    "desktop", "desktop-text",
    "fm-selection", "fm-side", "fm-bar", "fm-plate", "fm-line",
    "fm-head", "fm-dim",
    "title-lines",
};

static const char *const font_names[TF_COUNT] = { "ui", "mono" };

static const char *const metric_names[TM_COUNT] = {
    "bar-height", "title-height", "menu-item-height",
    "menu-separator-height", "menu-padding",
    "window-radius", "menu-radius",
    "button-radius", "button-frame", "button-default-frame", "dialog-frame",
    "bevel", "desktop-pattern", "title-lines", "trough-pattern", "box-style",
    "slider-thumb", "tab-pad-x", "arrow-w", "tree-indent", "header-pad", "progress-thick",
    "window-style",
};

static const char *const scheme_names[2] = { "light", "dark" };

/*
 * GNOME's accent colours (libadwaita's AdwAccentColor): the names a
 * choice may use.  Any #rrggbb works as well.
 */
static const struct { const char *name; unsigned rgb; } accents[] = {
    { "blue",   0x3584e4 }, { "teal",   0x2190a4 }, { "green",  0x3a944a },
    { "yellow", 0xc88800 }, { "orange", 0xed5b00 }, { "red",    0xe62d42 },
    { "pink",   0xd56199 }, { "purple", 0x9141ac }, { "slate",  0x6f8396 },
};

const char *theme_color_name(int c)  { return (c >= 0 && c < TC_COUNT) ? color_names[c] : "?"; }
const char *theme_font_name(int f)   { return (f >= 0 && f < TF_COUNT) ? font_names[f] : "?"; }
const char *theme_metric_name(int m) { return (m >= 0 && m < TM_COUNT) ? metric_names[m] : "?"; }

int theme_px(int points)
{
    int px = (points * THEME_DPI + 36) / 72;

    return px < 1 ? 1 : px;
}

/* ------------------------------------------------------------------ */
/* Paint: a colour as written, and what it comes to. */

static struct theme_rgba rgb_of(unsigned rgb, unsigned a)
{
    struct theme_rgba c = {
        (unsigned char)(rgb >> 16), (unsigned char)(rgb >> 8),
        (unsigned char)rgb, (unsigned char)a,
    };

    return c;
}

static unsigned char blend(unsigned char a, unsigned char b, int f)
{
    return (unsigned char)((a * (1000 - f) + b * f + 500) / 1000);
}

/* Every colour again from its paint, after the accent or a key changed. */
static void resolve(struct theme *t)
{
    for (int i = 0; i < TC_COUNT; i++) {
        const struct theme_paint *p = &t->paint[i];
        struct theme_rgba a = p->a_accent ? t->accent : p->a;
        struct theme_rgba b = p->b_accent ? t->accent : p->b;
        struct theme_rgba *out = &t->color[i];

        switch (p->op) {
        case THEME_PAINT_MIX:
            out->r = blend(a.r, b.r, p->f);
            out->g = blend(a.g, b.g, p->f);
            out->b = blend(a.b, b.b, p->f);
            out->a = blend(a.a, b.a, p->f);
            break;
        case THEME_PAINT_ALPHA:
            *out = a;
            out->a = (unsigned char)((p->f * 255 + 500) / 1000);
            break;
        default:
            *out = a;
            break;
        }
    }
}

/* ------------------------------------------------------------------ */
/* The defaults of every key: FLATLAF LIGHT's values -- FormDev's FlatLaf
 * (Apache 2.0), its Light theme's colours as FlatLaf itself resolves them
 * (FlatLightLaf.properties through FlatLaf's colour functions): panels
 * #f2f2f2, components and menus #ffffff, borders #c2c2c2, the accent
 * #2675bf, buttons with a 6-pixel arc (a 3-pixel radius) and a default
 * button framed two pixels deep.  They are what a theme file leaves out;
 * the theme used when nobody chose one is tos4 (theme_choose). */

static void rgba(struct theme *t, int c, unsigned rgb, unsigned a)
{
    memset(&t->paint[c], 0, sizeof(t->paint[c]));
    t->paint[c].op = THEME_PAINT_VALUE;
    t->paint[c].a = rgb_of(rgb, a);
}

static void follow(struct theme *t, int c)              /* = accent        */
{
    memset(&t->paint[c], 0, sizeof(t->paint[c]));
    t->paint[c].op = THEME_PAINT_VALUE;
    t->paint[c].a_accent = 1;
}

static void follow_mix(struct theme *t, int c, unsigned rgb, int f)
{                                                       /* = mix(accent, rgb, f) */
    follow(t, c);
    t->paint[c].op = THEME_PAINT_MIX;
    t->paint[c].b = rgb_of(rgb, 255);
    t->paint[c].f = (short)f;
}

void theme_defaults(struct theme *t)
{
    memset(t, 0, sizeof(*t));
    snprintf(t->name, sizeof(t->name), "built-in flatlaf-light");
    t->scheme = THEME_SCHEME_LIGHT;
    t->accent = rgb_of(0x2675bf, 255);
    snprintf(t->accent_name, sizeof(t->accent_name), "#2675bf");
    snprintf(t->icons, sizeof(t->icons), "TANGO2");

    rgba(t, TC_SCREEN,            0xe6ebf0, 255);
    follow(t, TC_SELECTION);
    rgba(t, TC_SELECTION_TEXT,    0xffffff, 255);
    rgba(t, TC_BAR,               0xffffff, 255);
    rgba(t, TC_BAR_TEXT,          0x000000, 255);
    rgba(t, TC_BAR_RULE,          0xcecece, 255);
    rgba(t, TC_MENU,              0xffffff, 255);
    rgba(t, TC_MENU_TEXT,         0x000000, 255);
    rgba(t, TC_MENU_DISABLED,     0x808080, 255);
    rgba(t, TC_MENU_SEPARATOR,    0xcecece, 255);
    rgba(t, TC_MENU_FRAME,        0xaeaeae, 255);
    rgba(t, TC_SHADOW,            0x000000, 0x26);
    rgba(t, TC_TITLE_ACTIVE,      0xffffff, 255);
    rgba(t, TC_TITLE_INACTIVE,    0xf2f2f2, 255);
    rgba(t, TC_TITLE_TEXT,        0x000000, 255);
    rgba(t, TC_WINDOW,            0xffffff, 255);
    rgba(t, TC_WINDOW_FRAME,      0x727272, 255);
    rgba(t, TC_DOCK,              0xf2f2f2, 0xeb);
    rgba(t, TC_DOCK_FRAME,        0x000000, 0x26);
    rgba(t, TC_DOCK_TILE,         0xffffff, 255);
    follow_mix(t, TC_DOCK_TILE_FOCUS, 0xffffff, 800);
    rgba(t, TC_DOCK_MARK,         0xc2c2c2, 255);
    follow(t, TC_ACCENT);
    follow_mix(t, TC_CLICK,       0x000000, 150);

    rgba(t, TC_PAPER,             0xf2f2f2, 255);
    rgba(t, TC_INK,               0x000000, 255);
    rgba(t, TC_BUTTON,            0xffffff, 255);
    rgba(t, TC_BUTTON_TEXT,       0x000000, 255);
    rgba(t, TC_BUTTON_FRAME,      0xc2c2c2, 255);
    rgba(t, TC_BUTTON_SELECTED,   0xcccccc, 255);
    rgba(t, TC_BUTTON_SELECTED_TEXT, 0x000000, 255);
    rgba(t, TC_BUTTON_DEFAULT,    0xffffff, 255);
    rgba(t, TC_BUTTON_DEFAULT_TEXT, 0x000000, 255);
    follow(t, TC_BUTTON_DEFAULT_FRAME);
    follow(t, TC_SELECTED);
    rgba(t, TC_SELECTED_TEXT,     0xffffff, 255);
    rgba(t, TC_SCROLL_TROUGH,     0xf5f5f5, 255);
    rgba(t, TC_SCROLL_BUTTON,     0xf5f5f5, 255);
    rgba(t, TC_SCROLL_THUMB,      0xcfcfcf, 255);
    rgba(t, TC_SCROLL_LINE,       0xb6b6b6, 255);
    rgba(t, TC_DIALOG_FRAME,      0xaeaeae, 255);
    rgba(t, TC_LIGHT,             0xffffff, 255);
    rgba(t, TC_DARK,              0x808080, 255);

    rgba(t, TC_DESKTOP,           0xe6ebf0, 255);
    rgba(t, TC_DESKTOP_TEXT,      0x000000, 255);
    follow(t, TC_FM_SELECTION);
    rgba(t, TC_FM_SIDE,           0xf2f2f2, 255);
    rgba(t, TC_FM_BAR,            0xf2f2f2, 255);
    follow_mix(t, TC_FM_PLATE,    0xffffff, 800);
    rgba(t, TC_FM_LINE,           0xcecece, 255);
    rgba(t, TC_FM_HEAD,           0xffffff, 255);
    rgba(t, TC_FM_DIM,            0x808080, 255);
    resolve(t);

    snprintf(t->font[TF_UI].family, sizeof(t->font[TF_UI].family), "Noto Sans");
    t->font[TF_UI].weight = 80;
    t->font[TF_UI].points = 10;
    snprintf(t->font[TF_MONO].family, sizeof(t->font[TF_MONO].family), "Fira Code");   /* D96 */
    t->font[TF_MONO].weight = 80;
    t->font[TF_MONO].points = 10;
    t->hinting = THEME_FONTCONFIG;
    t->antialias = THEME_FONTCONFIG;

    t->metric[TM_BAR_HEIGHT] = 28;
    t->metric[TM_TITLE_HEIGHT] = 30;
    t->metric[TM_MENU_ITEM_HEIGHT] = 26;
    t->metric[TM_MENU_SEPARATOR_HEIGHT] = 7;
    t->metric[TM_MENU_PADDING] = 4;
    t->metric[TM_WINDOW_RADIUS] = 8;
    t->metric[TM_MENU_RADIUS] = 4;
    t->metric[TM_BUTTON_RADIUS] = 3;
    t->metric[TM_BUTTON_FRAME] = 1;
    t->metric[TM_BUTTON_DEFAULT_FRAME] = 2;
    t->metric[TM_DIALOG_FRAME] = 1;
}

/* ------------------------------------------------------------------ */
/* Parsing. */

static char *trim(char *s)
{
    char *e;

    while (isspace((unsigned char)*s))
        s++;
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

/* A comment: a line starting with #, or a # with blank space on both
 * sides after a value.  A colour's # is followed by a hex digit, which is
 * how the two are told apart. */
static void strip_comment(char *line)
{
    for (char *h = line; (h = strchr(h, '#')) != NULL; h++)
        if ((h == line || isspace((unsigned char)h[-1])) &&
            (h[1] == 0 || isspace((unsigned char)h[1]))) {
            *h = 0;
            return;
        }
}

static int hexval(const char *s, int n)
{
    int v = 0;

    for (int i = 0; i < n; i++) {
        int c = s[i], d;

        if (c >= '0' && c <= '9')      d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return -1;
        v = v * 16 + d;
    }
    return v;
}

/* #rgb, #rrggbb or #rrggbbaa. */
static int parse_color(const char *v, struct theme_rgba *out)
{
    size_t n = strlen(v);
    int r, g, b, a = 255;

    if (v[0] != '#')
        return -1;
    v++; n--;
    if (n == 3) {
        r = hexval(v, 1) * 17; g = hexval(v + 1, 1) * 17; b = hexval(v + 2, 1) * 17;
    } else if (n == 6 || n == 8) {
        r = hexval(v, 2); g = hexval(v + 2, 2); b = hexval(v + 4, 2);
        if (n == 8)
            a = hexval(v + 6, 2);
    } else {
        return -1;
    }
    if (r < 0 || g < 0 || b < 0 || a < 0)
        return -1;
    out->r = (unsigned char)r; out->g = (unsigned char)g;
    out->b = (unsigned char)b; out->a = (unsigned char)a;
    return 0;
}

/* A value or `accent`: one operand of a paint. */
static int parse_operand(char *v, struct theme_rgba *out, unsigned char *is_accent)
{
    v = trim(v);
    if (strcmp(v, "accent") == 0) {
        *is_accent = 1;
        return 0;
    }
    *is_accent = 0;
    return parse_color(v, out);
}

/*
 * A share, 0 to 1, in thousandths: "0.8", "1", ".25", or "80%".  By hand,
 * not strtod: a GEM program that set LC_NUMERIC to Greek would read "0.8"
 * as nothing.
 */
static int parse_share(char *v, short *out)
{
    long whole = 0, frac = 0, scale = 1000;
    int digits = 0;

    v = trim(v);
    while (isdigit((unsigned char)*v)) {
        whole = whole * 10 + (*v++ - '0');
        digits++;
        if (whole > 1000)
            return -1;
    }
    if (*v == '%') {
        if (!digits || v[1] || whole > 100)
            return -1;
        *out = (short)(whole * 10);
        return 0;
    }
    if (*v == '.') {
        v++;
        while (isdigit((unsigned char)*v)) {
            if (scale > 1) {
                scale /= 10;
                frac += (*v - '0') * scale;
            }
            v++;
            digits++;
        }
    }
    if (*v || !digits || whole > 1 || (whole == 1 && frac))
        return -1;
    *out = (short)(whole * 1000 + frac);
    return 0;
}

/*
 * #rrggbb[aa], accent, mix(A, B, share) or alpha(A, share) -- GTK's two
 * functions, with GTK's meaning: mix's share is how much of B.  No operand
 * has a comma, so the commas split the arguments.
 */
static int parse_paint(const char *value, struct theme_paint *out)
{
    char buf[128], *args[3], *open, *close;
    struct theme_paint p;
    int n = 0;

    memset(&p, 0, sizeof(p));
    snprintf(buf, sizeof(buf), "%s", value);
    if (strncmp(buf, "mix(", 4) == 0)
        p.op = THEME_PAINT_MIX;
    else if (strncmp(buf, "alpha(", 6) == 0)
        p.op = THEME_PAINT_ALPHA;
    else {
        if (parse_operand(buf, &p.a, &p.a_accent) < 0)
            return -1;
        *out = p;
        return 0;
    }
    open = strchr(buf, '(');
    close = strrchr(buf, ')');
    if (!close || close[1] != 0)
        return -1;
    *close = 0;
    for (char *s = open + 1;;) {
        char *c = strchr(s, ',');

        if (n == 3)
            return -1;
        args[n++] = s;
        if (!c)
            break;
        *c = 0;
        s = c + 1;
    }
    if (p.op == THEME_PAINT_MIX) {
        if (n != 3 || parse_operand(args[0], &p.a, &p.a_accent) < 0 ||
            parse_operand(args[1], &p.b, &p.b_accent) < 0 ||
            parse_share(args[2], &p.f) < 0)
            return -1;
    } else {
        if (n != 2 || parse_operand(args[0], &p.a, &p.a_accent) < 0 ||
            parse_share(args[1], &p.f) < 0)
            return -1;
    }
    *out = p;
    return 0;
}

/*
 * "Noto Sans 10", "Noto Sans Bold 10", "Fira Code 10",
 * "Roboto Light Italic 9": the points are the last word, the style words
 * before them come off the end, and what is left is the family.
 */
static const struct { const char *word; int weight; } weights[] = {
    { "Thin", 0 }, { "ExtraLight", 40 }, { "Light", 50 }, { "Regular", 80 },
    { "Book", 75 }, { "Medium", 100 }, { "SemiBold", 180 }, { "Bold", 200 },
    { "ExtraBold", 205 }, { "Black", 210 },
};

static int parse_font(const char *v, struct theme_font_spec *out)
{
    char buf[128], *words[16], *end;
    int n = 0, points, weight = 80, italic = 0;
    size_t len = 0;

    snprintf(buf, sizeof(buf), "%s", v);
    for (char *w = strtok(buf, " \t"); w && n < 16; w = strtok(NULL, " \t"))
        words[n++] = w;
    if (n < 2)
        return -1;
    points = (int)strtol(words[n - 1], &end, 10);
    if (*end || points < 4 || points > 96)
        return -1;
    n--;
    while (n > 1) {
        int matched = 0;

        if (strcasecmp(words[n - 1], "Italic") == 0 || strcasecmp(words[n - 1], "Oblique") == 0) {
            italic = 1;
            matched = 1;
        } else {
            for (size_t i = 0; i < sizeof(weights) / sizeof(weights[0]); i++)
                if (strcasecmp(words[n - 1], weights[i].word) == 0) {
                    weight = weights[i].weight;
                    matched = 1;
                    break;
                }
        }
        if (!matched)
            break;
        n--;
    }
    out->family[0] = 0;
    for (int i = 0; i < n; i++) {
        int k = snprintf(out->family + len, sizeof(out->family) - len, "%s%s",
                         i ? " " : "", words[i]);

        if (k < 0 || (size_t)k >= sizeof(out->family) - len)
            return -1;
        len += (size_t)k;
    }
    out->weight = weight;
    out->italic = italic;
    out->points = points;
    return 0;
}

static int lookup(const char *const *names, int count, const char *key)
{
    for (int i = 0; i < count; i++)
        if (strcmp(names[i], key) == 0)
            return i;
    return -1;
}

/* A variant's name: a word, never a path -- a variant lives beside the
 * theme that names it. */
static int parse_name(const char *v, char *out, size_t n)
{
    if (!*v || strlen(v) >= n || strchr(v, '/') || strchr(v, ' '))
        return -1;
    snprintf(out, n, "%s", v);
    return 0;
}

int theme_set_accent(struct theme *t, const char *spec)
{
    struct theme_rgba c;

    for (size_t i = 0; i < sizeof(accents) / sizeof(accents[0]); i++)
        if (strcasecmp(spec, accents[i].name) == 0) {
            t->accent = rgb_of(accents[i].rgb, 255);
            snprintf(t->accent_name, sizeof(t->accent_name), "%s", accents[i].name);
            resolve(t);
            return 0;
        }
    if (parse_color(spec, &c) < 0)
        return -1;
    c.a = 255;
    t->accent = c;
    snprintf(t->accent_name, sizeof(t->accent_name), "#%02x%02x%02x", c.r, c.g, c.b);
    resolve(t);
    return 0;
}

/* A file read whole, NUL-ended: NULL when it cannot be. */
static char *read_whole(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    size_t cap = 4096, n = 0;
    char *buf = malloc(cap);
    size_t k;
    while (buf && (k = fread(buf + n, 1, cap - n - 1, f)) > 0) {
        n += k;
        if (n + 1 == cap) {
            char *more = realloc(buf, cap * 2);
            if (!more) {
                free(buf);
                buf = NULL;
                break;
            }
            buf = more;
            cap *= 2;
        }
    }
    fclose(f);
    if (buf)
        buf[n] = 0;
    return buf;
}

/*
 * GemX (D19, N7i): one theme.  A pair's AES theme takes the colours it
 * does not give itself from its GTK theme -- the standard names gtk.css
 * defines with @define-color (plain #rgb or #rrggbb values; shade() and
 * the like are not followed) -- so that the two halves of a pair cannot
 * drift apart, and a GTK theme drives GEM's colours too.  What GEM draws
 * that GTK has no name for (bevels, troughs, the desktop) stays the
 * .theme's.  A .theme may still give any colour itself, where its GTK
 * theme's widgets are drawn in other colours than its names (TOS4 does).
 */
static const struct { unsigned char tc; const char *gtk; } from_gtk_names[] = {
    { TC_PAPER, "theme_bg_color" },         { TC_INK, "theme_fg_color" },
    { TC_BUTTON, "theme_bg_color" },        { TC_BUTTON_TEXT, "theme_fg_color" },
    { TC_BUTTON_DEFAULT, "theme_bg_color" }, { TC_BUTTON_DEFAULT_TEXT, "theme_fg_color" },
    { TC_WINDOW, "theme_base_color" },
    { TC_SELECTED, "theme_selected_bg_color" }, { TC_SELECTED_TEXT, "theme_selected_fg_color" },
    { TC_SELECTION, "theme_selected_bg_color" }, { TC_SELECTION_TEXT, "theme_selected_fg_color" },
    { TC_FM_SELECTION, "theme_selected_bg_color" },
    { TC_MENU, "theme_base_color" },        { TC_MENU_TEXT, "theme_text_color" },
    { TC_MENU_DISABLED, "insensitive_fg_color" }, { TC_MENU_SEPARATOR, "borders" },
    { TC_TITLE_ACTIVE, "theme_bg_color" },  { TC_TITLE_INACTIVE, "theme_unfocused_bg_color" },
    { TC_TITLE_TEXT, "theme_fg_color" },
    { TC_DOCK, "theme_bg_color" },          { TC_SCROLL_BUTTON, "theme_bg_color" },
    { TC_FM_SIDE, "theme_bg_color" },       { TC_FM_BAR, "theme_bg_color" },
    { TC_FM_HEAD, "theme_bg_color" },       { TC_FM_PLATE, "theme_base_color" },
    { TC_FM_LINE, "borders" },              { TC_FM_DIM, "insensitive_fg_color" },
};

/* gtk.css's "@define-color NAME #value;" for name, into *out: 0, or -1 */
static int gtk_color(const char *css, const char *name, struct theme_rgba *out)
{
    size_t n = strlen(name);
    for (const char *p = css; (p = strstr(p, "@define-color")) != NULL; p += 13) {
        const char *q = p + 13;
        char value[16];
        size_t k = 0;
        while (*q == ' ' || *q == '\t')
            q++;
        if (strncmp(q, name, n) || (q[n] != ' ' && q[n] != '\t'))
            continue;
        q += n;
        while (*q == ' ' || *q == '\t')
            q++;
        while (k + 1 < sizeof(value) && *q && *q != ';' && *q != ' ' && *q != '\n' && *q != '\r')
            value[k++] = *q++;
        value[k] = 0;
        return parse_color(value, out);         /* the last definition wins in CSS, but themes give one */
    }
    return -1;
}

static void colors_from_gtk(struct theme *t, const unsigned char *given)
{
    char path[384];
    char *css;

    snprintf(path, sizeof(path), "%s/%s/gtk-3.0/gtk.css", THEME_GTK_DIR, t->gtk_theme);
    if (!(css = read_whole(path)))
        return;                                 /* not installed here (the gates' themedump): the .theme's own */
    for (size_t i = 0; i < sizeof(from_gtk_names) / sizeof(from_gtk_names[0]); i++) {
        struct theme_rgba c;
        int tc = from_gtk_names[i].tc;

        if (given[tc] || gtk_color(css, from_gtk_names[i].gtk, &c))
            continue;
        memset(&t->paint[tc], 0, sizeof(t->paint[tc]));
        t->paint[tc].op = THEME_PAINT_VALUE;
        t->paint[tc].a = c;
        t->gtk_colors++;
    }
    free(css);
}

/* The next line of a buffer read whole, its CR LF or LF taken off: NULL at
 * the end. */
static char *next_line(char **cur)
{
    char *s = *cur;
    if (!s || !*s)
        return NULL;
    char *e = strchr(s, '\n');
    if (e) {
        *e = 0;
        *cur = e + 1;
    } else {
        *cur = s + strlen(s);
    }
    size_t l = strlen(s);
    if (l && s[l - 1] == '\r')
        s[l - 1] = 0;
    return s;
}

static const char *base_of(const char *path)
{
    const char *b = path;

    for (const char *p = path; *p; p++)
        if (*p == '\\' || *p == '/' || *p == ':')
            b = p + 1;
    return b;
}

int theme_load(const char *path, struct theme *t)
{
    char *buf, *cur, *raw, line[512];
    int lineno = 0;
    unsigned char given[TC_COUNT] = { 0 };      /* the colours the file gives itself (D19) */

    theme_defaults(t);
    buf = read_whole(path);
    if (!buf)
        return -1;
    t->metric[TM_WINDOW_STYLE] = -1;            /* not said: the boxes' style (below) */
    cur = buf;
    snprintf(t->path, sizeof(t->path), "%s", path);
    {
        const char *base = base_of(path);
        const char *dot;

        dot = strrchr(base, '.');
        snprintf(t->name, sizeof(t->name), "%.*s",
                 (int)(dot ? (size_t)(dot - base) : strlen(base)), base);
        for (char *c = t->name; *c; c++)        /* the ROM's names are capitals */
            *c = (char)tolower((unsigned char)*c);
    }

    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq, *key, *val;
        int i, ok = -1;

        snprintf(line, sizeof(line), "%s", raw);
        lineno++;
        strip_comment(line);
        s = trim(line);
        if (!*s)
            continue;
        eq = strchr(s, '=');
        if (!eq) {
            fprintf(stderr, "theme: %s:%d: no '=' -- ignored\n", path, lineno);
            t->unknown++;
            continue;
        }
        *eq = 0;
        key = trim(s);
        val = trim(eq + 1);

        if (strncmp(key, "color.", 6) == 0 &&
            (i = lookup(color_names, TC_COUNT, key + 6)) >= 0) {
            ok = parse_paint(val, &t->paint[i]);
            given[i] = ok == 0;
        } else if (strncmp(key, "font.", 5) == 0 &&
                   (i = lookup(font_names, TF_COUNT, key + 5)) >= 0) {
            ok = parse_font(val, &t->font[i]);
        } else if (strcmp(key, "font.hinting") == 0) {
            static const char *const w[] = { "none", "slight", "medium", "full" };

            if (strcmp(val, "fontconfig") == 0) { t->hinting = THEME_FONTCONFIG; ok = 0; }
            for (int k = 0; k < 4; k++)
                if (strcmp(val, w[k]) == 0) { t->hinting = k; ok = 0; }
        } else if (strcmp(key, "font.antialias") == 0) {
            static const char *const w[] = { "none", "grayscale", "subpixel" };

            if (strcmp(val, "fontconfig") == 0) { t->antialias = THEME_FONTCONFIG; ok = 0; }
            for (int k = 0; k < 3; k++)
                if (strcmp(val, w[k]) == 0) { t->antialias = k; ok = 0; }
        } else if (strncmp(key, "metric.", 7) == 0 &&
                   (i = lookup(metric_names, TM_COUNT, key + 7)) >= 0) {
            char *end;
            long v = strtol(val, &end, 10);

            if (!*end && v >= 0 && v <= 400) {
                t->metric[i] = (int)v;
                ok = 0;
            }
        } else if (strcmp(key, "label") == 0) {
            if (*val && strlen(val) < sizeof(t->label)) {
                snprintf(t->label, sizeof(t->label), "%s", val);
                ok = 0;
            }
        } else if (strcmp(key, "gtk-theme") == 0) {   /* its GTK theme, a folder of themes/ (D18) */
            if (*val && strlen(val) < sizeof(t->gtk_theme) && !strchr(val, '/') && strcmp(val, "..")) {
                snprintf(t->gtk_theme, sizeof(t->gtk_theme), "%s", val);
                ok = 0;
            }
        } else if (strcmp(key, "icons") == 0) {   /* a folder of GEM\ICONS\: letters and digits (D100) */
            size_t n = strlen(val), k;
            for (k = 0; k < n && isalnum((unsigned char)val[k]); k++)
                ;
            if (n && k == n && n < sizeof(t->icons)) {
                for (k = 0; k <= n; k++)
                    t->icons[k] = (char)toupper((unsigned char)val[k]);
                ok = 0;
            }
        } else if (strcmp(key, "scheme") == 0) {
            if ((i = lookup(scheme_names, 2, val)) >= 0) {
                t->scheme = i;
                ok = 0;
            }
        } else if (strcmp(key, "accent") == 0) {
            ok = theme_set_accent(t, val);
        } else if (strncmp(key, "variant.", 8) == 0 &&
                   (i = lookup(scheme_names, 2, key + 8)) >= 0) {
            ok = parse_name(val, t->variant[i], sizeof(t->variant[i]));
        } else {
            fprintf(stderr, "theme: %s:%d: \"%s\" is not a key a theme has -- ignored\n",
                    path, lineno, key);
            t->unknown++;
            continue;
        }
        if (ok == 0) {
            t->keys++;
        } else {
            fprintf(stderr, "theme: %s:%d: \"%s\" is not a value %s can take -- the default stays\n",
                    path, lineno, val, key);
            t->unknown++;
        }
    }
    free(buf);
    if (t->metric[TM_WINDOW_STYLE] < 0)
        t->metric[TM_WINDOW_STYLE] = t->metric[TM_BOX_STYLE];
    if (t->gtk_theme[0])
        colors_from_gtk(t, given);
    if (!given[TC_TITLE_LINES])                 /* the pinstripes: the title's text, as GEM's lines */
        t->paint[TC_TITLE_LINES] = t->paint[TC_TITLE_TEXT];
    resolve(t);
    return t->keys;
}

/* ------------------------------------------------------------------ */
/* The choice. */

/*
 * The machine's choice file, <dir>\current: `theme = `, `scheme = `,
 * `accent = ` -- or one bare word, the theme, as `current` said it before
 * there were schemes.  Fills only what the caller left empty: the
 * environment, or the person's choice read first, has already spoken.
 */
static void read_choice(const char *path, char *name, char *scheme, char *accent, size_t n, char *font, size_t fn)
{
    char line[256], *buf, *cur, *raw;

    if (!(buf = read_whole(path)))
        return;
    cur = buf;
    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq, *key, *val, *into = NULL;

        snprintf(line, sizeof(line), "%s", raw);

        strip_comment(line);
        s = trim(line);
        if (!*s)
            continue;
        if (!(eq = strchr(s, '='))) {
            if (!*name)
                snprintf(name, n, "%s", s);
            continue;
        }
        *eq = 0;
        key = trim(s);
        val = trim(eq + 1);
        if (strcmp(key, "theme") == 0)
            into = name;
        else if (strcmp(key, "scheme") == 0)
            into = scheme;
        else if (strcmp(key, "accent") == 0)
            into = accent;
        else if (strcmp(key, "font") == 0) {    /* GTK's programs' text font, not the AES's (N8d) */
            if (font && !*font)
                snprintf(font, fn, "%s", val);
            continue;
        } else if (strcmp(key, "desktop") == 0 || strcmp(key, "desktop-text") == 0)
            continue;                           /* the person's desktop colour: theme_chosen_desktop's */
        else if (strcmp(key, "mono-font") == 0 || strcmp(key, "colors") == 0)
            continue;                           /* B14b: the editor's and terminal's, theme_chosen_mono's */
        else
            fprintf(stderr, "theme: %s: \"%s\" is not a choice -- ignored\n", path, key);
        if (into && !*into)
            snprintf(into, n, "%s", val);
    }
    free(buf);
}

/*
 * The person's choice: ~/.config/gemx/THEME.INF (D58), written as `current`
 * is -- `theme = `, `scheme = `, `accent = `.  Fills only what is still
 * empty.
 */
static void read_user_choice(const char *path, char *name, char *scheme, char *accent, size_t n)
{
    read_choice(path, name, scheme, accent, n, NULL, 0);
}

int theme_choose(const char *dir, const char *user, const char *name_in,
                 const char *scheme_in, const char *accent_in, struct theme *t)
{
    char name[128], scheme[128], acc[128], path[512];
    int rc, want;

    snprintf(name, sizeof(name), "%s", name_in ? name_in : "");
    snprintf(scheme, sizeof(scheme), "%s", scheme_in ? scheme_in : "");
    snprintf(acc, sizeof(acc), "%s", accent_in ? accent_in : "");
    /*
     * The choice files, the person's and then the machine's, each filling
     * only what is still empty: a person who chose a theme and nothing
     * else gets the machine's accent.  Neither is read for a theme named
     * outright (OT_THEME), which is that theme as its file says and not
     * flipped to the scheme a file asked of another; the scheme and
     * accent the caller gives still apply to it.
     */
    if (!*name) {
        if (user && *user)
            read_user_choice(user, name, scheme, acc, sizeof(name));
        {
            char sys[512];

            snprintf(sys, sizeof(sys), "%s/current", dir);
            read_choice(sys, name, scheme, acc, sizeof(name), NULL, 0);
        }
    }
    if (!*name)
        snprintf(name, sizeof(name), "tos4");            /* the system's default look (D102) */

    if (strchr(name, '\\') || strchr(name, '/') || strchr(name, ':'))
        snprintf(path, sizeof(path), "%s", name);       /* a path outright */
    else
        snprintf(path, sizeof(path), "%s/%s.theme", dir, name);
    rc = theme_load(path, t);
    if (rc < 0)
        fprintf(stderr, "theme: no %s -- the built-in defaults\n", path);

    /*
     * The scheme.  A theme that is not the one asked for names its other
     * self, which lives beside it.  A variant that is missing leaves the
     * theme as it was: "dark" asked of a theme with no dark file is that
     * theme's light screen, not some other one.
     */
    want = *scheme ? lookup(scheme_names, 2, scheme) : t->scheme;
    if (want < 0) {
        fprintf(stderr, "theme: \"%s\" is not a scheme (light or dark) -- ignored\n", scheme);
    } else if (want != t->scheme && !t->variant[want][0]) {
        fprintf(stderr, "theme: \"%s\" has no %s variant -- it stays %s\n",
                t->name, scheme_names[want], scheme_names[t->scheme]);
    } else if (want != t->scheme) {
        static struct theme v;          /* a theme is big; nothing here nests */
        size_t at = (size_t)(base_of(path) - path);

        snprintf(path + at, sizeof(path) - at, "%s.theme", t->variant[want]);
        if (theme_load(path, &v) >= 0) {
            *t = v;
            rc = v.keys;
        } else {
            fprintf(stderr, "theme: no %s, which \"%s\" names as its %s variant -- it stays %s\n",
                    path, t->name, scheme_names[want], scheme_names[t->scheme]);
        }
    }

    if (*acc && theme_set_accent(t, acc) < 0)
        fprintf(stderr, "theme: \"%s\" is not an accent colour -- %s stays\n", acc, t->accent_name);

    if (user && *user)
        theme_person_desktop(t, user);
    return rc;
}

/* B14b: a choice file's `mono-font =` and `colors =` ("" each when it has none) */
static void choice_keys(const char *path, char *mono, size_t mn, char *colors, size_t cn)
{
    char line[256], *buf, *cur, *raw;
    mono[0] = colors[0] = 0;
    if (!path || !*path || !(buf = read_whole(path)))
        return;
    cur = buf;
    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq;
        snprintf(line, sizeof(line), "%s", raw);
        strip_comment(line);
        s = trim(line);
        if (!(eq = strchr(s, '=')))
            continue;
        *eq = 0;
        if (strcmp(trim(s), "mono-font") == 0)
            snprintf(mono, mn, "%s", trim(eq + 1));
        else if (strcmp(trim(s), "colors") == 0)
            snprintf(colors, cn, "%s", trim(eq + 1));
    }
    free(buf);
}

/* 2026-11-11: the person's desktop colour and its labels', over any theme's (Appearance's Desktop
 * colour; user their THEME.INF); none, the theme's own.  The screen behind the Desktop with it.  theme_choose's,
 * and every program's look (libaes look.c: the theme GEM.PRG names, then the person's colour) */
void theme_person_desktop(struct theme *t, const char *user)
{
    char bg[32], fg[32], mono[128] = "", colors[sizeof(t->colors)] = "";
    theme_desktop_from(user, bg, fg, sizeof(bg));
    if (*bg && parse_paint(bg, &t->paint[TC_DESKTOP]) == 0)
        t->paint[TC_SCREEN] = t->paint[TC_DESKTOP];
    if (*fg)
        parse_paint(fg, &t->paint[TC_DESKTOP_TEXT]);
    if (*bg || *fg)
        resolve(t);
    /* B14b: the editor's and terminal's font over the theme's font.mono, and the colour scheme */
    choice_keys(user, mono, sizeof(mono), colors, sizeof(colors));
    struct theme_font_spec f;
    if (*mono && parse_font(mono, &f) == 0)
        t->font[TF_MONO] = f;
    else if (*mono)
        fprintf(stderr, "theme: %s: mono-font \"%s\" is not a font (FAMILY [STYLE] POINTS) -- ignored\n", user, mono);
    snprintf(t->colors, sizeof(t->colors), "%s", strcasecmp(colors, "theme") ? colors : "");
}

/* the desktop colour a choice file names, `desktop = #rrggbb`, `desktop-text = #rrggbb`; "" none */
void theme_desktop_from(const char *path, char *bg, char *fg, size_t n)
{
    char line[256], *buf, *cur, *raw;
    bg[0] = fg[0] = 0;
    if (!(buf = read_whole(path)))
        return;
    cur = buf;
    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq;
        snprintf(line, sizeof(line), "%s", raw);
        strip_comment(line);
        s = trim(line);
        if (!(eq = strchr(s, '=')))
            continue;
        *eq = 0;
        if (strcmp(trim(s), "desktop") == 0)
            snprintf(bg, n, "%s", trim(eq + 1));
        else if (strcmp(trim(s), "desktop-text") == 0)
            snprintf(fg, n, "%s", trim(eq + 1));
    }
    free(buf);
}

static struct theme current;
static int loaded;

const char *theme_user_file(void)
{
    static char path[512];                      /* $HOME/.config/gemx/THEME.INF */
    const char *home = getenv("HOME");
    if (!home || !*home)
        return "";
    snprintf(path, sizeof(path), "%s/%s", home, THEME_USER_FILE);
    return path;
}

/* The themes' folder: /System/GEM/share/themes/, else THEME_DIR_ROM. */
const char *theme_dir(void)
{
    static const char *const dirs[] = { THEME_DIR, THEME_DIR_ROM };
    for (size_t k = 0; k < sizeof(dirs) / sizeof(dirs[0]); k++) {
        DIR *d = opendir(dirs[k]);
        if (d) {
            closedir(d);
            return dirs[k];
        }
    }
    return THEME_DIR;
}

/* OT_THEME and its two, when set: a pointer to a buffer, or NULL. */
static const char *env(const char *name, char *buf, size_t n)
{
    const char *v = getenv(name);
    if (!v || !*v)
        return NULL;
    snprintf(buf, n, "%s", v);
    return buf;
}

void theme_chosen(char *theme, char *scheme, char *accent, size_t n)
{
    char sys[512];
    const char *user = theme_user_file();

    theme[0] = scheme[0] = accent[0] = 0;
    if (*user)
        read_user_choice(user, theme, scheme, accent, n);
    snprintf(sys, sizeof(sys), "%s/current", theme_dir());
    read_choice(sys, theme, scheme, accent, n, NULL, 0);
    if (!*theme)
        snprintf(theme, n, "tos4");                     /* the default (D102) */
    if (!*scheme)
        snprintf(scheme, n, "light");
}

const struct theme *theme_get(void)
{
    if (loaded)
        return &current;
    char a[128], b[128], c[128];

    loaded = 1;
    theme_choose(theme_dir(), theme_user_file(), env("OT_THEME", a, sizeof a),
                 env("OT_SCHEME", b, sizeof b), env("OT_ACCENT", c, sizeof c), &current);
    return &current;
}

const struct theme *theme_reload(void)
{
    static struct theme fresh;      /* built aside, then copied in whole */
    char a[128], b[128], c[128];

    theme_choose(theme_dir(), theme_user_file(), env("OT_THEME", a, sizeof a),
                 env("OT_SCHEME", b, sizeof b), env("OT_ACCENT", c, sizeof c), &fresh);
    current = fresh;
    loaded = 1;
    return &current;
}

/* N11b: the person's settings folder, ~/.config/gemx, made if missing */
static void settings_dir(void)
{
    const char *home = getenv("HOME");
    char d[512];
    if (!home || !*home)
        return;
    snprintf(d, sizeof(d), "%s/.config", home);
    mkdir(d, 0755);
    snprintf(d, sizeof(d), "%s/.config/gemx", home);
    mkdir(d, 0755);
}

static int write_choice(const char *theme, const char *scheme, const char *accent, const char *font,
                        const char *dbg, const char *dfg, const char *mono, const char *colors)
{
    char bg[32] = "", fg[32] = "", mono_was[128] = "", colors_was[64] = "";
    if (!dbg) {                                 /* the desktop colour kept as it was */
        if (*theme_user_file())
            theme_desktop_from(theme_user_file(), bg, fg, sizeof(bg));
        dbg = bg, dfg = fg;
    }
    if (!mono) {                                /* B14b: the editor's font and colours kept as they were */
        choice_keys(theme_user_file(), mono_was, sizeof(mono_was), colors_was, sizeof(colors_was));
        mono = mono_was, colors = colors_was;
    }
    settings_dir();
    FILE *f = fopen(theme_user_file(), "w");
    if (!f)
        return -1;
    fprintf(f, "# the appearance chosen in the settings (D73; the text font too, N8d)\n");
    if (theme && *theme)
        fprintf(f, "theme = %s\n", theme);
    if (scheme && *scheme)
        fprintf(f, "scheme = %s\n", scheme);
    /* no accent is a choice too: the theme's own, which no one name covers */
    if (accent && *accent)
        fprintf(f, "accent = %s\n", accent);
    if (font && *font)
        fprintf(f, "font = %s\n", font);
    /* 2026-11-11: the desktop colour, if one was chosen over the theme's */
    if (dbg && *dbg)
        fprintf(f, "desktop = %s\n", dbg);
    if (dfg && *dfg)
        fprintf(f, "desktop-text = %s\n", dfg);
    /* B14b: the editor's and terminal's font and colour scheme */
    if (mono && *mono)
        fprintf(f, "mono-font = %s\n", mono);
    if (colors && *colors && strcasecmp(colors, "theme"))
        fprintf(f, "colors = %s\n", colors);
    return fclose(f) ? -1 : 0;
}

int theme_save_choice(const char *theme, const char *scheme, const char *accent)
{
    char font[128];
    theme_chosen_font(font, sizeof(font));      /* kept as it was */
    return write_choice(theme, scheme, accent, font, NULL, NULL, NULL, NULL);
}

/* 2026-11-11: the person's desktop colour and its labels' (#rrggbb each), "" both: the theme's own */
int theme_save_desktop(const char *bg, const char *fg)
{
    char t[128] = "", sc[128] = "", a[128] = "", f[128] = "";
    const char *user = theme_user_file();
    if (*user)
        read_choice(user, t, sc, a, sizeof(t), f, sizeof(f));
    return write_choice(t, sc, a, f, bg ? bg : "", fg ? fg : "", NULL, NULL);
}

/* D19, N8d: the person's text font -- THEME.INF's `font = Noto Sans 11`, Pango's way of naming one --
 * or "" when none was chosen (GTK's default then: the GTK theme's, fontconfig's Sans) */
void theme_chosen_font(char *font, size_t n)
{
    char t[128] = "", sc[128] = "", a[128] = "";
    const char *user = theme_user_file();
    font[0] = 0;
    if (*user)
        read_choice(user, t, sc, a, sizeof(t), font, n);
}

int theme_save_font(const char *font)
{
    char t[128] = "", sc[128] = "", a[128] = "", f[128] = "";
    const char *user = theme_user_file();
    if (*user)
        read_choice(user, t, sc, a, sizeof(t), f, sizeof(f));
    return write_choice(t, sc, a, font, NULL, NULL, NULL, NULL);
}

/* B14b: the editor's and terminal's font and colour scheme (THEME.INF's mono-font, colors) */
void theme_chosen_mono(char *font, size_t n, char *colors, size_t cn)
{
    choice_keys(theme_user_file(), font, n, colors, cn);
}

int theme_save_mono(const char *font, const char *colors)
{
    char t[128] = "", sc[128] = "", a[128] = "", f[128] = "";
    const char *user = theme_user_file();
    if (*user)
        read_choice(user, t, sc, a, sizeof(t), f, sizeof(f));
    return write_choice(t, sc, a, f, NULL, NULL, font ? font : "", colors ? colors : "");
}

/* N7j, D19: the person's input settings, ~/.config/gemx/INPUT.INF -- `dclick = 0..4`
 * (evnt_dclick's speed), `blink = yes|no` (the text cursor's) */
static const char *input_file(void)
{
    static char path[512];
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/INPUT.INF", home && *home ? home : "");
    return path;
}

int theme_input_choice(const char *key, int def)
{
    char line[256], *buf, *cur, *raw;
    int v = def;
    if (!(buf = read_whole(input_file())))
        return def;
    cur = buf;
    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq;
        snprintf(line, sizeof(line), "%s", raw);
        strip_comment(line);
        s = trim(line);
        if (!(eq = strchr(s, '=')))
            continue;
        *eq = 0;
        if (strcmp(trim(s), key) != 0)
            continue;
        char *val = trim(eq + 1);
        v = !strcmp(val, "yes") ? 1 : !strcmp(val, "no") ? 0 : atoi(val);
    }
    free(buf);
    return v;
}

int theme_save_input(int dclick, int blink)
{
    settings_dir();
    FILE *f = fopen(input_file(), "w");
    if (!f)
        return -1;
    fprintf(f, "# the mouse's and the keyboard's settings chosen in the Desktop (N7j)\n");
    fprintf(f, "dclick = %d\nblink = %s\n", dclick < 0 ? 0 : dclick > 4 ? 4 : dclick, blink ? "yes" : "no");
    return fclose(f) ? -1 : 0;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(((const struct theme_entry *)a)->name, ((const struct theme_entry *)b)->name);
}

int theme_list(const char *dir, struct theme_entry *out, int max)
{
    static struct theme t;
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;

    while (d && (e = readdir(d)) != NULL) {
        char path[512];
        size_t len = strlen(e->d_name);

        if (n >= max || len < 7 || len > 63 || strcasecmp(e->d_name + len - 6, ".theme") != 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (theme_load(path, &t) < 0)
            continue;
        /* A variant -- a theme naming its other self as its opposite
         * scheme's -- is chosen through that one, not listed beside it. */
        if (t.variant[1 - t.scheme][0] && t.scheme == THEME_SCHEME_DARK)
            continue;
        snprintf(out[n].name, sizeof(out[n].name), "%s", t.name);
        snprintf(out[n].label, sizeof(out[n].label), "%s", t.label[0] ? t.label : t.name);
        if (!t.label[0])
            out[n].label[0] = (char)toupper((unsigned char)out[n].label[0]);
        out[n].has[t.scheme] = 1;
        out[n].has[1 - t.scheme] = t.variant[1 - t.scheme][0] != 0;
        n++;
    }
    if (d)
        closedir(d);
    qsort(out, (size_t)n, sizeof(*out), by_name);
    return n;
}

const char *theme_base_name(const struct theme *t)
{
    if (t->scheme == THEME_SCHEME_DARK && t->variant[THEME_SCHEME_LIGHT][0])
        return t->variant[THEME_SCHEME_LIGHT];
    return t->name;
}

int theme_accent_count(void)
{
    return (int)(sizeof(accents) / sizeof(accents[0]));
}

const char *theme_accent_name(int i)
{
    return (i >= 0 && i < theme_accent_count()) ? accents[i].name : "";
}

struct theme_rgba theme_accent_rgb(int i)
{
    return rgb_of((i >= 0 && i < theme_accent_count()) ? accents[i].rgb : 0, 255);
}

int theme_accent_index(const struct theme *t)
{
    for (int i = 0; i < theme_accent_count(); i++) {
        struct theme_rgba c = theme_accent_rgb(i);

        if (c.r == t->accent.r && c.g == t->accent.g && c.b == t->accent.b)
            return i;
    }
    return -1;
}

const char *theme_scheme_name(int scheme)
{
    return scheme_names[scheme == THEME_SCHEME_DARK];
}

void theme_describe(const struct theme *t, char *out, int n)
{
    const struct theme_font_spec *u = &t->font[TF_UI], *m = &t->font[TF_MONO];
    char acc[32];

    if (t->accent_name[0] == '#')
        snprintf(acc, sizeof(acc), "%s", t->accent_name);
    else
        snprintf(acc, sizeof(acc), "%s #%02x%02x%02x", t->accent_name,
                 t->accent.r, t->accent.g, t->accent.b);
    snprintf(out, (size_t)n,
             "theme \"%s\" from %s, %d key(s)%s; ui %s weight %d%s %d pt = %d px, "
             "mono %s weight %d%s %d pt = %d px, hinting %s, antialias %s; "
             "scheme %s, accent %s",
             t->name, t->path[0] ? t->path : "the built-in defaults", t->keys,
             t->unknown ? " and some ignored" : "",
             u->family, u->weight, u->italic ? " italic" : "", u->points, theme_px(u->points),
             m->family, m->weight, m->italic ? " italic" : "", m->points, theme_px(m->points),
             t->hinting < 0 ? "fontconfig" :
             (const char *[]){ "none", "slight", "medium", "full" }[t->hinting],
             t->antialias < 0 ? "fontconfig" :
             (const char *[]){ "none", "grayscale", "subpixel" }[t->antialias],
             scheme_names[t->scheme], acc);
}

/* ------------------------------------------------------------------ */
/* B14b: the colour schemes, NAME.colors (theme.h) */

/* a scheme's file: a path as it is; a name the person's (~/.config/gemx/colors) else the system's; NULL "" or
 * "theme", which is no file */
static const char *colors_path(const char *scheme, char *path, size_t n)
{
    struct stat st;
    const char *home = getenv("HOME");
    if (!scheme || !*scheme || !strcasecmp(scheme, "theme"))
        return NULL;
    if (strchr(scheme, '/')) {
        snprintf(path, n, "%s", scheme);
        return path;
    }
    if (home && *home) {
        snprintf(path, n, "%s/%s/%s.colors", home, THEME_COLORS_USER, scheme);
        if (stat(path, &st) == 0)
            return path;
    }
    snprintf(path, n, "%s/%s.colors", THEME_COLORS_DIR, scheme);
    return path;
}

/* the value a scheme gives key, "" none (the files are small: read each time, a change seen at once) */
static void colors_value(const char *scheme, const char *key, char *out, size_t n)
{
    char path[512], line[256], *buf, *cur, *raw;
    out[0] = 0;
    if (!colors_path(scheme, path, sizeof(path)) || !(buf = read_whole(path)))
        return;
    cur = buf;
    while ((raw = next_line(&cur)) != NULL) {
        char *s, *eq;
        snprintf(line, sizeof(line), "%s", raw);
        strip_comment(line);
        s = trim(line);
        if (!(eq = strchr(s, '=')))
            continue;
        *eq = 0;
        if (strcasecmp(trim(s), key) == 0)
            snprintf(out, n, "%s", trim(eq + 1));
    }
    free(buf);
}

int theme_colors_get(const char *scheme, const char *key, struct theme_rgba *out)
{
    char v[64];
    colors_value(scheme, key, v, sizeof(v));
    return *v && parse_color(v, out) == 0;
}

void theme_colors_label(const char *scheme, char *out, size_t n)
{
    colors_value(scheme, "label", out, n);
    if (!*out) {
        const char *b = scheme && *scheme ? base_of(scheme) : "theme";
        snprintf(out, n, "%s", b);
        char *dot = strrchr(out, '.');
        if (dot && !strcmp(dot, ".colors"))
            *dot = 0;
        out[0] = (char)toupper((unsigned char)out[0]);
    }
}

int theme_colors_dark(const char *scheme)
{
    char v[16];
    colors_value(scheme, "dark", v, sizeof(v));
    return !strcasecmp(v, "yes") || !strcmp(v, "1") || !strcasecmp(v, "true");
}

/* the editor's and terminal's colours (theme.h).  Out of a scheme, the editor's are what Notepad drew before B14b:
 * the theme's window ground and ink, the line numbers a band of the ground toward the ink, the caret's line a faint
 * band toward the accent (the ink's where the accent is the ground's own), the selection a plainer one toward the
 * theme's selection, a light syntax set or a dark one */
static struct theme_rgba mix_rgba(struct theme_rgba a, struct theme_rgba b, int per_mille)
{
    struct theme_rgba c = a;
    c.r = (unsigned char)((a.r * (1000 - per_mille) + b.r * per_mille + 500) / 1000);
    c.g = (unsigned char)((a.g * (1000 - per_mille) + b.g * per_mille + 500) / 1000);
    c.b = (unsigned char)((a.b * (1000 - per_mille) + b.b * per_mille + 500) / 1000);
    c.a = 255;
    return c;
}

static int lum(struct theme_rgba c)                    /* its lightness, 0-255 (Rec. 709's weights) */
{
    return (2126 * c.r + 7152 * c.g + 722 * c.b) / 10000;
}

/* a moved toward b until its lightness is d from a's, but no further than most (per mille) of the way */
static struct theme_rgba toward(struct theme_rgba a, struct theme_rgba b, int d, int most)
{
    const int gap = abs(lum(a) - lum(b));
    const int f = gap > d ? d * 1000 / gap : 1000;
    return mix_rgba(a, b, f < most ? f : most);
}

void theme_colors_resolve(const struct theme *t, const char *scheme, struct theme_colors *c)
{
    static const unsigned light[8] = { 0x008000, 0x0000c0, 0x0000c0, 0xa02000, 0x800080, 0x806000, 0, 0xc00000 };
    static const unsigned dark[8] = { 0x6a9955, 0x569cd6, 0x569cd6, 0xce9178, 0xc586c0, 0xd7ba7d, 0, 0xf46c6c };
    static const unsigned pc[16] = { 0x000000, 0xaa0000, 0x00aa00, 0xaa5500, 0x0000aa, 0xaa00aa, 0x00aaaa, 0xaaaaaa,
                                     0x555555, 0xff5555, 0x55ff55, 0xffff55, 0x5555ff, 0xff55ff, 0x55ffff, 0xffffff };
    static const char *const syntax[8] = { "syntax.comment", "syntax.keyword", "syntax.type", "syntax.string",
                                           "syntax.number", "syntax.preprocessor", "syntax.operator", "syntax.error" };
    struct theme_rgba *const syn[8] = { &c->comment, &c->keyword, &c->type, &c->string, &c->number,
                                        &c->preprocessor, &c->operator_, &c->error };
    char key[24];
    memset(c, 0, sizeof(*c));
    c->ground = t->color[TC_WINDOW], c->ink = t->color[TC_INK];
    c->ground.a = c->ink.a = 255;
    theme_colors_get(scheme, "editor.ground", &c->ground);
    theme_colors_get(scheme, "editor.ink", &c->ink);
    c->dark = lum(c->ground) < 128;
    struct theme_rgba accent = t->color[TC_ACCENT];
    if (abs(lum(accent) - lum(c->ground)) < 24)
        accent = c->ink;
    c->caret = c->ink;
    c->margin = mix_rgba(c->ground, c->ink, c->dark ? 120 : 90);
    c->margin_ink = mix_rgba(c->ground, c->ink, 625);
    c->caretline = toward(c->ground, accent, c->dark ? 18 : 11, c->dark ? 100 : 120);
    c->selection = toward(c->ground, t->color[TC_SELECTION], c->dark ? 56 : 63, c->dark ? 450 : 1000);
    theme_colors_get(scheme, "editor.caret", &c->caret);
    theme_colors_get(scheme, "editor.caretline", &c->caretline);
    theme_colors_get(scheme, "editor.selection", &c->selection);
    theme_colors_get(scheme, "editor.margin", &c->margin);
    theme_colors_get(scheme, "editor.margin-ink", &c->margin_ink);
    for (int k = 0; k < 8; k++) {
        *syn[k] = k == 6 ? mix_rgba(c->ink, c->ground, 250) : rgb_of((c->dark ? dark : light)[k], 255);
        theme_colors_get(scheme, syntax[k], syn[k]);
    }
    c->term_ground = rgb_of(0xffffff, 255), c->term_ink = rgb_of(0x000000, 255);
    theme_colors_get(scheme, "term.ground", &c->term_ground);
    theme_colors_get(scheme, "term.ink", &c->term_ink);
    c->term_cursor = c->term_ink;
    c->term_cursor_set = (unsigned char)theme_colors_get(scheme, "term.cursor", &c->term_cursor);
    c->term_selection = toward(c->term_ground, c->term_ink, 63, 1000);
    theme_colors_get(scheme, "term.selection", &c->term_selection);
    for (int k = 0; k < 16; k++) {
        c->term[k] = rgb_of(pc[k], 255);
        snprintf(key, sizeof(key), "term.color%d", k);
        theme_colors_get(scheme, key, &c->term[k]);
    }
}

static int by_scheme(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

int theme_colors_list(char (*names)[32], int max)
{
    char dirs[2][512];
    const char *home = getenv("HOME");
    int n = 0;
    if (max <= 0)
        return 0;
    snprintf(names[n++], 32, "theme");                  /* the theme's own look first */
    snprintf(dirs[0], sizeof(dirs[0]), "%s/%s", home && *home ? home : "/nonexistent", THEME_COLORS_USER);
    snprintf(dirs[1], sizeof(dirs[1]), "%s", THEME_COLORS_DIR);
    for (int k = 0; k < 2; k++) {
        DIR *d = opendir(dirs[k]);
        struct dirent *e;
        while (d && (e = readdir(d)) != NULL && n < max) {
            size_t len = strlen(e->d_name);
            char name[32];
            int seen = 0;
            if (len < 8 || len - 7 >= sizeof(name) || strcmp(e->d_name + len - 7, ".colors"))
                continue;
            snprintf(name, sizeof(name), "%.*s", (int)(len - 7), e->d_name);
            for (int i = 0; i < n; i++)
                seen |= !strcmp(names[i], name);        /* the person's of a name over the system's */
            if (!seen)
                snprintf(names[n++], 32, "%s", name);
        }
        if (d)
            closedir(d);
    }
    qsort(names + 1, (size_t)(n - 1), sizeof(names[0]), by_scheme);
    return n;
}

void theme_dump(const struct theme *t, void (*line)(const char *, void *), void *arg)
{
    char buf[160];

    snprintf(buf, sizeof(buf), "theme = %s", t->name);
    line(buf, arg);
    if (t->label[0]) {
        snprintf(buf, sizeof(buf), "label = %s", t->label);
        line(buf, arg);
    }
    snprintf(buf, sizeof(buf), "scheme = %s", scheme_names[t->scheme]);
    line(buf, arg);
    snprintf(buf, sizeof(buf), "accent = #%02x%02x%02x", t->accent.r, t->accent.g, t->accent.b);
    line(buf, arg);
    if (t->colors[0]) {                         /* B14b: the person's colour scheme */
        snprintf(buf, sizeof(buf), "colors = %s", t->colors);
        line(buf, arg);
    }
    for (int s = 0; s < 2; s++)
        if (t->variant[s][0]) {
            snprintf(buf, sizeof(buf), "variant.%s = %s", scheme_names[s], t->variant[s]);
            line(buf, arg);
        }
    for (int f = 0; f < TF_COUNT; f++) {
        const struct theme_font_spec *s = &t->font[f];
        const char *w = "";

        for (size_t i = 0; i < sizeof(weights) / sizeof(weights[0]); i++)
            if (weights[i].weight == s->weight && s->weight != 80)
                w = weights[i].word;
        snprintf(buf, sizeof(buf), "font.%s = %s%s%s%s %d", font_names[f], s->family,
                 *w ? " " : "", w, s->italic ? " Italic" : "", s->points);
        line(buf, arg);
    }
    for (int c = 0; c < TC_COUNT; c++) {
        const struct theme_rgba *k = &t->color[c];

        if (k->a == 255)
            snprintf(buf, sizeof(buf), "color.%s = #%02x%02x%02x", color_names[c], k->r, k->g, k->b);
        else
            snprintf(buf, sizeof(buf), "color.%s = #%02x%02x%02x%02x", color_names[c],
                     k->r, k->g, k->b, k->a);
        line(buf, arg);
    }
    for (int m = 0; m < TM_COUNT; m++) {
        snprintf(buf, sizeof(buf), "metric.%s = %d", metric_names[m], t->metric[m]);
        line(buf, arg);
    }
}
