/* GemX -- the GEM Desktop, DESKTOP.PRG: the bare-metal edition's (G6b, design.md D54,
 * D58, D59, D72) on its GEMDOS (doc/aarch64.md, C9b5).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * C9b5a: what the bare-metal edition's DOS gave it, its way -- its folders C:\SYSTEM's
 * (C12: its bundle /System/GEM/libexec/Desktop.gbx, its icons in RESOURCE\ICONS, its
 * words in LOCALE; the console window's Console.gbx in /Applications), its test block the shared
 * memory DESKTOP (gemsys.h), a program's kind read from its file (an ELF
 * that needs AES.SLB runs under GEM; the ST's, /Applications68K's, in the
 * console window), names and paths as long as GEMDOS's (NAME_MAX,
 * PATH_MAX), a long command line as MagiC's shel_write takes it (0xFF, then
 * the line).  An application is installed or removed when the person says
 * so here: the bare-metal edition has no maintenance mode.  No DOS: no .EXE, .COM, .BAT,
 * code pages, country.  The network's details, sound and printers wait for
 * their parts of the system (C9d, C9f); the keyboard's layouts, the
 * region's formats and the Desktop's own languages are C9b5c's.
 *
 * DESKTOP [/T] [/H:folder]
 *
 * GEM.PRG starts it when it is given no program.  It takes the desktop
 * (wind_set(0, WF_NEWDESK)) and its work area, the dock below it (D59):
 * GEM.PRG fills the desktop's ground and asks it to draw the rest
 * (WM_REDRAW for window 0), and a press on the desktop is its own.
 *
 * G6b1: the menu bar, its first title Desk (D123); the desktop's icons
 * (C9b5d2: the Desktop's, DESKTOP.INF's -- drives, the trash, shortcuts, at
 * cells of a grid); a drive or folder opened in a window of icons, TOS's -- a
 * folder in it gone into in the same window, the closer going back up; a
 * click selecting, Shift adding, a double-click opening; a GEM program
 * started beside it (shel_write) in its own folder; the dock, 42 pixels
 * high, its icons (32 pixels) centred, the Desktop's the π, named under the mouse, a click on
 * it bringing the desktop's windows above the applications'.  G6b2: the
 * dock's second icon, COMMAND.PRG, a console window (CONSOLE.PRG) of its
 * own; a DOS or TOS program opened runs in one, kept for a key at its end.
 *
 * G6b4: icons dragged -- onto a window, a folder or a drive: moved on the
 * same drive, copied onto another (Control copies always); onto the trash,
 * moved into the user's Trash folder, which the trash's icon opens and
 * File/Empty trash empties; onto the desktop's free space, the desktop's
 * icons moved and a window's made shortcuts (C9b5d2).
 *
 * G6b3: programs -- a double-click running one; the dock's applications
 * from the user's DESKTOP.INF (DOCK= a program), each marked while it
 * runs, a click on a running one bringing its windows up.  A program runs
 * as the system says it is (241h): under GEM if it uses the AES, else in
 * a console window kept for a key at its end.  C9b5d3: no application
 * folders and no notes in programs, as the user asked -- any .PRG is a
 * program, and Install application (DESKTOP.INF) says what it opens.
 *
 * C9b5d: the menu bar is the Desktop's (desk/desk_rsc.c), its preferences
 * and View's choices kept as the Desktop keeps them, in the #E line of
 * ~/.config/gemx/DESKTOP.INF -- the ST's own name for the file (the user's); Settings' Desktop page is its Set preferences.  File > Shut
 * down ends GEM and switches the computer off (shel_write's complete shutdown).
 *
 * /H:folder is the user's folder (else HOME, else /); /T keeps
 * where it drew what, and what it did, in "*DESKTOP" (deskshm.h) for its
 * gate, and ends when the gate says so.
 */
#include "desktop_i.h"

short ap, vh, sw, sh;
GRECT work, dockr;                   /* the windows' area; the dock's strip */
static char home[PBUF];
char trash_dir[PBUF];struct desk_shm *T;
static long session;                        /* 0 the machine's own desktop; 1-7 a remote one (D70) */

struct item dicons[DESK_ICONS + 8];
int nd;
struct fwin win[MAXWIN];
short order[MAXWIN];                 /* its windows, the last topped first */
int norder;
int view_text;
int sort_key;
struct desk_prefs prefs = { 1, 1, 1, 0, 1, 2, 0, 1, 0, 0 };

void deskinf_read_from(const char *path)
{
    FILE *f = fopen(path, "r");
    char l[256];
    while (f && fgets(l, sizeof(l), f)) {
        unsigned e1, e2, e3, e4, e5;
        if (sscanf(l, "#E %x %x %x %x %x", &e1, &e2, &e3, &e4, &e5) != 5)
            continue;
        view_text = (e1 & 0x80) != 0;                           /* INF_E1_VIEWTEXT */
        sort_key = (int)((e1 & 0x60) >> 5);                     /* INF_E1_SORTMASK */
        prefs.confdel = (e1 & 0x10) != 0;                       /* INF_E1_CONFDEL */
        prefs.confcpy = (e1 & 0x08) != 0;                       /* INF_E1_CONFCPY */
        prefs.dclick = (int)(e1 & 0x07);
        prefs.confovwr = (e2 & 0x10) == 0;                      /* INF_E2_ALLOWOVW, backwards as it says */
        prefs.e3 = (unsigned char)e3, prefs.e4 = (unsigned char)e4;
        prefs.nosort = (e5 & 0x80) != 0;                        /* INF_E5_NOSORT */
        prefs.fit = (e5 & 0x10) == 0;                           /* INF_E5_NOSIZE */
        prefs.defdir_window = (e5 & 0x40) == 0;                 /* INF_E5_APPDIR */
        prefs.defpass_full = (e5 & 0x20) != 0;                  /* INF_E5_ISFULL */
    }
    if (f)
        fclose(f);
}

static void deskinf_read(void)
{
    deskinf_read_from(DESK_INF);
}

/* the #E line as the preferences are now */
const char *deskinf_e_line(void)
{
    static char e[64];
    snprintf(e, sizeof(e), "#E %02X %02X %02X %02X %02X\r\n",
             (view_text ? 0x80 : 0) | (sort_key & 3) << 5 | (prefs.confdel ? 0x10 : 0) | (prefs.confcpy ? 0x08 : 0)
             | (prefs.dclick & 7),
             0x80 | 0x40 | 0x20 | (prefs.confovwr ? 0 : 0x10),  /* INF_E2_DEFAULT's: blitter, _IDT's formats */
             prefs.e3, prefs.e4,
             (prefs.nosort ? 0x80 : 0) | (prefs.defdir_window ? 0 : 0x40) | (prefs.defpass_full ? 0x20 : 0)
             | (prefs.fit ? 0 : 0x10));
    return e;
}

/* the #E line written, the file's other lines kept (the desktop's own, Save desktop's, come with its icons) */
void deskinf_write(void)
{
    char *keep = NULL;
    const char *e = deskinf_e_line();
    size_t nkeep = 0;
    FILE *f = fopen(DESK_INF, "r");
    char l[512];
    while (f && fgets(l, sizeof(l), f)) {
        if (!strncmp(l, "#E", 2))
            continue;
        size_t n = strlen(l);
        char *more = realloc(keep, nkeep + n + 1);
        if (!more)
            break;
        keep = more;
        memcpy(keep + nkeep, l, n + 1);
        nkeep += n;
    }
    if (f)
        fclose(f);
    f = fopen(DESK_INF, "w");
    if (f) {
        fputs(e, f);                                /* the Desktop's #E is in its first 300 bytes */
        if (keep)
            fputs(keep, f);
        fclose(f);
    }
    free(keep);
}

/* a name matches a mask: * any run, ? any one, case not minded (GEMDOS's names) */
int wild(const char *m, const char *s)
{
    if (!strcmp(m, "*") || !strcmp(m, "*.*"))
        return 1;
    for (; *m; m++, s++) {
        if (*m == '*') {
            for (const char *t = s;; t++) {
                if (wild(m + 1, t))
                    return 1;
                if (!*t)
                    return 0;
            }
        }
        if (!*s || (*m != '?' && toupper((unsigned char)*m) != toupper((unsigned char)*s)))
            return 0;
    }
    return !*s;
}

/* the Desktop's confirmations: 1 to go on */
int confirm_copy(int n)
{
    char a[160];
    snprintf(a, sizeof(a), ngettext("[2][Copy %d item?][Cancel|Copy]", "[2][Copy %d items?][Cancel|Copy]",
                                    (unsigned long)n), n);
    return form_alert(2, a) == 2;
}

int confirm_delete(int n)
{
    char a[160];
    snprintf(a, sizeof(a), ngettext("[2][Put %d item in the trash?][Cancel|Delete]",
                                    "[2][Put %d items in the trash?][Cancel|Delete]", (unsigned long)n), n);
    return form_alert(2, a) == 2;
}

short wcell_h(void)                  /* what a window's row of cells takes */
{
    return view_text ? ROW_H : CELL_H;
}

struct desk_dock dock[MAXDOCK];
int nkept;                           /* the π, the Assistant, the console and the kept ones; the running others after */
struct desk_run run[MAXDOCK];
int nrun;
int no_label = -1;                   /* the icon just clicked: no name over it until left */
uint32_t terminal_px[32 * 32];       /* the console's, the theme's TERMINAL */
char console_app[64];                /* Console.prg: /Applications/Console.gbx's (C12) */
int ndock;
GRECT panel;
int hover = -1;
struct desk_label label;

/* ---- small things -------------------------------------------------------------------- */

/* a, b and c one after the other in out, cut to fit (out may be a) */
void join(char *out, size_t n, const char *a, const char *b, const char *c)
{
    if (!out)
        return;
    size_t k = out == a ? strnlen(out, n - 1) : 0;
    const char *parts[3] = { out == a ? "" : a, b, c };
    for (int j = 0; j < 3; j++)
        for (const char *p = parts[j]; *p && k + 1 < n; p++)
            out[k++] = *p;
    out[k] = 0;
}


int isect(GRECT a, GRECT b, GRECT *out)
{
    short x0 = a.g_x > b.g_x ? a.g_x : b.g_x, y0 = a.g_y > b.g_y ? a.g_y : b.g_y;
    short x1 = a.g_x + a.g_w < b.g_x + b.g_w ? a.g_x + a.g_w : b.g_x + b.g_w;
    short y1 = a.g_y + a.g_h < b.g_y + b.g_h ? a.g_y + a.g_h : b.g_y + b.g_h;
    if (x1 <= x0 || y1 <= y0)
        return 0;
    *out = (GRECT){ x0, y0, (short)(x1 - x0), (short)(y1 - y0) };
    return 1;
}

int in(GRECT r, short x, short y)
{
    return x >= r.g_x && y >= r.g_y && x < r.g_x + r.g_w && y < r.g_y + r.g_h;
}

void clip(GRECT r)
{
    short c[4] = { r.g_x, r.g_y, (short)(r.g_x + r.g_w - 1), (short)(r.g_y + r.g_h - 1) };
    vs_clip(vh, 1, c);
}

void box_fill(GRECT r, short pen, short interior, short style)
{
    short p[4] = { r.g_x, r.g_y, (short)(r.g_x + r.g_w - 1), (short)(r.g_y + r.g_h - 1) };
    vsf_color(vh, pen);
    vsf_interior(vh, interior);
    vsf_style(vh, style);
    vsf_perimeter(vh, 0);
    vr_recfl(vh, p);
}

void put_rect(struct desk_rect *d, GRECT r)
{
    d->x = r.g_x, d->y = r.g_y, d->w = r.g_w, d->h = r.g_h;
}

/* The names under icons are in the system font at its size, Noto Sans 10pt
 * (D53), as the AES's own text: its id on our workstation, found by name as
 * the AES finds it (font 1 if it is not there). */
static short label_font(void)
{
    static short id = -1;
    if (id >= 0)
        return id;
    id = 1;
    short n = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (!strncmp(name, "Noto Sans", 9) && !strstr(name, "Bold")) {
            id = f;
            break;
        }
    }
    return id;
}

static short label_width(const char *s)
{
    short cw, ch, bw, bh, ext[8];
    vst_font(vh, label_font());
    vst_point(vh, 10, &cw, &ch, &bw, &bh);
    vqt_extent(vh, (char *)s, ext);
    return ext[2];
}

/* 2026-11-11: the name under a desktop icon, on the desktop itself in the theme's desktop-text colour
 * (white on TOS4's muted ST green), not GEM's black in a white box; chosen: a box of desktop-text, the name in the
 * desktop's colour.  x, y the icon's cell; c the clip */
void desk_label(const char *s, short x, short y, int sel, GRECT c)
{
    GRECT b = { (short)(x + 2), (short)(y + TEXT_Y), TEXT_W, TEXT_H }, a;
    short d, w = label_width(s);
    if (!isect(b, c, &a))
        return;
    clip(a);
    short tx = (short)(x + 2 + (TEXT_W - w) / 2);
    if (sel)
        box_fill((GRECT){ (short)(tx - 3), (short)(y + TEXT_Y), (short)(w + 6), TEXT_H }, LOOK_PEN(TC_DESKTOP_TEXT),
                 FIS_SOLID, 0);
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, sel ? LOOK_PEN(TC_DESKTOP) : LOOK_PEN(TC_DESKTOP_TEXT));
    vst_alignment(vh, 0, 5, &d, &d);                /* left, the cell's top */
    v_gtext(vh, tx, (short)(y + TEXT_Y + 1), (char *)s);
    vst_alignment(vh, 0, 0, &d, &d);
    vswr_mode(vh, MD_REPLACE);
    vs_clip(vh, 0, (short[4]){ 0 });
}

/* the name under an icon: as much of it as fits the cell, then an ellipsis */
void short_name(const char *s, char *out, size_t n)
{
    size_t len = strlen(s);
    if (len < n) {
        memcpy(out, s, len + 1);
        if (label_width(out) <= TEXT_W - 2)
            return;
    }
    size_t k = len < n - 4 ? len : n - 4;
    for (;;) {
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80)    /* a character's first byte */
            k--;
        memcpy(out, s, k);
        memcpy(out + k, "\xE2\x80\xA6", 4);                       /* ... */
        if (k == 0 || label_width(out) <= TEXT_W - 2)
            return;
        k--;
    }
}

const char *ext_of(const char *name)
{
    const char *d = strrchr(name, '.');
    return d ? d + 1 : "";
}

short kind_of(const char *name, int folder)
{
    if (folder)
        return ICON_FOLDER;
    const char *e = ext_of(name);
    static const char *const progs[] = { "PRG", "APP", "GTP", "TOS", "TTP" };
    for (size_t k = 0; k < sizeof(progs) / sizeof(progs[0]); k++)
        if (!strcasecmp(e, progs[k]))
            return ICON_PROGRAM;
    return ICON_FILE;
}

/* ---- the icon theme ------------------------------------------------------------------ */

/* a theme is a folder of .ICO files (icofile.h), named by what each is for (the Desktop's own
 * resources, C12: /System/GEM/libexec/Desktop.gbx/RESOURCE/ICONS/TANGO2/, Tango2's, the default; TANGO\, Tango's); one that is
 * not there is drawn in GEM's one colour, from icons.h */
const char *const icon_file[ICONS] = { "FLOPPY", "DISK", "RAM", "SYSTEM", "CARD", "FOLDER", "FILE",
                                               "PROGRAM", "TRASH", "TRASHFUL" };
#define IH      18

OBJECT menu[NMENU];
char s_file[48], s_view[48], s_name[48], s_options[48], s_line[] = "-----------------------------";
char mtext[NMENU][96];             /* an item's words, UTF-8, and its key */

/* an item: its object, its words (translated where used; none for a line), its key, its name for the gate,
 * and whether it is greyed for now */
struct mitem_def { short id; const char *words, *key, *gate; unsigned char later; };

static const struct mitem_def m_desk[] = {
    { I_ABOUT, N_("Desktop info\xE2\x80\xA6"), NULL, "about", 0 },
    { I_SYSINFO, N_("System Info\xE2\x80\xA6"), NULL, "sysinfo", 0 },     /* the computer's hardware (the user's, 2026-12-09) */
    { I_LINE, NULL, NULL, NULL, 0 },
};
static const struct mitem_def m_file[] = {
    { I_OPEN, N_("Open"), NULL, "open", 0 },
    { I_SHOWC, N_("Show contents"), NULL, "showcontents", 0 },     /* a bundle's folder (C12) */
    { I_HATARI, N_("Run in Hatari"), NULL, "hatari", 0 },         /* an Atari game's disk or program (X15c) */
    { I_INFO, N_("Info/Rename\xE2\x80\xA6"), "Alt+I", "info", 0 },
    { I_SEARCH, N_("Search\xE2\x80\xA6"), NULL, "search", 0 },
    /* X25b: the contacts, events, reminders and notes (libpim's one search): Find.gbx, pimui's window */
    { I_FINDALL, N_("Find everywhere\xE2\x80\xA6"), NULL, "findall", 0 },
    { I_COMPRESS, N_("Compress"), NULL, "compress", 0 },          /* the selected into a .zip beside them */
    { I_LINE1, NULL, NULL, NULL, 0 },
    { I_NEWF, N_("New folder\xE2\x80\xA6"), NULL, "newfolder", 0 },
    { I_CLOSE, N_("Close folder"), NULL, "closefolder", 0 },
    { I_CLOSEW, N_("Close top window"), "^W", "closewindow", 0 },
    { I_CYCLE, N_("Cycle windows"), NULL, "cycle", 0 },
    { I_SELALL, N_("Select all items"), NULL, "selectall", 0 },
    { I_MASK, N_("Set file mask\xE2\x80\xA6"), NULL, "mask", 0 },
    { I_LINE2, NULL, NULL, NULL, 0 },
    { I_DELETE, N_("Delete\xE2\x80\xA6"), "Del", "delete", 0 },
    { I_LINE3, NULL, NULL, NULL, 0 },
    { I_COMMANDS, N_("Enter Commands"), "Alt+C", "console", 0 },
    { I_LOGOUT, N_("Log out"), NULL, "logout", 0 },          /* N11c: the login form again */
    { I_SHUTDOWN, N_("Shut down"), NULL, "shutdown", 0 },
    { I_LINE4, NULL, NULL, NULL, 0 },
    { I_EMPTY, N_("Empty trash"), NULL, "emptytrash", 0 },
};
static const struct mitem_def m_view[] = {
    { I_VICONS, N_("Show as icons"), "Alt+S", "icons", 0 },
    { I_VTEXT, N_("Show as text"), "Alt+X", "text", 0 },
    { I_LINE5, NULL, NULL, NULL, 0 },
    { I_BYNAME, N_("Sort by name"), "Alt+N", "byname", 0 },
    { I_BYTYPE, N_("Sort by type"), "Alt+P", "bytype", 0 },
    { I_BYSIZE, N_("Sort by size"), "Alt+Z", "bysize", 0 },
    { I_BYDATE, N_("Sort by date"), "Alt+T", "bydate", 0 },
    { I_NOSORT, N_("No sort"), NULL, "nosort", 0 },
    { I_LINE6, NULL, NULL, NULL, 0 },
    { I_FIT, N_("Size to fit"), NULL, "fit", 0 },
    { I_LINE7, NULL, NULL, NULL, 0 },
    { I_BACKGRND, N_("Set background\xE2\x80\xA6"), NULL, "background", 0 },
};
static const struct mitem_def m_options[] = {
    { I_IICON, N_("Install icon\xE2\x80\xA6"), NULL, "installicon", 0 },
    { I_IAPP, N_("Install application\xE2\x80\xA6"), NULL, "installapp", 0 },
    { I_IDEV, N_("Install devices"), NULL, "installdevices", 0 },
    { I_RICON, N_("Remove desktop icon"), NULL, "removeicon", 0 },
    { I_LINE8, NULL, NULL, NULL, 0 },
    { I_PREFS, N_("Set preferences\xE2\x80\xA6"), NULL, "preferences", 0 },
    { I_CONFIG, N_("Desktop configuration\xE2\x80\xA6"), NULL, "configuration", 0 },
    { I_RES, N_("Change resolution\xE2\x80\xA6"), NULL, "resolution", 0 },
    { I_LINE9, NULL, NULL, NULL, 0 },
    { I_READINF, N_("Read .INF file\xE2\x80\xA6"), NULL, "readinf", 0 },
    { I_SAVE, N_("Save desktop\xE2\x80\xA6"), NULL, "save", 0 },
};
#define NDEF(a)         ((int)(sizeof(a) / sizeof(a[0])))

static void item_text(char *out, size_t n, const char *words, const char *key)
{
    if (key && key[0])
        snprintf(out, n, "  %s   %s", words, key);
    else
        snprintf(out, n, "  %s", words);
}

/* a menu's words in the person's language (G7b): a title's between blanks, an item's after two */
void menu_words(void)
{
    snprintf(s_file, sizeof(s_file), " %s ", _("File"));
    snprintf(s_view, sizeof(s_view), " %s ", _("View"));
    snprintf(s_options, sizeof(s_options), " %s ", _("Options"));
    snprintf(s_name, sizeof(s_name), " %s ", "Desk");       /* GEM.PRG puts it there: GEM's Desk, untranslated (D123) */
    const struct mitem_def *lists[4] = { m_desk, m_file, m_view, m_options };
    const int counts[4] = { NDEF(m_desk), NDEF(m_file), NDEF(m_view), NDEF(m_options) };
    for (int b = 0; b < 4; b++)
        for (int k = 0; k < counts[b]; k++)
            if (lists[b][k].words)
                item_text(mtext[lists[b][k].id], sizeof(mtext[0]), _(lists[b][k].words), lists[b][k].key);
}

/* a drop-down box from its list, at x: as wide as its widest item, each item a row of it */
static void menu_box(short box, short next, const struct mitem_def *l, int n, short x)
{
    short w = 160;
    for (int k = 0; k < n; k++)
        if (l[k].words && aes_text_width(mtext[l[k].id]) + 16 > w)
            w = (short)(aes_text_width(mtext[l[k].id]) + 16);
    menu[box] = (OBJECT){ next, l[0].id, l[n - 1].id, G_BOX, 0, 0, { .index = 0xFF1100 }, x, 0, w, (short)(n * IH) };
    for (int k = 0; k < n; k++) {
        short id = l[k].id;
        unsigned short state = !l[k].words || l[k].later ? OS_DISABLED : 0;
        menu[id] = (OBJECT){ k + 1 < n ? l[k + 1].id : box, -1, -1, G_STRING, 0, state,
                             { .free_string = l[k].words ? mtext[id] : s_line }, 0, (short)(k * IH), w, IH };
    }
}

/* View's ticks: icons or text, the sort chosen, No sort, Size to fit */
void view_marks(void)
{
    menu_icheck(menu, I_VICONS, view_text ? 0 : 1);
    menu_icheck(menu, I_VTEXT, view_text ? 1 : 0);
    menu_icheck(menu, I_BYNAME, !prefs.nosort && sort_key == SORT_NAME);
    menu_icheck(menu, I_BYTYPE, !prefs.nosort && sort_key == SORT_TYPE);
    menu_icheck(menu, I_BYSIZE, !prefs.nosort && sort_key == SORT_SIZE);
    menu_icheck(menu, I_BYDATE, !prefs.nosort && sort_key == SORT_DATE);
    menu_icheck(menu, I_NOSORT, prefs.nosort);
    menu_icheck(menu, I_FIT, prefs.fit);
}

/* where an object of the bar is on the screen */
static struct desk_rect menu_rect(short i)
{
    short x, y;
    objc_offset(menu, i, &x, &y);
    return (struct desk_rect){ x, y, menu[i].ob_width, menu[i].ob_height };
}

void menu_make(void)
{
    menu_words();
    /* GEM.PRG's bar starts with the program's name at 4, the Desktop's "Desk" (D123): this title is that
     * one, as wide as it makes it, so the others lie where they are drawn (D83) */
    short nx = 4, nw = (short)(aes_text_width(s_name) + 2);
    short fx = (short)(nx + nw), fw = (short)(aes_text_width(s_file) + 2), vx = (short)(fx + fw),
          vw = (short)(aes_text_width(s_view) + 2), ox = (short)(vx + vw),
          ow = (short)(aes_text_width(s_options) + 2);      /* each as wide as its words: no gaps (D104) */
    memset(menu, 0, sizeof(menu));
    menu[M_ROOT] = (OBJECT){ -1, M_BAR, M_SCREEN, G_IBOX, 0, 0, { .index = 0 }, 0, 0, sw, sh };
    menu[M_BAR] = (OBJECT){ M_SCREEN, M_ACTIVE, M_ACTIVE, G_BOX, 0, 0, { .index = 0x1100 }, 0, 0, sw, 19 };
    menu[M_ACTIVE] = (OBJECT){ M_BAR, T_DESK, T_OPTIONS, G_IBOX, 0, 0, { .index = 0 }, 0, 0, sw, 19 };
    menu[T_DESK] = (OBJECT){ T_FILE, -1, -1, G_TITLE, 0, 0, { .free_string = s_name }, nx, 1, nw, 17 };
    menu[T_FILE] = (OBJECT){ T_VIEW, -1, -1, G_TITLE, 0, 0, { .free_string = s_file }, fx, 1, fw, 17 };
    menu[T_VIEW] = (OBJECT){ T_OPTIONS, -1, -1, G_TITLE, 0, 0, { .free_string = s_view }, vx, 1, vw, 17 };
    menu[T_OPTIONS] = (OBJECT){ M_ACTIVE, -1, -1, G_TITLE, 0, 0, { .free_string = s_options }, ox, 1, ow, 17 };
    menu[M_SCREEN] = (OBJECT){ M_ROOT, B_DESK, B_OPTIONS, G_IBOX, 0, 0, { .index = 0 }, 0, 19, sw,
                               (short)(sh - 19) };
    menu_box(B_DESK, B_FILE, m_desk, NDEF(m_desk), nx);
    menu_box(B_FILE, B_VIEW, m_file, NDEF(m_file), fx);
    menu_box(B_VIEW, B_OPTIONS, m_view, NDEF(m_view), vx);
    menu_box(B_OPTIONS, M_SCREEN, m_options, NDEF(m_options), ox);
    menu[I_SAVE].ob_flags |= OF_LASTOB;
    /* made again (AP_LANG): the bar's new words, the bar not taken from a program whose bar is shown */
    static int shown;
    menu_bar(menu, shown ? MENU_CHANGED : MENU_SHOW);
    shown = 1;
    view_marks();
    if (T) {
        T->title = menu_rect(T_DESK);                       /* Desk (D123) */
        T->about = menu_rect(I_ABOUT);
        T->file = menu_rect(T_FILE);
        T->options = menu_rect(T_OPTIONS);
        T->appear_item = menu_rect(I_BACKGRND);
        T->settings_item = menu_rect(I_PREFS);
        T->queue_item = (struct desk_rect){ 0, 0, 0, 0 };   /* Settings' Printers page has it (C9b5d) */
        T->view = menu_rect(T_VIEW);
        snprintf(T->menu_file, sizeof(T->menu_file), "%s", s_file);      /* its words now (D105) */
        /* the gates' map of the bar: each title and item, by a name of its own (C9b5d) */
        static const struct { short id; const char *gate; } titles[] = {
            { T_DESK, "desk" }, { T_FILE, "file" }, { T_VIEW, "view" }, { T_OPTIONS, "options" } };
        for (int k = 0; k < 4; k++) {
            struct desk_rect r = menu_rect(titles[k].id);
            printf("DESKTOP: menu %s at %d,%d %dx%d\n", titles[k].gate, r.x, r.y, r.w, r.h);
        }
        const struct mitem_def *lists[4] = { m_desk, m_file, m_view, m_options };
        const int counts[4] = { NDEF(m_desk), NDEF(m_file), NDEF(m_view), NDEF(m_options) };
        for (int b = 0; b < 4; b++)
            for (int k = 0; k < counts[b]; k++)
                if (lists[b][k].gate) {
                    struct desk_rect r = menu_rect(lists[b][k].id);
                    printf("DESKTOP: menu %s at %d,%d %dx%d\n", lists[b][k].gate, r.x, r.y, r.w, r.h);
                }
        fflush(stdout);
    }
}

/* Desk > About: GemX's mascot, the space bee of the boot screen (2026-12-11, 64x64; else the busy bee, its mark of
 * 2026-11-11, each pixel doubled), the version (<gemxsys.h>'s,
 * version.mk's), and the projects GemX is based on -- its CREDITS -- behind Credits */
void about(void)
{
    static char line1[64], line2[96], line3[96];
    static uint32_t big[64 * 64];
    const uint32_t *mascot = spacebee_px(64), *bee = mascot ? NULL : bee_px();
    if (T)
        T->about_shown = 1;
    snprintf(line1, sizeof(line1), "GemX");
    snprintf(line2, sizeof(line2), _("Version %s, revision %s"), ot_version(), ot_revision());
    snprintf(line3, sizeof(line3), "%s", _("The GEM Desktop on the Linux kernel"));
    short w = 400, h = 140, x, y, bw, bh;
    ndlg = 0;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = line1 }, 96, 22, 280, 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = line2 }, 96, 46, 290, 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = line3 }, 96, 70, 290, 18);
    dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = _("Credits") },
           (short)(w - 196), (short)(h - 36), 88, 24);
    short ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                      (OBSPEC){ .free_string = _("OK") }, (short)(w - 100), (short)(h - 36), 84, 24);
    form_center(dlg, &x, &y, &bw, &bh);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    if (mascot || bee) {
        if (!mascot)
            for (int j = 0; j < 64; j++)
                for (int i = 0; i < 64; i++)
                    big[j * 64 + i] = bee[(j / 2) * 32 + i / 2];
        wind_update(BEG_UPDATE);
        graf_mouse(M_OFF, NULL);
        draw_image(mascot ? mascot : big, 64, 64, (short)(dlg[0].ob_x + 18), (short)(dlg[0].ob_y + 20));
        graf_mouse(M_ON, NULL);
        wind_update(END_UPDATE);
    }
    printf("DESKTOP: about: %s; %s; %s\n", line2, line3, mascot ? "the space bee" : bee ? "the bee" : "no bee");
    fflush(stdout);
    short b = (short)(form_do(dlg, 0) & 0x7FFF);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    if (T)
        T->about_shown = 2;
    if (b != ok)
        show_file("/System/GEM/share/CREDITS.TXT", _("Credits"));
}

/* a value cut to w pixels of the system font, an ellipsis where it was cut (out: SI_VALUE + 4) */
static void fit_text(char *out, size_t n, const char *s, short w)
{
    snprintf(out, n, "%s", s);
    size_t l = strlen(out);
    if (aes_text_width(out) <= w)
        return;
    while (l > 0) {
        do
            l--;
        while (l > 0 && ((unsigned char)out[l] & 0xC0) == 0x80);
        if (l + 4 > n)
            continue;
        memcpy(out + l, "\xE2\x80\xA6", 4);
        if (aes_text_width(out) <= w)
            return;
    }
}

/* Desk > System Info (the user's, 2026-12-09): the computer as its hardware describes itself (sysinfo.c) -- what it
 * is, a Mac by its own name and model identifier, its firmware, processor, memory, graphics, display, disks,
 * network, sound, battery, the system; Details shows everything (each part in full, the PCI and USB devices) as the
 * Desktop's Show shows a text */
void system_info(void)
{
    static struct si_row rows[SI_ROWS];
    static char labels[SI_ROWS][48], shown[SI_ROWS][SI_VALUE + 4], title[64];
    int n = si_summary(rows, SI_ROWS);
    short lw = 0, x, y, bw, bh;
    for (int k = 0; k < n; k++) {
        snprintf(labels[k], sizeof(labels[k]), "%s", _(rows[k].label));
        if (aes_text_width(labels[k]) > lw)
            lw = aes_text_width(labels[k]);
    }
    short w = 640;
    if (w > sw - 32)
        w = (short)(sw - 32);
    short vx = (short)(16 + lw + 16), vw = (short)(w - vx - 16), rh = 20;
    short h = (short)(44 + n * rh + 52);
    snprintf(title, sizeof(title), "%s", _("System Info"));
    ndlg = 0;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, 16, 12, (short)(w - 32), 18);
    for (int k = 0; k < n; k++) {
        short ry = (short)(40 + k * rh);
        fit_text(shown[k], sizeof(shown[k]), rows[k].value, vw);
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = labels[k] }, 16, ry, lw, 18);
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = shown[k] }, vx, ry, vw, 18);
    }
    char *details = _("Details\xE2\x80\xA6");
    short dw = (short)(aes_text_width(details) + 24 > 96 ? aes_text_width(details) + 24 : 96);
    short more = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = details },
                        (short)(w - 108 - dw), (short)(h - 36), dw, 24);
    short ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                      (OBSPEC){ .free_string = _("OK") }, (short)(w - 100), (short)(h - 36), 84, 24);
    form_center(dlg, &x, &y, &bw, &bh);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    for (int k = 0; k < n; k++)
        printf("DESKTOP: sysinfo %s: %s\n", rows[k].label, rows[k].value);
    printf("DESKTOP: sysinfo: %d lines, Details at %d,%d, OK at %d,%d\n", n,
           x + dlg[more].ob_x + dlg[more].ob_width / 2, y + dlg[more].ob_y + 12,
           x + dlg[ok].ob_x + dlg[ok].ob_width / 2, y + dlg[ok].ob_y + 12);
    fflush(stdout);
    short b = (short)(form_do(dlg, 0) & 0x7FFF);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    if (b != more)
        return;
    char path[] = "/tmp/sysinfo-XXXXXX";
    int fd = mkstemp(path);
    FILE *f = fd >= 0 ? fdopen(fd, "w") : NULL;
    if (!f) {
        if (fd >= 0)
            close(fd);
        form_alert(1, _("[1][The details could not be written.][ OK ]"));
        return;
    }
    si_report(f);
    fclose(f);
    show_file(path, _("System Info"));
    unlink(path);
}

struct fwin *top_fw(void)
{
    short top = 0, d;
    wind_get(0, WF_TOP, &top, &d, &d, &d);
    return fw_of(top);
}

/* the console: the GemX console in a window (the dock's second icon, and File > Enter Commands) */
void open_console(void)
{
    char tail[8];
    int n = snprintf(tail + 1, sizeof(tail) - 2, "%s", T ? " /T" : "");
    tail[0] = (char)n;
    tail[1 + n] = '\r';
    if (!console_app[0] || !shel_write(SHW_EXEC, 1, 1, console_app, tail))
        form_alert(1, _("[1][The console window could|not be started.][ OK ]"));
    else if (T)
        T->dock_clicks++;
}

static char nd_text[256], nd_tmpl[64], nd_valid[64];      /* the text UTF-8: 56 letters, Greek's two bytes each */
static TEDINFO nd_ted;

/* a dialog: its title, some lines of text, and a name to type (editable, else shown): 1 for OK, the name in buf */
int name_dialog(const char *title, const char *const *lines, int nlines, const char *label, char *buf,
                       size_t n, int editable)
{
    const char *s_cancel = _("Cancel"), *s_ok = _("OK");
    ndlg = 0;
    const int chars = 56;
    short w = 520, h = (short)(44 + nlines * 20 + 6 + 20 + 28 + 48), x, y, bw, bh;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = (char *)title }, 16, 10, (short)(w - 32), 18);
    short yy = 36;
    for (int k = 0; k < nlines; k++, yy = (short)(yy + 20))
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = (char *)lines[k] }, 16, yy, (short)(w - 32), 18);
    yy = (short)(yy + 6);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = (char *)label }, 16, yy, (short)(w - 32), 18);
    memset(nd_text, 0, sizeof(nd_text));
    snprintf(nd_text, sizeof(nd_text), "%s", buf);
    memset(nd_tmpl, '_', (size_t)chars);
    nd_tmpl[chars] = 0;
    memset(nd_valid, 'X', (size_t)chars);
    nd_valid[chars] = 0;
    nd_ted = (TEDINFO){ nd_text, nd_tmpl, nd_valid, 3, 0, 0, 0x1180, 0, 1, (short)sizeof(nd_text), (short)(chars + 1) };
    short ed = dl_add(root, G_FTEXT, editable ? OF_EDITABLE : 0, 0, (OBSPEC){ .tedinfo = &nd_ted }, 16,
                      (short)(yy + 22), (short)(chars * 8 + 8), 20);
    dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = (char *)s_cancel },
           (short)(w - 200), (short)(h - 38), 80, 24);
    short ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                      (OBSPEC){ .free_string = (char *)s_ok }, (short)(w - 104), (short)(h - 38), 88, 24);
    form_center(dlg, &x, &y, &bw, &bh);
    /* system-modal as the alerts are: the screen, the mouse and with it the keys, whosever window is on top */
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    short exit = (short)(form_do(dlg, editable ? ed : 0) & 0x7FFF);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    if (exit != ok)
        return 0;
    snprintf(buf, n, "%s", nd_text);
    size_t l = strlen(buf);
    while (l && buf[l - 1] == ' ')
        buf[--l] = 0;
    return 1;
}

/* a name a file or a folder can have */
int valid_name(const char *name)
{
    if (!name[0] || !strcmp(name, ".") || !strcmp(name, ".."))
        return 0;
    for (const char *c = name; *c; c++)
        if (strchr("/", *c) || (unsigned char)*c < 0x20)
            return 0;
    return 1;
}

/* ---- the start ----------------------------------------------------------------------- */

int main(int argc, char **argv)
{
    int test = 0;
    const char *h = getenv("HOME");
    join(home, sizeof(home), h && *h ? h : "/", "", "");
    for (int k = 1; k < argc; k++) {
        if (!strcasecmp(argv[k], "/T"))
            test = 1;
        else if (!strncasecmp(argv[k], "/H:", 3))
            join(home, sizeof(home), argv[k] + 3, "", "");
    }
    size_t hl = strlen(home);
    if (hl > 1 && home[hl - 1] == '/')
        hl--;
    snprintf(trash_dir, sizeof(trash_dir), "%.*s/.local/share/Trash/files/", (int)hl, home);   /* XDG's (N11b) */
    {                                               /* its folders made now: files/ and info/ (XDG's trash) */
        char t[PBUF];
        snprintf(t, sizeof(t), "%.*s", (int)hl, home);
        static const char *const parts[] = { "/.local", "/share", "/Trash", "/files" };
        for (int k = 0; k < 4; k++) {
            snprintf(t + strlen(t), sizeof(t) - strlen(t), "%s", parts[k]);
            mkdir(t, 0700);
        }
        snprintf(t, sizeof(t), "%.*s/.local/share/Trash/info", (int)hl, home);
        mkdir(t, 0700);
    }
    hl = strlen(home);
    if (hl > 1 && home[hl - 1] == '/')
        home[hl - 1] = 0;

    /* its words: its bundle's LOCALE/<language>/LC_MESSAGES/desktop.mo (G7b, C12; N8d: gem/lang's .po) */
    bindtextdomain("desktop", "/System/GEM/libexec/Desktop.gbx/LOCALE");
    bind_textdomain_codeset("desktop", "UTF-8");    /* UTF-8 always (D20): libintl would make it LC_CTYPE's, '?' */
    textdomain("desktop");
    choice_read();                                  /* C9b5c: the person's layout and formats, in force */
    if (choice.keyboard[0])
        gemsys_keyb_set(choice.keyboard);
    if (locale_of(choice.locale))
        gemsys_idt_set(locale_of(choice.locale)->idt);
    printf("DESKTOP: LANG %s, keyboard %s\n", getenv("LANG") ? getenv("LANG") : "-",
           choice.keyboard[0] ? choice.keyboard : "GemX's");
    ap = appl_init();
    if (ap < 0)
        return 1;
    session = 0;                                    /* the machine's own: no remote sessions yet (C9d) */
    if (appl_find("DESKTOP ") >= 0 && appl_find("DESKTOP ") != ap) {
        appl_exit();
        return 1;                                   /* one desktop */
    }
    if (test) {
        T = gemsys_shm_create(DESK_SHM, sizeof(*T));     /* zeroed */
        if (!T) {                                   /* one an ended Desktop left (killed): there is one desktop, */
            size_t have = 0;                        /* so it is this one's now, zeroed */
            T = gemsys_shm_open(DESK_SHM, &have);
            if (T && have >= sizeof(*T))
                memset(T, 0, sizeof(*T));
            else
                T = NULL;
        }
        if (T)
            T->hover = -1;
    }
    short wc, hc, wb, hb;
    short phys = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    vh = phys;
    v_opnvwk(wi, &vh, wo);
    sw = (short)(wo[0] + 1), sh = (short)(wo[1] + 1);

    /* the desktop and its work area, the dock under it */
    GRECT d;
    wind_set(0, WF_NEWDESK, 1, 0, 0, 0);            /* the desktop ours: GEM.PRG asks us to draw it */
    wind_get(0, WF_WORKXYWH, &d.g_x, &d.g_y, &d.g_w, &d.g_h);
    dockr = (GRECT){ 0, (short)(sh - DOCK_H), sw, DOCK_H };
    wind_set(0, WF_WORKXYWH, d.g_x, d.g_y, d.g_w, (short)(sh - DOCK_H - d.g_y));
    wind_get(0, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    if (T) {
        T->screen_w = sw, T->screen_h = sh;
        put_rect(&T->work, work);
    }
    icons_load(look()->icons[0] ? look()->icons : "TANGO2");     /* the theme's (D100) */
    static const char *const consoles[] = { "/Applications/Console.gbx/Console.prg" };    /* C12 */
    for (size_t k = 0; k < sizeof(consoles) / sizeof(consoles[0]) && !console_app[0]; k++)
        if (!access(consoles[k], X_OK))
            join(console_app, sizeof(console_app), consoles[k], "", "");
    deskinf_read();                                 /* C9b5d: the view, the sort, the confirmations */
    if (inf_read(DESK_INF))                      /* C9b5d2: the desktop's icons, the applications */
        inf_defaults();
    bundle_types();                                 /* C12: the bundles' document types */
    {
        int icons = 0, apps = 0;
        for (int k = 0; k < nnodes; k++)
            icons += is_desk_node(&nodes[k]), apps += is_app_node(&nodes[k]) && nodes[k].appl[0] != '*';
        printf("DESKTOP: DESKTOP.INF: %d icons, %d applications\n", icons, apps);
    }
    dock_defaults();                                /* NetSurf kept at the first start */
    dock_layout();
    desk_icons();
    note_desk();
    menu_make();
    graf_mouse(ARROW, NULL);
    if (T)
        evnt_dclick(0, 1);                          /* its gate's: the slowest double click, 470 ms -- a remote
                                                       viewer's clicks on a loaded host come late */
    if (T)
        T->ready = 1;
    printf("DESKTOP: %d icons, the dock's %d, the work area %d,%d %dx%d\n", nd, ndock, work.g_x, work.g_y,
           work.g_w, work.g_h);
    fflush(stdout);
    if (autorun[0] && !access(autorun, F_OK)) {     /* the Desktop's #Z: started with the Desktop (C9b5d2) */
        printf("DESKTOP: at the start: %s\n", autorun);
        fflush(stdout);
        start_prog(autorun, "");
    }

    for (;;) {
        short m[8], mx, my, mb, ks, key, clicks;
        GRECT m1 = hover >= 0 ? dock[hover].slot : panel;
        short ev = evnt_multi((short)(MU_MESAG | MU_BUTTON | MU_M1 | MU_TIMER | MU_KEYBD), 0x102, 3, 0,
                              hover >= 0, m1.g_x, m1.g_y, m1.g_w, m1.g_h, 0, 0, 0, 0, 0, m, T ? 100 : 500,
                              &mx, &my, &mb, &ks, &key, &clicks);
        if (set_dlg) {                  /* the Settings window's own events first (D103) */
            EVNT e;
            memset(&e, 0, sizeof(e));
            e.mwhich = ev, e.mx = mx, e.my = my, e.mbutton = mb, e.kstate = ks, e.key = key, e.mclicks = clicks;
            memcpy(e.msg, m, 8 * sizeof(short));
            if (!wdlg_evnt(set_dlg, &e))
                settings_close();
            else if (T && (e.mwhich & MU_KEYBD) != (ev & MU_KEYBD))
                snprintf(T->set_try_text, sizeof(T->set_try_text), "%s", st_try_text);
            ev = e.mwhich;
        }
        if (q_dlg) {                    /* the print queue's window (D123) */
            EVNT e;
            memset(&e, 0, sizeof(e));
            e.mwhich = ev, e.mx = mx, e.my = my, e.mbutton = mb, e.kstate = ks, e.key = key, e.mclicks = clicks;
            memcpy(e.msg, m, 8 * sizeof(short));
            if (!wdlg_evnt(q_dlg, &e))
                queue_close();
            ev = e.mwhich;
        }
        if ((ev & MU_KEYBD) && !set_dlg && !q_dlg)
            desk_key(key, ks);
        if (ev & MU_MESAG)
            message(m);
        if (ev & MU_M1) {
            int k = -1;
            for (int j = 0; j < ndock; j++)
                if (in(dock[j].slot, mx, my))
                    k = j;
            if (k != hover) {
                if (k >= 0 && k == no_label)
                    hover = k;                          /* still on the icon clicked: no name */
                else {
                    no_label = -1;
                    show_label(k);
                }
            }
        }
        if ((ev & MU_BUTTON) && (mb & 2) && !(mb & 1)) {   /* the right button: the dock's icon's menu */
            for (int k = 0; k < ndock; k++)
                if (in(dock[k].slot, mx, my))
                    dock_menu(k);
            ev &= (short)~MU_BUTTON;
        }
        if (ev & MU_BUTTON) {
            short h = wind_find(mx, my);
            struct fwin *w = fw_of(h);
            if (T) {
                printf("DESKTOP: %d click%s at %d,%d, window %d\n", clicks, clicks == 1 ? "" : "s", mx, my, h);
                fflush(stdout);
            }
            int dragged = 0;
            short gx, gy, held, gk;                     /* mb is the buttons pressed (any button asked for: */
            graf_mkstate(&gx, &gy, &held, &gk);        /* MagiC's 0x102), not those held now */
            if (clicks == 1 && (mb & 1) && (held & 1) && (h == 0 || w)) {
                /* the button still down: the icon under it, selected, dragged (G6b4) */
                int on = -1;
                if (w) {
                    GRECT wk;
                    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
                    for (int k = 0; k < w->n && on < 0; k++)
                        if (win_hit(w, wk, k, mx, my))
                            on = k;
                    if (on >= 0 && !w->it[on].sel)
                        win_click(w, mx, my, 1, ks);
                } else {
                    for (int k = 0; k < nd && on < 0; k++)
                        if (hit_cell(mx, my, dicons[k].x, dicons[k].y))
                            on = k;
                    if (on >= 0 && !dicons[on].sel)
                        desk_click(mx, my, 1, ks);
                }
                if (on >= 0)
                    dragged = drag(w, mx, my, ks);
            }
            if (dragged)
                ;
            else if (h == 0)
                desk_click(mx, my, clicks, ks);
            else if (w)
                win_click(w, mx, my, clicks, ks);
        }
        if (ev & MU_TIMER) {
            dock_marks();
            queue_tick();
            media_tick();                   /* N10: a USB stick put in or taken out */
        }
        if (T && T->quit)
            break;
    }
    show_label(-1);
    queue_close();
    for (int k = 0; k < MAXWIN; k++)
        if (win[k].h)
            fw_close(&win[k]);
    wind_set(0, WF_NEWDESK, 0, 0, 0, 0);
    menu_bar(menu, 0);
    v_clsvwk(vh);
    printf("DESKTOP: done\n");                     /* said before the session can end with it */
    fflush(stdout);
    appl_exit();
    if (T)
        gemsys_shm_close(T);
    return 0;
}
