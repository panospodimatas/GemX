/* GemX -- GEM.PRG's menu bar (the bare-metal edition's G5f, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bar shown is the last program's to call menu_bar(tree, MENU_SHOW):
 * its tree copied into a shared memory of the program's (gemmenu.h), a
 * native tree built here of the copy, drawn with the object library,
 * linked in (objc.c).  A GEM tree: the root; the bar, its active part and
 * the titles in it; the screen, and a drop-down box under it for each
 * title, in the same order.
 *
 * The mouse onto a title -- or a click on one -- opens its drop-down, what
 * is under it kept; the item under the mouse is selected as it moves, a
 * submenu attached to it (menu_attach) opened to its right; a press on an
 * item closes the menu, the title left selected, and sends its owner
 * MN_SELECTED (title, item, the item's box in msg[7]) -- or AC_OPEN to a
 * desk accessory's, whose names menu_register put in the first menu after
 * its first two items.  A press anywhere else closes it.  While a
 * drop-down is open the screen is the server's (wind_update's lock).
 *
 * Every program's bar begins the same way (design.md D83, D123): the
 * program's name -- the Desktop's "Desk", GEM's own -- its first menu,
 * GEM's Desk: its About, a line, then the desk accessories, as GEM had
 * them; then the program's other titles.  No menu of the system's: the
 * Desktop's Options has Settings.
 *
 * The bar's right is the system's, whatever program's bar is shown: the
 * keyboard in force, the network's icon and the time (2026-11-22).
 */
#include "../lib/sys/gemsys.h"
#include <dirent.h>
#include <ifaddrs.h>
#include <limits.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "gemmenu.h"
#include "gemsrv.h"
#include "look.h"
#include "objacc.h"
#include "wframe.h"

#define ACCS            6                   /* desk accessories in the first menu */

static int owner = -1;                      /* the bar's program, -1 none */
static struct gem_menu *copy;
static void *copy_at;                       /* its mapping, to close */
static uint32_t seen;                       /* the copy's seq built */
static OBJECT *tree;
static TEDINFO *teds;
static BITBLK *blks;                        /* the images' (a G_IMAGE title, G6b) */
static int nobj;
static short bar_obj = 1, active = 2, screen_obj = -1;

/* the desk accessories' items, made here for each bar: objects after the program's, in its first menu */
#define DESK_X          4                   /* the first title's place in the bar */
enum { X_LINE, X_ACC, X_END = X_ACC + ACCS };
static short desk_box = -1;                 /* the first menu, the accessories' */
static char sys_line[] = "---------------------";
static char prog_name[48];                  /* the owner's, for its title */

/* An item's key (D130): a string "  Close window   ^W" ends in a key after two blanks at least -- ^W or Ctrl+W, Alt+I,
 * F5 -- which becomes a tab and the key, drawn at the box's right edge (a proportional font does not line blanks up), the
 * box made wide enough; and the key, pressed while the program's bar is the bar, is the item chosen: MN_SELECTED to
 * the program, as the mouse sends it.  The program's own handling of the key then does not see it. */
#define MAXKEYS         64
#define MAXTEXTS        256
static struct {
    short title, box, item;
    uint8_t kind, ch;                       /* 1 Ctrl and a letter, 2 Alt and a letter, 3 a function key (ch its number) */
    uint8_t shift;                          /* Shift too (an Atari program's up arrow, 01h, before it) */
} accel[MAXKEYS];
static int naccel;
static char *item_text[MAXTEXTS];           /* the rewritten strings, freed with the bar */
static int ntexts;

static struct {
    int16_t id, ap_id;
    char name[32];
} accs[ACCS];

/* the drop-downs open: 0 the title's, 1 a submenu of it */
static struct {
    short title;                            /* the title's object; -1 none open */
    short box[2];                           /* each level's box, -1 none */
    short on[2];                            /* the item selected in each, -1 none */
    short from;                             /* the submenu's item in level 0 */
} open_ = { -1, { -1, -1 }, { -1, -1 }, -1 };

/* ---- what is under a drop-down, kept -------------------------------------------- */

static struct {
    void *px;
    short x, y, w, h;
} under[2];

static void keep(int lv, short x, short y, short w, short h)
{
    short wpl = (short)((w + 15) / 16);
    MFDB mem = { calloc((size_t)wpl * 64 * h, 1), w, h, wpl, 0, 32, 0, 0, 0 }, scr = { 0 };
    under[lv].px = mem.fd_addr, under[lv].x = x, under[lv].y = y, under[lv].w = w, under[lv].h = h;
    if (!mem.fd_addr)
        return;
    short p[8] = { x, y, (short)(x + w - 1), (short)(y + h - 1), 0, 0, (short)(w - 1), (short)(h - 1) };
    gem_cursor_off();
    vro_cpyfm(vh, S_ONLY, p, &scr, &mem);
    gem_cursor_on();
}

static void give_back(int lv)
{
    if (!under[lv].px)
        return;
    short x = under[lv].x, y = under[lv].y, w = under[lv].w, h = under[lv].h, wpl = (short)((w + 15) / 16);
    MFDB mem = { under[lv].px, w, h, wpl, 0, 32, 0, 0, 0 }, scr = { 0 };
    short p[8] = { 0, 0, (short)(w - 1), (short)(h - 1), x, y, (short)(x + w - 1), (short)(y + h - 1) };
    gem_cursor_off();
    vro_cpyfm(vh, S_ONLY, p, &mem, &scr);
    gem_cursor_on();
    free(under[lv].px);
    under[lv].px = NULL;
}

/* ---- the tree, built of the copy -------------------------------------------------- */

static int k_of(short obj, short parent)    /* obj's place among parent's children, -1 */
{
    int k = 0;
    for (short c = ob_head(tree, parent); c != NIL && c != parent; c = ob_next(tree, c), k++)
        if (c == obj)
            return k;
    return -1;
}

static short nth(short parent, int k)       /* parent's k-th child, -1 */
{
    for (short c = ob_head(tree, parent); c != NIL && c != parent; c = ob_next(tree, c))
        if (k-- == 0)
            return c;
    return -1;
}

/* the program's name for its title: its slot's, the blanks and the case as the program has it */
static void name_of(int i)
{
    const char *n = gs->slot[i].title[0] ? gs->slot[i].title : gs->slot[i].name;     /* the whole name (D127) */
    int len = gs->slot[i].title[0] ? (int)strlen(n) : 8;
    while (len > 0 && (n[len - 1] == ' ' || n[len - 1] == 0))
        len--;
    snprintf(prog_name, sizeof(prog_name), "\x02 %.*s ", len, n);      /* \x02: drawn bold (D130) */
    int upper = 1;                          /* a name in capitals only (an 8.3 file's): "Desktop" */
    for (const char *c = prog_name + 2; *c && c < prog_name + 2 + len; c++)
        if ((*c >= 'a' && *c <= 'z') || *c == '.' || *c == ' ' || *c == '(')
            upper = 0;                      /* ... but not a title with its own words: "OPENCON.TOS (68K)" */
    for (char *c = prog_name + 3; upper && *c && c < prog_name + 2 + len; c++)
        if (*c >= 'A' && *c <= 'Z')
            *c = (char)(*c + 32);
}

/* The bar's start (D83, D123).  The program's first title -- GEM's Desk -- becomes its name at the bar's left (the
 * Desktop's "Desk"), the titles after it moved to follow it; its box the program's own: GEM's has eight items --
 * About, a line, six places for the desk accessories -- of which the first two stay, the accessories then shown
 * after them; any other box is the program's own, shown as it is, the accessories after it (an application's: About, a
 * line, Quit) -- a line before them unless the box's last item is one.  Objects added after the program's, so
 * every number the program knows stays. */
static void desk_menu(short first, short desk)
{
    name_of(owner);
    size_t tl = strlen(gs->slot[owner].title);
    int machine = tl > 0 && gs->slot[owner].title[tl - 1] == ')';     /* "NAME (68K)": another machine's (D130) */
    if (owner == wind_desk_owner() && !machine)
        snprintf(prog_name, sizeof(prog_name), "\x02 %s ", "Desk");    /* (the Desktop's; a GEM68 program owning
                                                                         * the desk keeps its "NAME (68K)") */
    short ih = ob_head(tree, desk) > 0 && tree[ob_head(tree, desk)].ob_height > 0 ? tree[ob_head(tree, desk)].ob_height : 18;
    short iw = tree[desk].ob_width > 208 ? tree[desk].ob_width : 208;
    short second = ob_next(tree, first), old_next_x = -1;
    if (second != active && second > 0)
        old_next_x = tree[second].ob_x;

    /* the name, at the left; the other titles where the program put them, moved right if it needs the room */
    tree[first].ob_type = G_TITLE;
    tree[first].ob_spec.free_string = prog_name;
    short name_w = (short)(aes_text_width(prog_name + 1) + (short)strlen(prog_name) + 2);   /* bold: a pixel a letter wider (D130) */
    tree[first].ob_x = DESK_X;
    tree[first].ob_width = name_w;
    short shift = old_next_x >= 0 ? (short)(DESK_X + name_w - old_next_x) : 0;
    for (short c = second; shift > 0 && c != active && c > 0; c = ob_next(tree, c))
        tree[c].ob_x = (short)(tree[c].ob_x + shift);
    tree[desk].ob_x = DESK_X;

    /* the program's items: GEM's eight keep their first two */
    int ndesk = 0, k = 0, shown = 0;
    short bottom = 0, last = -1, last_shown = -1;
    for (short c = ob_head(tree, desk); c != NIL && c != desk; c = ob_next(tree, c))
        ndesk++;
    for (short c = ob_head(tree, desk); c != NIL && c != desk; c = ob_next(tree, c), k++) {
        last = c;
        if (ndesk == 2 + ACCS && k >= 2) {
            tree[c].ob_flags |= OF_HIDETREE;
            continue;
        }
        shown++;
        last_shown = c;
        if (tree[c].ob_y + tree[c].ob_height > bottom)
            bottom = (short)(tree[c].ob_y + tree[c].ob_height);
    }
    /* the accessories after them */
    int acc = 0;
    for (int a = 0; a < ACCS; a++)
        if (accs[a].id >= 0 && accs[a].name[0])
            acc++;
    short y = bottom;
    /* a line before them, unless the box's last item shown is one (GEM's Desk box: About, the line) */
    if (acc && (last_shown < 0 || !(tree[last_shown].ob_state & OS_DISABLED))) {
        short o = (short)(nobj + X_LINE);
        tree[o] = (OBJECT){ desk, -1, -1, G_STRING, 0, OS_DISABLED, { .free_string = sys_line }, 0, y, iw, ih };
        if (last >= 0)
            tree[last].ob_next = o;
        else
            tree[desk].ob_head = o;
        last = o;
        y = (short)(y + ih);
    }
    for (int a = 0; a < ACCS; a++) {
        short o = (short)(nobj + X_ACC + a);
        tree[o] = (OBJECT){ desk, -1, -1, G_STRING, 0, 0, { .free_string = accs[a].name }, 0, y, iw, ih };
        if (accs[a].id < 0 || !accs[a].name[0])
            continue;
        if (last >= 0)
            tree[last].ob_next = o;
        else
            tree[desk].ob_head = o;
        last = o;
        y = (short)(y + ih);
    }
    if (last >= 0) {
        tree[last].ob_next = desk;
        tree[desk].ob_tail = last;
    }
    tree[desk].ob_height = y;
    if (acc && tree[desk].ob_width < iw)
        tree[desk].ob_width = iw;
    /* every item as wide as the box: the program's own (About and its line) were made for a narrower one, and a line
     * is drawn across its item (objc.c), so it stopped short of the box's edge */
    for (short c = ob_head(tree, desk); c != NIL && c != desk; c = ob_next(tree, c))
        tree[c].ob_width = tree[desk].ob_width;
    desk_box = desk;
}

/* the key of the PC's letter keys: the scan code */
static uint8_t letter_scan(char c)
{
    static const char rows[] = "qwertyuiop\0asdfghjkl\0zxcvbnm";
    static const uint8_t first[3] = { 0x10, 0x1E, 0x2C };
    c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    const char *r = rows;
    for (int row = 0; row < 3; row++, r += strlen(r) + 1)
        for (int k = 0; r[k]; k++)
            if (r[k] == c)
                return (uint8_t)(first[row] + k);
    return 0;
}

/* a key as a menu shows it: 1, 2 or 3 and its letter or number, or 0; *shift whether Shift is held too.  An Atari
 * program's glyphs (GEM68 passes the ST's characters below 32 as they are): 07h, the ST font's diamond, is Alternate
 * (HiSoft's "Find Next  DIAMOND-N"; its Control keys are "^T"); 01h, the up arrow, Shift before it ("Save
 * UPARROW-DIAMOND-S") -- shown as Alt+N and Shift+Alt+S, a missing glyph's box before (the user's, 2026-12-01) */
static int parse_key(const char *k, uint8_t *ch, uint8_t *shift)
{
    int kind = 0;
    *shift = 0;
    if (k[0] == 0x01 && (k[1] == 0x07 || k[1] == '^'))
        *shift = 1, k++;
    if (k[0] == 0x07 && k[1] && !k[2]) {
        kind = 2, k++;
    } else if (k[0] == '^' && k[1] && !k[2]) {
        kind = 1, k++;
    } else if (!strncasecmp(k, "Ctrl+", 5)) {
        kind = 1, k += 5;
    } else if (!strncasecmp(k, "Control+", 8)) {
        kind = 1, k += 8;
    } else if (!strncasecmp(k, "Alt+", 4)) {
        kind = 2, k += 4;
    } else if ((k[0] == 'F' || k[0] == 'f') && k[1] >= '1' && k[1] <= '9' && (!k[2] || (k[2] >= '0' && k[2] <= '9' && !k[3]))) {
        int n = atoi(k + 1);
        if (n < 1 || n > 10)
            return 0;
        *ch = (uint8_t)n;
        return 3;
    }
    if (!kind || !k[0] || k[1] || !((k[0] >= 'A' && k[0] <= 'Z') || (k[0] >= 'a' && k[0] <= 'z')))
        return 0;
    *ch = (uint8_t)(k[0] >= 'a' ? k[0] - 32 : k[0]);
    return kind;
}

/* the items' keys: each drop-down's strings rewritten -- the words behind a marker (drawn a fixed indent in) and, for an item with a
 * key, a tab, the column the key starts at (3 digits, pixels from the item's left edge) and the key -- the keys one blank after the
 * longest words, in a column; a box that has keys is made as wide as its longest line (a box without any is only widened if
 * its words need it).  A key "^W" is shown "Ctrl+W".  The keys are kept for menu_accel(). */
struct ikey {
    short item;
    size_t lead, words_end;
    int kind;
    uint8_t ch, shift;
    char key[24];                           /* as it is shown */
    short wid;                              /* the words' width, in pixels */
};

static void item_keys(void)
{
    for (int k = 0; k < ntexts; k++)
        free(item_text[k]);
    ntexts = naccel = 0;
    if (screen_obj <= 0 || active <= 0)
        return;
    short blank = (short)(aes_text_width("a a") - aes_text_width("aa"));   /* a blank's width */
    short t = ob_head(tree, active);
    for (short box = ob_head(tree, screen_obj); box != NIL && box != screen_obj && t != NIL && t != active;
         box = ob_next(tree, box), t = ob_next(tree, t)) {
        struct ikey v[48];
        int nv = 0, haskey = 0;
        short maxw = 0, maxk = 0;
        for (short it = ob_head(tree, box); it != NIL && it != box && nv < 48; it = ob_next(tree, it)) {
            if ((tree[it].ob_type & 0xFF) != G_STRING || !tree[it].ob_spec.free_string)
                continue;
            const char *s = tree[it].ob_spec.free_string;
            char sb[256];                       /* GEM68's pictures for an Atari key (U+25C6 the ST font's diamond,
                                                 * U+21E7 its up arrow) back to the bytes parse_key knows, 07h and
                                                 * 01h -- at the end only, after the words, so their places stay */
            size_t sl = strlen(s);
            while (sl && s[sl - 1] == ' ')
                sl--;
            /* the key at the end: the diamond and its letter (4 bytes), or ^ and its letter; the up arrow before
             * either Shift (Papyrus's "Save As... UPARROW^S": the arrow had stayed among the words) */
            size_t kl = sl >= 4 && !memcmp(s + sl - 4, "\xE2\x97\x86", 3) ? 4 : sl >= 2 && s[sl - 2] == '^' ? 2 : 0;
            int up = kl && sl - kl >= 3 && !memcmp(s + sl - kl - 3, "\xE2\x87\xA7", 3);
            if ((kl == 4 || up) && sl < sizeof(sb)) {
                size_t at = sl - kl;
                memcpy(sb, s, at);
                if (up)
                    at -= 3, sb[at++] = 0x01;
                sb[at++] = kl == 4 ? 0x07 : '^', sb[at++] = s[sl - 1], sb[at] = 0;
                s = sb;
            }
            size_t lead = 0;
            while (s[lead] == ' ')
                lead++;
            if (!s[lead] || s[lead] == '-')
                continue;                       /* blank, or a line */
            size_t e = strlen(s);
            while (e > lead && s[e - 1] == ' ')
                e--;
            size_t b = e;
            /* an Atari program's key glyph and its letter at the end, however near its words ("Jump to Error
             * DIAMOND-J", "Preferences...^T"): the key; else the last word, two blanks after the words */
            int glyph = e >= lead + 3 && (s[e - 2] == 0x07 || s[e - 2] == '^') &&
                        ((s[e - 1] >= 'A' && s[e - 1] <= 'Z') || (s[e - 1] >= 'a' && s[e - 1] <= 'z'));
            if (glyph) {
                b = e - 2;
                if (b > lead + 1 && s[b - 1] == 0x01)
                    b--;
            } else {
                while (b > lead && s[b - 1] != ' ')
                    b--;
            }
            struct ikey *k = &v[nv];
            char raw[16];
            k->kind = 0;
            k->ch = 0, k->shift = 0;
            if ((glyph || (b > lead + 2 && s[b - 1] == ' ' && s[b - 2] == ' ')) && e - b < sizeof(raw)) {
                memcpy(raw, s + b, e - b);
                raw[e - b] = 0;
                k->kind = parse_key(raw, &k->ch, &k->shift);
            }
            if (k->kind == 1 || (k->kind == 2 && (raw[0] == 0x01 || raw[0] == 0x07)))
                snprintf(k->key, sizeof(k->key), "%s%s+%c", k->shift ? "Shift+" : "", k->kind == 1 ? "Ctrl" : "Alt",
                         k->ch);
            else if (k->kind)
                snprintf(k->key, sizeof(k->key), "%s", raw);
            size_t w = k->kind ? b : e;
            while (k->kind && w > lead && s[w - 1] == ' ')
                w--;
            k->item = it, k->lead = lead, k->words_end = w;
            char words[256];
            snprintf(words, sizeof(words), "%.*s", (int)(w - lead), s + lead);
            k->wid = aes_text_width(words);
            if (k->wid > maxw)
                maxw = k->wid;
            if (k->kind) {
                haskey = 1;
                short kw = aes_text_width(k->key);
                if (kw > maxk)
                    maxk = kw;
            }
            nv++;
        }
        short col = (short)(22 + maxw + blank);     /* the keys' column: one blank after the longest words */
        for (int i = 0; i < nv && ntexts < MAXTEXTS; i++) {
            struct ikey *k = &v[i];
            const char *s = tree[k->item].ob_spec.free_string;
            size_t wl = k->words_end - k->lead;
            char *n = malloc(wl + 8 + (k->kind ? strlen(k->key) : 0) + 1);
            if (!n)
                continue;
            n[0] = '\x01';                      /* the words a fixed indent in (objc.c) */
            memcpy(n + 1, s + k->lead, wl);
            size_t len = 1 + wl;
            if (k->kind && naccel < MAXKEYS) {
                len += (size_t)sprintf(n + len, "\t%03d%s", col < 1000 ? col : 999, k->key);
                accel[naccel].title = t, accel[naccel].box = box, accel[naccel].item = k->item;
                accel[naccel].kind = (uint8_t)k->kind, accel[naccel].ch = k->ch, accel[naccel].shift = k->shift;
                naccel++;
            } else {
                n[len] = 0;
            }
            item_text[ntexts++] = n;
            tree[k->item].ob_spec.free_string = n;
        }
        short need = haskey ? (short)(col + maxk + 10) : (short)(22 + maxw + 10);
        if (nv && (haskey ? need != tree[box].ob_width : need > tree[box].ob_width)) {
            tree[box].ob_width = need;
            for (short it = ob_head(tree, box); it != NIL && it != box; it = ob_next(tree, it))
                tree[it].ob_width = need;
        }
    }
}

/* The titles after the first, each as wide as its words and a blank either side (as the Desktop's, D104), one after
 * the other: a program made for a fixed 8-pixel font (an Atari program's " File  ", 48 pixels) would otherwise
 * leave gaps between them in GEM's proportional one.  The drop-downs open under their titles (open_title). */
static void pack_titles(void)
{
    short first = active > 0 ? ob_head(tree, active) : NIL;
    if (first <= 0)
        return;
    short x = (short)(tree[first].ob_x + tree[first].ob_width);
    int k = 1;
    for (short c = ob_next(tree, first); c > 0 && c != active; c = ob_next(tree, c), k++) {
        short was = tree[c].ob_x;
        const char *s = (tree[c].ob_type & 0xFF) == G_TITLE ? tree[c].ob_spec.free_string : NULL;
        if (s) {
            size_t lead = 0, end = strlen(s);
            while (s[lead] == ' ')
                lead++;
            while (end > lead && s[end - 1] == ' ')
                end--;
            char *n = ntexts < MAXTEXTS ? malloc(end - lead + 3) : NULL;
            if (n) {
                n[0] = ' ';
                memcpy(n + 1, s + lead, end - lead);
                n[end - lead + 1] = ' ', n[end - lead + 2] = 0;
                item_text[ntexts++] = n;
                tree[c].ob_spec.free_string = n;
                tree[c].ob_width = (short)(aes_text_width(n) + 2);
            }
        }
        tree[c].ob_x = x;
        x = (short)(x + tree[c].ob_width);
        /* its drop-down moved as far, and both told the program (the copy is its shared memory; AES.SLB's menu_bar
         * puts them in its tree): objc_offset on its own tree finds them where they are drawn */
        short box = screen_obj > 0 ? nth(screen_obj, k) : -1;
        if (box > 0)
            tree[box].ob_x = (short)(tree[box].ob_x + tree[c].ob_x - was);
        if (c < nobj && copy)
            copy->o[c].x = tree[c].ob_x, copy->o[c].w = tree[c].ob_width;
        if (box > 0 && box < nobj && copy)
            copy->o[box].x = tree[box].ob_x;
    }
    if (tree[active].ob_width < x)
        tree[active].ob_width = x;
}

static void build(void)
{
    free(tree);
    free(teds);
    free(blks);
    tree = NULL, teds = NULL, blks = NULL, nobj = 0;
    if (!copy || copy->magic != GEM_MENU_MAGIC || !copy->n)
        return;
    nobj = (int)copy->n;
    int total = nobj + X_END;               /* the accessories' objects after the program's */
    tree = calloc((size_t)total, sizeof(OBJECT));
    teds = calloc((size_t)total, sizeof(TEDINFO));
    blks = calloc((size_t)total, sizeof(BITBLK));
    if (!tree || !teds || !blks) {
        nobj = 0;
        return;
    }
    char *base = (char *)copy;
    for (int i = 0; i < nobj; i++) {
        const struct gem_mobj *m = &copy->o[i];
        OBJECT *o = &tree[i];
        o->ob_next = m->next, o->ob_head = m->head, o->ob_tail = m->tail;
        o->ob_type = m->type, o->ob_flags = m->flags, o->ob_state = m->state;
        o->ob_x = m->x, o->ob_y = m->y, o->ob_width = m->w, o->ob_height = m->h;
        char *s = m->text ? base + m->text : "";
        unsigned ty = m->type & 0xFF;
        if (ty == G_STRING || ty == G_TITLE || ty == G_BUTTON) {
            o->ob_spec.free_string = s;
        } else if (ty == G_TEXT || ty == G_BOXTEXT || ty == G_FTEXT || ty == G_FBOXTEXT) {
            teds[i] = (TEDINFO){ .te_ptext = s, .te_ptmplt = s, .te_pvalid = "", .te_font = 3, .te_just = 0,
                                 .te_color = 0x1180, .te_thickness = 0 };
            o->ob_spec.tedinfo = &teds[i];
        } else if (ty == G_IMAGE && m->text) {
            const int16_t *h = (const int16_t *)(base + m->text);
            blks[i] = (BITBLK){ (short *)(base + m->text + 16), h[0], h[1], h[2], h[3], h[4] };
            o->ob_spec.bitblk = &blks[i];
        } else {
            o->ob_spec.index = m->spec;
        }
    }
    bar_obj = ob_head(tree, ROOT);
    active = ob_head(tree, bar_obj);
    screen_obj = ob_next(tree, bar_obj);
    item_keys();
    desk_box = -1;
    short first = ob_head(tree, active), desk = screen_obj > 0 ? nth(screen_obj, 0) : -1;
    if (first > 0 && desk > 0 && owner >= 0)
        desk_menu(first, desk);
    pack_titles();
    seen = copy->seq;
}

/* ---- the bar's right: the keyboard, the network, the time ------------------------------------------------------ */

/* Always there, whatever program's bar is shown, right to left (the user's, 2026-11-22): the time in the person's format
 * (_IDT's, as the Desktop's Settings set it with the locale: 24 hours, or 12 with am and pm); the sound's icon -- its
 * level, or muted -- whose click opens its control, a slider and Mute; the network's icon -- wired, Wi-Fi, or none
 * connected -- whose details the mouse resting on it shows; the keyboard in force (D104, C9b5d: its two letters, US,
 * GR, DE ...; a click its menu).  STATUS_GAP between them.  Each drawn again when it changes (menu_keyb_tick: the
 * time looked at each second, the network every two). */
#define STATUS_GAP      14
#define STATUS_EDGE     8                   /* the time from the screen's right edge */
#define NET_ICON        16
static char kb_text[12], clock_text[32];
static OBJECT kb_obj[1], clock_obj[1], net_obj[1], snd_obj[1];
static BITBLK net_blk, snd_blk;
static short st_left, kb_x, kb_w, net_x, snd_x, clock_x, clock_w;   /* the layout, as last drawn */
static int net_kind = -1;                   /* the icon's: 0 none connected, 1 wired, 2 Wi-Fi */
static const char *const net_kind_name[3] = { "none", "wired", "Wi-Fi" };
static int16_t net_icons[3][16] = {
    {   /* none: the wired one, a cross for its lower right */
        0x0000, 0x07E0, 0x0420, 0x0420, 0x07E0, 0x0180, 0x0180, 0x3E00,
        0x3000, 0x3022, (int16_t)0xFC14, (int16_t)0x8408, (int16_t)0x8414, (int16_t)0xFC22, 0x0000, 0x0000 },
    {   /* wired: a machine above two, linked */
        0x0000, 0x07E0, 0x0420, 0x0420, 0x07E0, 0x0180, 0x0180, 0x3FFC,
        0x300C, 0x300C, (int16_t)0xFC3F, (int16_t)0x8421, (int16_t)0x8421, (int16_t)0xFC3F, 0x0000, 0x0000 },
    {   /* Wi-Fi: the waves */
        0x0000, 0x0000, 0x0FF0, 0x300C, 0x4002, (int16_t)0x87E1, 0x1818, 0x2004,
        0x07E0, 0x0810, 0x0000, 0x0180, 0x03C0, 0x0180, 0x0000, 0x0000 },
};

/* the words of the bar's right, AES's (aes.po), in the language LANG names now (SWM_ENVIRON changes it) */
static void words_now(void)
{
    static char lang[48] = "?";
    const char *l = getenv("LANG");
    if (!strcmp(lang, l ? l : ""))
        return;
    snprintf(lang, sizeof(lang), "%s", l ? l : "");
    setlocale(LC_MESSAGES, "");
    bindtextdomain("aes", AES_LOCALEDIR);
    bind_textdomain_codeset("aes", "UTF-8");
}

/* the time now where the machine is: /etc/localtime, admind's link to a zone, may change while GEM runs, and musl keeps
 * the zone it read by its name -- so when the link goes to another file, TZ names that file for a moment and the
 * zone is read anew.  Only then: a changing environment is no thread's to read (a crash, 2026-12-26) */
static void local_now(struct tm *tm)
{
    static char last[PATH_MAX];             /* the zone's file, as musl has it */
    time_t t = time(NULL);
    char zone[PATH_MAX];
    if (!realpath("/etc/localtime", zone))
        strcpy(zone, "UTC0");               /* no link: the machine has no zone */
    if (!getenv("TZ") && strcmp(zone, last)) {
        snprintf(last, sizeof(last), "%s", zone);
        setenv("TZ", zone, 1);
        tzset();
        unsetenv("TZ");                     /* (the programs GEM starts: the machine's zone, as before) */
        tzset();
    }
    localtime_r(&t, tm);
}

/* the time as the person writes it: _IDT's bit 12 24 hours (none set: 24), else 12 with am and pm */
static void clock_string(char *out, size_t n, int widest)
{
    struct tm tm;
    local_now(&tm);
    long v = gemsys_idt_get();
    int h24 = v < 0 || ((v >> 12) & 1);
    if (widest)                             /* the room it takes at most: the layout stays put as it changes */
        tm.tm_hour = 22, tm.tm_min = 22;
    if (h24)
        snprintf(out, n, "%02d:%02d", tm.tm_hour, tm.tm_min);
    else
        snprintf(out, n, "%d:%02d %s", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_min,
                 tm.tm_hour < 12 ? A_("am") : A_("pm"));
}

/* ---- the network, as the machine has it now: each interface's state and IPv4 address, the gateway, the name
 * servers (the Desktop's Settings, N10, show the same) */
#define NET_MAX         6
static struct netif {
    char name[IF_NAMESIZE + 1];
    int wifi, up, signal;                   /* signal: Wi-Fi's link quality, percent; -1 not known */
    char addr[48];                          /* "10.0.2.15/24"; "" none */
} nets[NET_MAX];
static int nnets;
static char net_gw[48], net_dns[96];

static int read_line(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "re");
    if (!f)
        return 0;
    int ok = fgets(buf, (int)n, f) != NULL;
    fclose(f);
    if (ok)
        buf[strcspn(buf, "\r\n")] = 0;
    return ok;
}

/* the network now, into nets[]: the icon's kind */
static int net_probe(void)
{
    nnets = 0;
    net_gw[0] = net_dns[0] = 0;
    DIR *d = opendir("/sys/class/net");
    struct dirent *e;
    while (d && (e = readdir(d)) != NULL && nnets < NET_MAX) {
        if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo") || strlen(e->d_name) > IF_NAMESIZE)
            continue;
        struct netif *n = &nets[nnets];
        char p[PATH_MAX], v[32];
        snprintf(n->name, sizeof(n->name), "%s", e->d_name);
        snprintf(p, sizeof(p), "/sys/class/net/%s/wireless", n->name);
        n->wifi = access(p, F_OK) == 0;
        if (!n->wifi) {
            snprintf(p, sizeof(p), "/sys/class/net/%s/phy80211", n->name);
            n->wifi = access(p, F_OK) == 0;
        }
        snprintf(p, sizeof(p), "/sys/class/net/%s/carrier", n->name);
        n->up = read_line(p, v, sizeof(v)) && v[0] == '1';
        n->addr[0] = 0;
        n->signal = -1;
        nnets++;
    }
    if (d)
        closedir(d);
    struct ifaddrs *ia;
    if (getifaddrs(&ia) == 0) {
        for (struct ifaddrs *a = ia; a; a = a->ifa_next) {
            if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET)
                continue;
            for (int k = 0; k < nnets; k++) {
                if (strcmp(nets[k].name, a->ifa_name) || nets[k].addr[0])
                    continue;
                char ip[INET_ADDRSTRLEN] = "";
                int bits = 0;
                inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr, ip, sizeof(ip));
                if (a->ifa_netmask)
                    bits = __builtin_popcount(((struct sockaddr_in *)(void *)a->ifa_netmask)->sin_addr.s_addr);
                snprintf(nets[k].addr, sizeof(nets[k].addr), "%s/%d", ip, bits);
            }
        }
        freeifaddrs(ia);
    }
    char l[256];
    FILE *f = fopen("/proc/net/wireless", "re");       /* "wlan0: 0000   58.  -52.  -256 ..." */
    while (f && fgets(l, sizeof(l), f)) {
        char name[IF_NAMESIZE + 2];
        unsigned st;
        float link;
        if (sscanf(l, " %16[^:]: %x %f", name, &st, &link) == 3)
            for (int k = 0; k < nnets; k++)
                if (!strcmp(nets[k].name, name))
                    nets[k].signal = link >= 70 ? 100 : link <= 0 ? 0 : (int)(link * 100 / 70);
    }
    if (f)
        fclose(f);
    f = fopen("/proc/net/route", "re");                 /* the default route's gateway, little-endian hex */
    while (f && fgets(l, sizeof(l), f)) {
        char name[IF_NAMESIZE + 2];
        unsigned dst, gw;
        if (sscanf(l, "%16s %x %x", name, &dst, &gw) == 3 && dst == 0 && gw) {
            struct in_addr g = { .s_addr = gw };
            inet_ntop(AF_INET, &g, net_gw, sizeof(net_gw));
            break;
        }
    }
    if (f)
        fclose(f);
    f = fopen("/etc/resolv.conf", "re");
    while (f && fgets(l, sizeof(l), f)) {
        char ns[48];
        if (sscanf(l, "nameserver %47s", ns) == 1 && strlen(net_dns) + strlen(ns) + 3 < sizeof(net_dns))
            snprintf(net_dns + strlen(net_dns), sizeof(net_dns) - strlen(net_dns), "%s%s", net_dns[0] ? ", " : "", ns);
    }
    if (f)
        fclose(f);
    for (int k = 0; k < nnets; k++)         /* the icon: the first interface connected and with an address */
        if (nets[k].up && nets[k].addr[0])
            return nets[k].wifi ? 2 : 1;
    return 0;
}

/* ---- the sound: the card's master volume and its switch -- ALSA's control device, which INIT turned all the way up
 * at its start (X5j, "the person's the Desktop's later"); the person's level kept in their SOUND.INF, put back when
 * GEM starts.  A program's own volume stays its stream's (<sound.h>'s snd_volume). */
static struct {
    int fd;                                 /* /dev/snd/controlCn, -1 none, -2 not looked for yet */
    struct snd_ctl_elem_id vol, sw;
    int has_vol, has_sw;
    unsigned vol_count, sw_count;
    long min, max;
    int level, muted;                       /* the person's: 0-100; muted 1 */
    char name[48];                          /* the volume's control, "Master Playback Volume" */
} snd = { .fd = -2 };
static int snd_open, snd_drag;              /* its control open; its slider held */
static int16_t snd_icons[5][16] = {
    {   /* muted, or no sound device */
        0x0000, 0x0000, 0x0800, 0x1800, 0x2800, (int16_t)0xC882, (int16_t)0x8844, (int16_t)0x8828,
        (int16_t)0x8810, (int16_t)0x8828, (int16_t)0xC844, 0x2882, 0x1800, 0x0800, 0x0000, 0x0000 },
    {   /* silent: the level 0 */
        0x0000, 0x0000, 0x0800, 0x1800, 0x2800, (int16_t)0xC800, (int16_t)0x8800, (int16_t)0x8800,
        (int16_t)0x8800, (int16_t)0x8800, (int16_t)0xC800, 0x2800, 0x1800, 0x0800, 0x0000, 0x0000 },
    {   /* low */
        0x0000, 0x0000, 0x0800, 0x1800, 0x2800, (int16_t)0xC800, (int16_t)0x8A00, (int16_t)0x8900,
        (int16_t)0x8900, (int16_t)0x8A00, (int16_t)0xC800, 0x2800, 0x1800, 0x0800, 0x0000, 0x0000 },
    {   /* middle */
        0x0000, 0x0000, 0x0800, 0x1800, 0x2880, (int16_t)0xC840, (int16_t)0x8A20, (int16_t)0x8920,
        (int16_t)0x8920, (int16_t)0x8A20, (int16_t)0xC840, 0x2880, 0x1800, 0x0800, 0x0000, 0x0000 },
    {   /* high */
        0x0000, 0x0000, 0x0810, 0x1808, 0x2884, (int16_t)0xC842, (int16_t)0x8A22, (int16_t)0x8922,
        (int16_t)0x8922, (int16_t)0x8A22, (int16_t)0xC842, 0x2884, 0x1808, 0x0810, 0x0000, 0x0000 },
};

static int snd_icon(void)
{
    if (snd.fd < 0 || snd.muted)
        return 0;
    return snd.level <= 0 ? 1 : snd.level <= 33 ? 2 : snd.level <= 66 ? 3 : 4;
}

static const char *sound_inf(void)
{
    static char path[PATH_MAX];
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/SOUND.INF", home && *home ? home : "");
    return path;
}

/* a playback control of the card's, by its name's preference: the master's, the PCM's, the first */
static int snd_pick(int fd, const char *suffix, struct snd_ctl_elem_id *out, unsigned *count, long *min, long *max,
                    char *name, size_t nn)
{
    static const char *const pref[] = { "Master", "PCM", "Speaker", "Headphone", "" };
    struct snd_ctl_elem_list list = { 0 };
    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) || !list.count)
        return 0;
    struct snd_ctl_elem_id *ids = calloc(list.count, sizeof(*ids));
    if (!ids)
        return 0;
    list.space = list.count;
    list.pids = ids;
    int found = 0;
    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0)
        for (unsigned p = 0; p < sizeof(pref) / sizeof(pref[0]) && !found; p++)
            for (unsigned k = 0; k < list.used && !found; k++) {
                char want[64];
                const char *n = (const char *)ids[k].name;
                snprintf(want, sizeof(want), "%s%s%s", pref[p], pref[p][0] ? " " : "", suffix);
                struct snd_ctl_elem_info info = { .id = ids[k] };
                if (ids[k].iface != SNDRV_CTL_ELEM_IFACE_MIXER || (pref[p][0] ? strcmp(n, want) : !strstr(n, suffix)) ||
                    ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) || !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) ||
                    info.count > 128)
                    continue;
                if (info.type != (min ? SNDRV_CTL_ELEM_TYPE_INTEGER : SNDRV_CTL_ELEM_TYPE_BOOLEAN))
                    continue;
                *out = ids[k];
                *count = info.count;
                if (min)
                    *min = info.value.integer.min, *max = info.value.integer.max;
                if (name)
                    snprintf(name, nn, "%s", n);
                found = 1;
            }
    free(ids);
    return found;
}

static void snd_apply(void)
{
    if (snd.fd < 0)
        return;
    if (snd.has_vol) {
        struct snd_ctl_elem_value v = { .id = snd.vol };
        long raw = snd.min + (snd.max - snd.min) * (snd.muted && !snd.has_sw ? 0 : snd.level) / 100;
        for (unsigned i = 0; i < snd.vol_count; i++)
            v.value.integer.value[i] = raw;
        ioctl(snd.fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v);
    }
    if (snd.has_sw) {
        struct snd_ctl_elem_value v = { .id = snd.sw };
        for (unsigned i = 0; i < snd.sw_count; i++)
            v.value.integer.value[i] = !snd.muted;
        ioctl(snd.fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v);
    }
}

static void snd_save(void)
{
    FILE *f = fopen(sound_inf(), "we");
    if (!f)
        return;
    fprintf(f, "; GemX -- the sound's level, the menu bar's (GEM.PRG)\nvolume = %d\nmute = %d\n", snd.level, snd.muted);
    fclose(f);
}

/* the card, its controls; the person's level put back (none kept: the card's own) */
static void snd_init(void)
{
    if (snd.fd != -2)
        return;
    snd.fd = -1;
    for (int c = 0; c < 8 && snd.fd < 0; c++) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/snd/controlC%d", c);
        int fd = open(p, O_RDWR | O_CLOEXEC);
        if (fd < 0)
            continue;
        snd.has_vol = snd_pick(fd, "Playback Volume", &snd.vol, &snd.vol_count, &snd.min, &snd.max, snd.name,
                               sizeof(snd.name));
        snd.has_sw = snd_pick(fd, "Playback Switch", &snd.sw, &snd.sw_count, NULL, NULL, NULL, 0);
        if (snd.has_vol || snd.has_sw)
            snd.fd = fd;
        else
            close(fd);
    }
    if (snd.fd < 0)
        return;
    snd.level = 100, snd.muted = 0;
    if (snd.has_vol && snd.max > snd.min) {
        struct snd_ctl_elem_value v = { .id = snd.vol };
        if (ioctl(snd.fd, SNDRV_CTL_IOCTL_ELEM_READ, &v) == 0)
            snd.level = (int)((v.value.integer.value[0] - snd.min) * 100 / (snd.max - snd.min));
    }
    char l[80];
    int kept = 0;
    FILE *f = fopen(sound_inf(), "re");
    while (f && fgets(l, sizeof(l), f)) {
        int v;
        if (sscanf(l, " volume = %d", &v) == 1)
            snd.level = v < 0 ? 0 : v > 100 ? 100 : v, kept = 1;
        else if (sscanf(l, " mute = %d", &v) == 1)
            snd.muted = v != 0, kept = 1;
    }
    if (f)
        fclose(f);
    if (kept)
        snd_apply();
    if (getenv("GEMTRACE")) {
        printf("GEM: the sound: %s, %d%%%s%s\n", snd.has_vol ? snd.name : "a switch alone", snd.level,
               snd.muted ? ", muted" : "", kept ? " (SOUND.INF's)" : "");
        fflush(stdout);
    }
}

/* the icon's kind now, said (GEMTRACE) when another */
static void net_set(int k)
{
    if (k == net_kind)
        return;
    net_kind = k;
    if (getenv("GEMTRACE")) {
        printf("GEM: the network indicator says %s\n", net_kind_name[k]);
        fflush(stdout);
    }
}

/* the layout: each one's place, the time's room its widest */
static void status_layout(void)
{
    char n[9] = "", widest[32];
    static char said[32];
    gemsys_keyb_name(n);
    snprintf(kb_text, sizeof(kb_text), "%.8s", n);
    words_now();
    clock_string(clock_text, sizeof(clock_text), 0);
    clock_string(widest, sizeof(widest), 1);
    if (strcmp(said, clock_text) && getenv("GEMTRACE")) {
        printf("GEM: the clock says %s\n", clock_text);
        fflush(stdout);
    }
    snprintf(said, sizeof(said), "%s", clock_text);
    if (net_kind < 0)
        net_set(net_probe());
    snd_init();
    short w = (short)gs->width, cw = (short)aes_text_width(clock_text), ww = (short)aes_text_width(widest);
    clock_w = cw > ww ? cw : ww;
    clock_x = (short)(w - STATUS_EDGE - clock_w);
    snd_x = (short)(clock_x - STATUS_GAP - NET_ICON);
    net_x = (short)(snd_x - STATUS_GAP - NET_ICON);
    kb_w = kb_text[0] ? (short)aes_text_width(kb_text) : 0;
    kb_x = (short)(kb_w ? net_x - STATUS_GAP - kb_w : net_x);
    short left = (short)(kb_x - 6);
    static short traced = -1;
    if (left != traced && getenv("GEMTRACE")) {         /* the gates': where to point */
        printf("GEM: the bar's right: keyboard at %d (%d wide), network at %d, sound at %d, time at %d (%d wide)\n",
               kb_x, kb_w, net_x, snd_x, clock_x, clock_w);
        fflush(stdout);
    }
    traced = left;
    st_left = left;
}

static void status_paint(short from)
{
    short w = (short)gs->width, h = (short)(WF_MENU_H - 1);
    short p[4] = { from, 0, (short)(w - 1), (short)(WF_MENU_H - 2) };
    gem_cursor_off();
    vs_clip(vh, 0, p);
    vsf_color(vh, LOOK_PEN(TC_BAR));
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    vr_recfl(vh, p);
    gem_cursor_on();
    look_context(LOOK_MENU_BAR);
    if (kb_text[0]) {
        kb_obj[0] = (OBJECT){ -1, -1, -1, G_STRING, OF_LASTOB, 0, { .free_string = kb_text }, kb_x, 0,
                              (short)(kb_w + 2), h };
        aes_objc_draw(kb_obj, 0, MAX_DEPTH, (short)(kb_x - 2), 0, (short)(kb_w + 6), h);
    }
    net_blk = (BITBLK){ net_icons[net_kind > 0 ? net_kind : 0], 2, NET_ICON, 0, 0, 1 };
    net_obj[0] = (OBJECT){ -1, -1, -1, G_IMAGE, OF_LASTOB, 0, { .bitblk = &net_blk }, net_x,
                           (short)((h - NET_ICON) / 2), NET_ICON, NET_ICON };
    aes_objc_draw(net_obj, 0, MAX_DEPTH, net_x, 0, NET_ICON, h);
    snd_blk = (BITBLK){ snd_icons[snd_icon()], 2, NET_ICON, 0, 0, 1 };
    snd_obj[0] = (OBJECT){ -1, -1, -1, G_IMAGE, OF_LASTOB, 0, { .bitblk = &snd_blk }, snd_x,
                           (short)((h - NET_ICON) / 2), NET_ICON, NET_ICON };
    aes_objc_draw(snd_obj, 0, MAX_DEPTH, snd_x, 0, NET_ICON, h);
    short cw = (short)aes_text_width(clock_text);       /* the time at the right of its room */
    clock_obj[0] = (OBJECT){ -1, -1, -1, G_STRING, OF_LASTOB, 0, { .free_string = clock_text },
                             (short)(clock_x + clock_w - cw), 0, (short)(cw + 2), h };
    aes_objc_draw(clock_obj, 0, MAX_DEPTH, (short)(clock_x - 2), 0, (short)(w - clock_x + 2), h);
    look_context(LOOK_OBJECTS);
}

/* the bar's right drawn again: from where it began before, if further left (its room shrank) */
static void draw_status(void)
{
    short was = st_left;
    status_layout();
    status_paint(was > 0 && was < st_left ? was : st_left);
}

static void draw_keyb(void)
{
    draw_status();
}

/* ---- the keyboards: the indicator's drop-down, Ctrl+Shift (as Windows') ----------------------- */

#define KB_MAX          12
static OBJECT kb_pop[1 + KB_MAX];
static char kb_rows[KB_MAX][64], kb_codes[KB_MAX][9];
static int kb_n, kb_open, kb_on = -1;
#define KB_ROW_H        19

/* the person's layouts, LANG.INF's keyboards= (the Desktop's Settings), into kb_codes; how many --
 * none chosen: the one in force alone */
static int kb_list(void)
{
    char l[160];
    kb_n = 0;
    FILE *f = fopen(gem_lang_inf(), "r");
    while (f && fgets(l, sizeof(l), f)) {
        char *v = strchr(l, '=');
        if (strncmp(l, "keyboards", 9) || !v)
            continue;
        for (char *t = strtok(v + 1, ", \t\r\n"); t && kb_n < KB_MAX; t = strtok(NULL, ", \t\r\n"))
            snprintf(kb_codes[kb_n++], 9, "%.8s", t);
    }
    if (f)
        fclose(f);
    if (!kb_n) {
        gemsys_keyb_name(kb_codes[0]);
        kb_n = kb_codes[0][0] != 0;
    }
    return kb_n;
}

static void draw_keyb(void);
static void close_menu(int keep_title);

/* layout code put in force, for every program (_AKP), the indicator drawn again */
static void kb_use(const char *code)
{
    long rc = gemsys_keyb_set(code);
    draw_keyb();
    if (getenv("GEMTRACE")) {
        printf("GEM: the keyboard %s chosen (%ld)\n", code, rc);
        fflush(stdout);
    }
}

static void kb_draw_row(int r)
{
    short x = kb_pop[0].ob_x + kb_pop[r + 1].ob_x, y = kb_pop[0].ob_y + kb_pop[r + 1].ob_y;
    look_context(LOOK_MENU);
    aes_objc_draw(kb_pop, (short)(r + 1), MAX_DEPTH, x, y, kb_pop[r + 1].ob_width, kb_pop[r + 1].ob_height);
    look_context(LOOK_OBJECTS);
}

static void kb_hilite(int r)
{
    if (r == kb_on)
        return;
    if (kb_on >= 0) {
        kb_pop[kb_on + 1].ob_state &= (unsigned short)~OS_SELECTED;
        kb_draw_row(kb_on);
    }
    kb_on = r;
    if (r >= 0) {
        kb_pop[r + 1].ob_state |= OS_SELECTED;
        kb_draw_row(r);
    }
}

/* the row under x, y; -1 none */
static int kb_row_at(int16_t x, int16_t y)
{
    short bx = kb_pop[0].ob_x, by = kb_pop[0].ob_y;
    if (x < bx || x >= bx + kb_pop[0].ob_width || y < by || y >= by + kb_pop[0].ob_height)
        return -1;
    return (y - by) / KB_ROW_H;
}

/* the drop-down under the indicator: the person's layouts, the one in force ticked */
static void kb_show(void)
{
    if (open_.title >= 0)
        close_menu(0);
    int n = kb_list(), held = n ? wind_hold(1) : 0;
    if (!n || !held) {                          /* a program holds the screen: not now */
        if (getenv("GEMTRACE")) {
            printf("GEM: the keyboards' menu not opened: %d keyboards, the screen %s\n", n,
                   held ? "free" : "held");
            fflush(stdout);
        }
        return;
    }
    char now[9] = "";
    gemsys_keyb_name(now);
    short w = 0;
    for (int k = 0; k < kb_n; k++) {
        snprintf(kb_rows[k], sizeof(kb_rows[k]), "    %-3s %s  ", kb_codes[k], gemsys_keyb_long_name(kb_codes[k]));
        short tw = (short)aes_text_width(kb_rows[k]);
        if (tw > w)
            w = tw;
    }
    w = (short)(w + 8);
    short h = (short)(kb_n * KB_ROW_H), x = (short)(kb_x + kb_w + 6 - w), y = (short)(WF_MENU_H - 1);
    if (x > (short)gs->width - w - 2)           /* under the indicator, on the screen */
        x = (short)(gs->width - w - 2);
    if (x < 0)
        x = 0;
    kb_pop[0] = (OBJECT){ -1, 1, (short)kb_n, G_BOX, 0, 0, { .index = 0xFF1100L }, x, y, w, h };
    for (int k = 0; k < kb_n; k++)
        kb_pop[k + 1] = (OBJECT){ (short)(k + 1 < kb_n ? k + 2 : 0), -1, -1, G_STRING,
                                  (unsigned short)(OF_SELECTABLE | (k + 1 == kb_n ? OF_LASTOB : 0)),
                                  (unsigned short)(strcmp(kb_codes[k], now) ? 0 : OS_CHECKED),
                                  { .free_string = kb_rows[k] }, 0, (short)(k * KB_ROW_H), w, KB_ROW_H };
    keep(0, (short)(x - 1), (short)(y - 1), (short)(w + 4), (short)(h + 4));
    look_context(LOOK_MENU);
    aes_objc_draw(kb_pop, 0, MAX_DEPTH, (short)(x - 1), (short)(y - 1), (short)(w + 4), (short)(h + 4));
    look_context(LOOK_OBJECTS);
    kb_open = 1;
    kb_on = -1;
    if (getenv("GEMTRACE")) {                   /* the gates' */
        printf("GEM: the keyboards' menu at %d,%d %dx%d, %d rows of %d\n", x, y, w, h, kb_n, KB_ROW_H);
        fflush(stdout);
    }
}

static void kb_close(void)
{
    give_back(0);
    kb_open = 0;
    kb_on = -1;
    wind_hold(0);
}

/* Ctrl+Shift let go (the kernel counts the chords): the next layout of the person's list -- with two or more;
 * with one, the kernel's own swap of a dual keyboard's halves (Greek's Latin letters), as before */
static void kb_chords(void)
{
    static long seen = -1;
    static time_t inf_at = -1;
    struct stat st;
    time_t at = stat(gem_lang_inf(), &st) ? 0 : st.st_mtime;
    if (at != inf_at) {                         /* the list as the Desktop last wrote it */
        inf_at = at;
        gemsys_keyb_halves(kb_list() < 2);
    }
    long c = gemsys_keyb_chords();
    if (c < 0)
        return;
    if (seen < 0 || c == seen || kb_open) {
        seen = c;
        return;
    }
    seen = c;
    if (kb_list() < 2)
        return;
    char now[9] = "";
    gemsys_keyb_name(now);
    int k = 0;
    while (k < kb_n && strcmp(kb_codes[k], now))
        k++;
    kb_use(kb_codes[k < kb_n ? (k + 1) % kb_n : 0]);
}

/* ---- the network's details: the mouse resting on its icon ---------------------------------------------------- */

#define TIP_MAX         (3 + NET_MAX)
#define TIP_ROW_H       19
#define TIP_WAIT        500                 /* ms the mouse rests on the icon before they show */
#define TIP_LAST        10000               /* ms they stay, the screen the server's meanwhile */
static OBJECT tip[1 + TIP_MAX];
static char tip_rows[TIP_MAX][128];
static int tip_n, tip_open, tip_done;       /* tip_done: shown, not again until the mouse leaves the icon */
static int64_t hover_at = -1, tip_at;    /* gem_now()'s: ms since 1970, past a 32-bit long (the Pi's,
                                            * whose (long) went negative and never rested, 2026-12-21) */

static int on_net(int16_t x, int16_t y)
{
    return y < WF_MENU_H - 1 && x >= net_x - 4 && x < net_x + NET_ICON + 4;
}

static void tip_close(void)
{
    if (!tip_open)
        return;
    give_back(0);
    tip_open = 0;
    wind_hold(0);
    if (getenv("GEMTRACE")) {
        printf("GEM: the network's details closed\n");
        fflush(stdout);
    }
}

static void tip_show(int64_t now)
{
    if (tip_open || open_.title >= 0 || kb_open || snd_open || !wind_hold(1)) {
        static int64_t said = -1;                  /* not now: a menu open, or a program holds the screen */
        if (getenv("GEMTRACE") && said != hover_at) {   /* (the gates': why, once a rest) */
            said = hover_at;
            printf("GEM: the network's details not now:%s%s%s%s%s\n", tip_open ? " open" : "",
                   open_.title >= 0 ? " a menu" : "", kb_open ? " the keyboards'" : "", snd_open ? " the sound's" : "",
                   !tip_open && open_.title < 0 && !kb_open && !snd_open ? " the screen held" : "");
            fflush(stdout);
        }
        return;
    }
    words_now();
    int kind = net_probe();
    if (kind != net_kind) {
        net_set(kind);
        draw_status();
    }
    tip_n = 0;
    snprintf(tip_rows[tip_n++], sizeof(tip_rows[0]), "%s",
             net_kind ? A_("Connected to the network") : A_("Not connected to a network"));
    for (int k = 0; k < nnets && tip_n < TIP_MAX - 2; k++) {
        struct netif *n = &nets[k];
        char sig[48] = "";
        if (n->wifi && n->up && n->signal >= 0)
            snprintf(sig, sizeof(sig), ", %s %d%%", A_("signal"), n->signal);
        snprintf(tip_rows[tip_n++], sizeof(tip_rows[0]), "%s (%s): %s%s", n->name, n->wifi ? A_("Wi-Fi") : A_("wired"),
                 !n->up ? A_("not connected") : n->addr[0] ? n->addr : A_("no address"), sig);
    }
    if (net_gw[0])
        snprintf(tip_rows[tip_n++], sizeof(tip_rows[0]), "%s %s", A_("Gateway:"), net_gw);
    if (net_dns[0])
        snprintf(tip_rows[tip_n++], sizeof(tip_rows[0]), "%s %s", A_("Name servers:"), net_dns);
    short w = 0;
    for (int k = 0; k < tip_n; k++) {
        short tw = (short)aes_text_width(tip_rows[k]);
        if (tw > w)
            w = tw;
    }
    w = (short)(w + 16);
    short h = (short)(tip_n * TIP_ROW_H + 4), y = (short)(WF_MENU_H + 1);
    short x = (short)(net_x + NET_ICON / 2 - w / 2);    /* under the icon, on the screen */
    if (x > (short)gs->width - w - 2)
        x = (short)(gs->width - w - 2);
    if (x < 0)
        x = 0;
    tip[0] = (OBJECT){ -1, 1, (short)tip_n, G_BOX, 0, 0, { .index = 0xFF1100L }, x, y, w, h };
    for (int k = 0; k < tip_n; k++)
        tip[k + 1] = (OBJECT){ (short)(k + 1 < tip_n ? k + 2 : 0), -1, -1, G_STRING,
                               (unsigned short)(k + 1 == tip_n ? OF_LASTOB : 0), 0, { .free_string = tip_rows[k] },
                               8, (short)(2 + k * TIP_ROW_H), (short)(w - 16), TIP_ROW_H };
    keep(0, (short)(x - 1), (short)(y - 1), (short)(w + 4), (short)(h + 4));
    look_context(LOOK_MENU);
    aes_objc_draw(tip, 0, MAX_DEPTH, (short)(x - 1), (short)(y - 1), (short)(w + 4), (short)(h + 4));
    look_context(LOOK_OBJECTS);
    tip_open = tip_done = 1;
    tip_at = now;
    if (getenv("GEMTRACE")) {                   /* the gates' */
        printf("GEM: the network's details at %d,%d %dx%d:", x, y, w, h);
        for (int k = 0; k < tip_n; k++)
            printf("%s %s", k ? " |" : "", tip_rows[k]);
        printf("\n");
        fflush(stdout);
    }
}

/* the mouse moved (menu_motion): onto the icon, the wait begins; off it, the details closed */
static void tip_motion(int16_t x, int16_t y)
{
    if (on_net(x, y)) {
        if (hover_at < 0 && !tip_done) {
            hover_at = gem_now();
            if (getenv("GEMTRACE")) {           /* (the gates') */
                printf("GEM: the network's icon: the mouse on it\n");
                fflush(stdout);
            }
        }
        return;
    }
    hover_at = -1;
    tip_done = 0;
    tip_close();
}

/* ---- the sound's control: a click on its icon -- the level, a slider that sets it, Mute ------------------------- */

#define SND_PW          212
#define SND_TRACK_X     12
#define SND_TRACK_Y     28
#define SND_TRACK_H     12
#define SND_MUTE_Y      46
static OBJECT sp[5];
static char sp_label[64], sp_mute[48];
static short sp_x, sp_y;

static int on_snd(int16_t x, int16_t y)
{
    return y < WF_MENU_H - 1 && x >= snd_x - 4 && x < snd_x + NET_ICON + 4;
}

static void sp_build(void)
{
    if (snd.fd < 0)
        snprintf(sp_label, sizeof(sp_label), "%s", A_("No sound device"));
    else
        snprintf(sp_label, sizeof(sp_label), "%s  %d%%", A_("Volume"), snd.level);
    snprintf(sp_mute, sizeof(sp_mute), "    %s", A_("Mute"));
    short tw = SND_PW - 2 * SND_TRACK_X, fw = (short)(tw * snd.level / 100);
    sp[0] = (OBJECT){ -1, 1, 4, G_BOX, 0, 0, { .index = 0xFF1100L }, sp_x, sp_y, SND_PW, SND_MUTE_Y + 21 };
    sp[1] = (OBJECT){ 2, -1, -1, G_STRING, 0, 0, { .free_string = sp_label }, 8, 4, SND_PW - 16, 19 };
    sp[2] = (OBJECT){ 4, 3, 3, G_BOX, 0, 0, { .index = 0x00011100L }, SND_TRACK_X, SND_TRACK_Y, tw, SND_TRACK_H };
    sp[3] = (OBJECT){ 2, -1, -1, G_BOX, (unsigned short)(fw > 0 && snd.fd >= 0 ? 0 : OF_HIDETREE), 0,
                      { .index = 0x00001171L }, 0, 0, fw, SND_TRACK_H };
    sp[4] = (OBJECT){ 0, -1, -1, G_STRING, OF_SELECTABLE | OF_LASTOB,
                      (unsigned short)((snd.muted ? OS_CHECKED : 0) | (snd.fd < 0 ? OS_DISABLED : 0)),
                      { .free_string = sp_mute }, 0, SND_MUTE_Y, SND_PW, 19 };
}

static void sp_draw(void)
{
    sp_build();
    look_context(LOOK_MENU);
    aes_objc_draw(sp, 0, MAX_DEPTH, (short)(sp_x - 1), (short)(sp_y - 1), SND_PW + 4, (short)(sp[0].ob_height + 4));
    look_context(LOOK_OBJECTS);
}

static void snd_said(const char *what)
{
    if (getenv("GEMTRACE")) {
        printf("GEM: the sound %s: %d%%%s\n", what, snd.level, snd.muted ? ", muted" : "");
        fflush(stdout);
    }
}

static void snd_show(void)
{
    if (open_.title >= 0)
        close_menu(0);
    if (!wind_hold(1)) {                        /* a program holds the screen: not now */
        if (getenv("GEMTRACE")) {
            printf("GEM: the sound's control not opened: the screen held\n");
            fflush(stdout);
        }
        return;
    }
    words_now();
    sp_x = (short)(snd_x + NET_ICON / 2 - SND_PW / 2);
    if (sp_x > (short)gs->width - SND_PW - 2)
        sp_x = (short)(gs->width - SND_PW - 2);
    sp_y = (short)(WF_MENU_H - 1);
    sp_build();
    keep(0, (short)(sp_x - 1), (short)(sp_y - 1), SND_PW + 4, (short)(sp[0].ob_height + 4));
    sp_draw();
    snd_open = 1;
    snd_drag = 0;
    if (getenv("GEMTRACE")) {                   /* the gates' */
        printf("GEM: the sound's control at %d,%d %dx%d: track at %d,%d %dx%d, Mute at %d,%d; %s, mute %s\n", sp_x,
               sp_y, SND_PW, sp[0].ob_height, sp_x + SND_TRACK_X, sp_y + SND_TRACK_Y, SND_PW - 2 * SND_TRACK_X,
               SND_TRACK_H, sp_x + 40, sp_y + SND_MUTE_Y + 9, sp_label, snd.muted ? "on" : "off");
        fflush(stdout);
    }
}

static void snd_close(void)
{
    if (!snd_open)
        return;
    give_back(0);
    snd_open = snd_drag = 0;
    wind_hold(0);
    if (getenv("GEMTRACE")) {
        printf("GEM: the sound's control closed\n");
        fflush(stdout);
    }
}

/* the level where x is on the track */
static void snd_level_at(int16_t x)
{
    short tw = SND_PW - 2 * SND_TRACK_X;
    int lv = ((x - (sp_x + SND_TRACK_X)) * 100 + tw / 2) / tw;     /* (to the nearest) */
    lv = lv < 0 ? 0 : lv > 100 ? 100 : lv;
    if (snd.fd < 0 || lv == snd.level)
        return;
    snd.level = lv;
    snd_apply();
    snd_save();
    sp_draw();
    draw_status();
    snd_said("level");
}

/* a press while the control is open: the track, Mute, or elsewhere (it closes) -- 1 always, the press its */
static int snd_press(int16_t x, int16_t y)
{
    short tx = (short)(sp_x + SND_TRACK_X), ty = (short)(sp_y + SND_TRACK_Y);
    if (x >= tx - 4 && x < tx + SND_PW - 2 * SND_TRACK_X + 4 && y >= ty - 5 && y < ty + SND_TRACK_H + 5) {
        snd_drag = 1;
        snd_level_at(x);
        return 1;
    }
    if (snd.fd >= 0 && x >= sp_x && x < sp_x + SND_PW && y >= sp_y + SND_MUTE_Y && y < sp_y + SND_MUTE_Y + 19) {
        snd.muted = !snd.muted;
        snd_apply();
        snd_save();
        sp_draw();
        draw_status();
        snd_said(snd.muted ? "muted" : "on");
        return 1;
    }
    if (x >= sp_x && x < sp_x + SND_PW && y >= sp_y && y < sp_y + sp[0].ob_height)
        return 1;                               /* in the control, nothing there */
    snd_close();
    return 1;
}

/* the bar's right looked at again (menu_keyb_tick): the time each second, the network every two; the details shown
 * once the mouse has rested, closed after a while */
static void status_tick(int64_t t)
{
    static int64_t clock_when = -100000, net_when = -100000;
    if (t - clock_when >= 1000 || t < clock_when) {
        clock_when = t;
        char c[32];
        words_now();
        clock_string(c, sizeof(c), 0);
        if (strcmp(c, clock_text))
            draw_status();                      /* (said there) */
    }
    if (t - net_when >= 2000 || t < net_when) {
        net_when = t;
        int k = net_probe();
        if (k != net_kind) {
            net_set(k);
            draw_status();
        }
    }
    if (hover_at >= 0 && !tip_open && t - hover_at >= TIP_WAIT && on_net(gs->mx, gs->my)) {
        tip_show(t);
        if (tip_open)                           /* not shown (a program held the screen, a menu open): again at the */
            hover_at = -1;                      /* next tick, the mouse still resting there (a slow machine's redraw) */
    }
    if (tip_open && t - tip_at >= TIP_LAST)
        tip_close();
}

/* from GEM.PRG's loop: Ctrl+Shift looked at each time; the layout every 250 ms, drawn again when another */
void menu_keyb_tick(void)
{
    static char last[9];
    static int64_t when;
    int64_t t = gem_now();                   /* C9b5c: clock() is a process's CPU time, which the bare-metal edition keeps none of */
    status_tick(t);
    if (t - when < 100 && t >= when)
        return;
    kb_chords();
    if (t - when < 250 && t >= when)
        return;
    when = t;
    char n[9] = "";
    gemsys_keyb_name(n);
    if (strcmp(n, last)) {
        memcpy(last, n, sizeof(last));
        draw_keyb();
        if (getenv("GEMTRACE")) {               /* C9b5d: desk64.py's */
            printf("GEM: the keyboard indicator says %s\n", n);
            fflush(stdout);
        }
    }
}

static void draw_bar(void)
{
    short w = (short)gs->width;
    gem_cursor_off();
    short p[4] = { 0, 0, (short)(w - 1), (short)(WF_MENU_H - 2) };
    vs_clip(vh, 0, p);
    vsf_color(vh, LOOK_PEN(TC_BAR));
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    vr_recfl(vh, p);
    gem_cursor_on();
    status_layout();                            /* the bar's right: where the program's titles end */
    if (owner >= 0 && tree) {
        look_context(LOOK_MENU_BAR);            /* GEM's white and black the bar's (G6c) */
        aes_objc_draw(tree, bar_obj, MAX_DEPTH, 0, 0, st_left, (short)(WF_MENU_H - 1));
        look_context(LOOK_OBJECTS);
        if (getenv("GEMTRACE_MENU") && active > 0) {    /* the gates': each title's words and middle, when they change */
            static char said[1024];
            char line[1024];
            int n = snprintf(line, sizeof(line), "GEM: the bar's titles:");
            for (int k = 0; nth(active, k) >= 0 && n < (int)sizeof(line) - 80; k++) {
                short t = nth(active, k), tx, ty;
                GRECT tr;
                const char *s = tree[t].ob_spec.free_string ? tree[t].ob_spec.free_string : "";
                while (*s == ' ' || *s == '\x02')
                    s++;
                aes_objc_offset(tree, t, &tx, &ty);
                ob_rect(tree, t, &tr);
                n += snprintf(line + n, sizeof(line) - (size_t)n, " \"%.*s\" %d,%d;", (int)strcspn(s, " "), s,
                              tx + tr.g_w / 2, ty + tr.g_h / 2);
            }
            if (strcmp(line, said)) {
                snprintf(said, sizeof(said), "%s", line);
                printf("%s\n", line);
                fflush(stdout);
            }
        }
    }
    status_paint(st_left);                      /* the keyboard in force (D104), the network, the time */
}

void menu_redraw(void)
{
    draw_bar();
}

/* the desktop's owner changed: the bar's first title built again -- "Desk" the Desktop's, a GEM68 program's own
 * name while it has its own desk (the Desktop's back when that program ends) */
void menu_desk_changed(void)
{
    if (owner >= 0 && tree && open_.title < 0) {
        build();
        draw_bar();
    }
}

/* obj drawn again in its place: from the box behind it -- the bar for a
 * title (its active part an IBOX), a drop-down for an item -- since a
 * title or an item has no ground of its own: drawn alone, a title let go
 * kept its inverted box and the next selection inverted it back */
static void redraw_obj(short obj)
{
    short x, y;
    GRECT r;
    aes_objc_offset(tree, obj, &x, &y);
    ob_rect(tree, obj, &r);
    short from = ob_parent(tree, obj);
    if (from == active || from == NIL)
        from = bar_obj;
    look_context(from == bar_obj ? LOOK_MENU_BAR : LOOK_MENU);
    aes_objc_draw(tree, from, MAX_DEPTH, x, y, r.g_w, r.g_h);
    look_context(LOOK_OBJECTS);
}

static void state_of(short obj, unsigned on, int set)
{
    if (obj < 0)
        return;
    unsigned s = ob_state(tree, obj);
    set_state(tree, obj, set ? s | on : s & ~on);
    redraw_obj(obj);
}

/* ---- the drop-downs ----------------------------------------------------------------- */

static const struct gem_msub *sub_of(short item)
{
    for (uint32_t k = 0; copy && k < copy->nsub; k++)
        if (copy->sub[k].at == item)
            return &copy->sub[k];
    return NULL;
}

static void show_box(int lv, short box, short x, short y)
{
    GRECT r;
    ob_rect(tree, box, &r);
    if (x + r.g_w > (short)gs->width)
        x = (short)(gs->width - r.g_w);
    short px = 0, py = 0, parent = ob_parent(tree, box);
    if (parent != NIL)
        aes_objc_offset(tree, parent, &px, &py);
    set_xy(tree, box, (short)(x - px), (short)(y - py));
    keep(lv, (short)(x - 1), (short)(y - 1), (short)(r.g_w + 4), (short)(r.g_h + 4));
    look_context(LOOK_MENU);
    aes_objc_draw(tree, box, MAX_DEPTH, (short)(x - 1), (short)(y - 1), (short)(r.g_w + 4), (short)(r.g_h + 4));
    look_context(LOOK_OBJECTS);
    open_.box[lv] = box;
    open_.on[lv] = -1;
    if (getenv("GEMTRACE_MENU")) {          /* the gates': each row's words and its middle on the screen */
        char line[1024];
        int n = snprintf(line, sizeof(line), "GEM: drop-down %d at %d,%d %dx%d:", lv, x, y, r.g_w, r.g_h);
        for (int k = 0; nth(box, k) >= 0 && n < (int)sizeof(line) - 80; k++) {
            short it = nth(box, k);
            GRECT ir;
            const char *s = (tree[it].ob_type & 0xFF) == G_STRING && tree[it].ob_spec.free_string ?
                            tree[it].ob_spec.free_string : "";
            while (*s == ' ' || (*s > 0 && *s < ' '))      /* (the words: a submenu's mark, \1, left out) */
                s++;
            ob_rect(tree, it, &ir);
            n += snprintf(line + n, sizeof(line) - (size_t)n, " \"%.40s\" %d,%d;", s, x + ir.g_x + ir.g_w / 2,
                          y + ir.g_y + ir.g_h / 2);     /* (an item's place is the box's) */
        }
        printf("%s\n", line);
        fflush(stdout);
    }
}

static void close_level(int lv)
{
    if (open_.box[lv] < 0)
        return;
    if (open_.on[lv] >= 0)
        set_state(tree, open_.on[lv], ob_state(tree, open_.on[lv]) & ~(unsigned)OS_SELECTED);
    give_back(lv);
    open_.box[lv] = open_.on[lv] = -1;
}

static void close_menu(int keep_title)
{
    close_level(1);
    close_level(0);
    if (open_.title >= 0 && !keep_title)
        state_of(open_.title, OS_SELECTED, 0);
    open_.title = -1;
    open_.from = -1;
    wind_hold(0);
}

static void open_title(short title)
{
    int k = k_of(title, active);
    short box = k >= 0 && screen_obj > 0 ? nth(screen_obj, k) : -1;
    if (box < 0 || (ob_state(tree, title) & OS_DISABLED))
        return;
    if (open_.title < 0 && !wind_hold(1))
        return;                             /* a program holds the screen: not now */
    open_.title = title;
    state_of(title, OS_SELECTED, 1);
    short tx, ty;
    GRECT tr;
    aes_objc_offset(tree, title, &tx, &ty);
    ob_rect(tree, title, &tr);
    show_box(0, box, tx, (short)(ty + tr.g_h));
}

static short title_at(short x, short y)
{
    if (!tree || y >= WF_MENU_H - 1)
        return -1;
    short o = aes_objc_find(tree, active, MAX_DEPTH, x, y);
    return o > 0 && o != active && (ob_type(tree, o) == G_TITLE || ob_type(tree, o) == G_IMAGE) ? o : -1;
}

static short item_at(int lv, short x, short y)
{
    short box = open_.box[lv];
    if (box < 0)
        return -1;
    short o = aes_objc_find(tree, box, MAX_DEPTH, x, y);
    if (o <= 0 || o == box || (ob_state(tree, o) & OS_DISABLED) || (ob_flags(tree, o) & OF_HIDETREE))
        return -1;
    return o;
}

static int in_box(short box, short x, short y)
{
    short bx, by;
    GRECT r;
    aes_objc_offset(tree, box, &bx, &by);
    ob_rect(tree, box, &r);
    return x >= bx && y >= by && x < bx + r.g_w && y < by + r.g_h;
}

static void hilite(int lv, short item)
{
    if (item == open_.on[lv])
        return;
    state_of(open_.on[lv], OS_SELECTED, 0);
    state_of(item, OS_SELECTED, 1);
    open_.on[lv] = item;
}

void menu_motion(int16_t x, int16_t y)
{
    if (snd_open) {                             /* the sound's control: its slider dragged */
        if (snd_drag && (gs->mbutton & 1))
            snd_level_at(x);
        else
            snd_drag = 0;
        return;
    }
    if (!kb_open && open_.title < 0)            /* the network's icon: its details when the mouse rests on it */
        tip_motion(x, y);
    if (kb_open) {                              /* the keyboards' menu: the row under the mouse */
        kb_hilite(kb_row_at(x, y));
        return;
    }
    if (owner < 0 || !tree)
        return;
    if (copy && copy->seq != seen && open_.title < 0) {
        build();
        draw_bar();
    }
    short t = title_at(x, y);
    if (open_.title < 0) {
        if (t >= 0)
            open_title(t);
        return;
    }
    if (t >= 0) {                           /* another title: its menu instead */
        if (t != open_.title) {
            close_menu(0);
            open_title(t);
        }
        return;
    }
    if (open_.box[1] >= 0 && in_box(open_.box[1], x, y)) {
        hilite(1, item_at(1, x, y));
        return;
    }
    short i0 = item_at(0, x, y);
    if (i0 < 0)
        return;                             /* off the menus: as it is, until a press */
    if (i0 == open_.on[0])
        return;
    close_level(1);
    hilite(0, i0);
    const struct gem_msub *s = sub_of(i0);
    if (s && s->root > 0 && s->root < nobj) {   /* its submenu, to its right */
        short ix, iy;
        GRECT ir;
        aes_objc_offset(tree, i0, &ix, &iy);
        ob_rect(tree, i0, &ir);
        open_.from = i0;
        show_box(1, s->root, (short)(ix + ir.g_w), iy);
    }
}

/* A choice made with a press: its message held until the button is let go, as TOS's screen manager gave it -- the
 * release the menu's, not a button change for the program that is told (Calamus waits for the button to go up after
 * its menu's Quit: that release came to it as a press on its desktop, 2026-12-07) */
static int16_t held_msg[8];
static int held_to = -1;

static void tell(int to, const int16_t m[8])
{
    if (gs->mbutton) {
        memcpy(held_msg, m, sizeof(held_msg));
        held_to = to;
        return;
    }
    gem_message(to, m);
}

/* the buttons up: a choice held, told */
void menu_released(void)
{
    if (held_to >= 0) {
        int to = held_to;
        held_to = -1;
        gem_message(to, held_msg);
    }
}

static void selected(short title, short box, short item)
{
    if (desk_box >= 0 && box == desk_box && item >= nobj + X_ACC && item < nobj + X_END) {    /* an accessory's */
        int a = item - (nobj + X_ACC);
        if (accs[a].id >= 0) {
            int16_t m[8] = { AC_OPEN, 0, 0, accs[a].id, accs[a].id, 0, 0, 0 };
            tell(accs[a].ap_id, m);
        }
        state_of(title, OS_SELECTED, 0);
        return;
    }
    short in_tree = item;
    for (uint32_t s = 0; copy && s < copy->nsub; s++)    /* a submenu's item: its own tree's number */
        if (box == copy->sub[s].root) {
            short first = copy->sub[s].root;
            while (first > 0 && !(copy->o[first - 1].flags & OF_LASTOB))
                first--;                    /* back to its tree's first object */
            in_tree = (short)(item - first);
        }
    int16_t m[8] = { MN_SELECTED, 0, 0, title, in_tree, 0, 0, box };
    tell(owner, m);
}

/* A key pressed: the item it is the key of, in the bar of slot's program, chosen (MN_SELECTED) -- 1, the key the menu's;
 * 0 not.  ks the shift keys, as TOS's: 4 Control, 8 Alt. */
int menu_accel(int slot, int16_t key, int16_t ks)
{
    if (slot != owner || !tree || open_.title >= 0)
        return 0;
    uint8_t ascii = (uint8_t)(key & 0xFF), scan = (uint8_t)((key >> 8) & 0xFF);
    for (int k = 0; k < naccel; k++) {
        if (tree[accel[k].item].ob_state & OS_DISABLED)
            continue;
        int hit = 0;
        switch (accel[k].kind) {
        case 1: {                           /* Ctrl and a letter: its control character; Tab, Return and Backspace's
                                               letters (I, M, H) only with Control held */
            int code = accel[k].ch - 'A' + 1;
            /* (a digit's control code is no letter's: Ctrl+0 is 0x10 as Ctrl+P is, and chose Papyrus's Print as
             * well as its Plain; the main block's digits and signs 0x02-0x0D, the keypad's 0x63-0x72) */
            int digit = (scan >= 0x02 && scan <= 0x0D) || (scan >= 0x63 && scan <= 0x72);
            hit = (ks & 4) ? ((ascii == code && !digit) || scan == letter_scan((char)accel[k].ch))
                           : (ascii == code && code != 8 && code != 9 && code != 13);
            if (accel[k].shift && !(ks & 3))
                hit = 0;
            break;
        }
        case 2:                             /* (Shift as the item says: HiSoft's Save is Shift+Alt+S, Save As Alt+S) */
            hit = (ks & 8) && scan == letter_scan((char)accel[k].ch) && !!(ks & 3) == accel[k].shift;
            break;
        case 3:
            hit = !(ks & 12) && ascii == 0 && scan == 0x3A + accel[k].ch;
            break;
        }
        if (hit) {
            selected(accel[k].title, accel[k].box, accel[k].item);
            return 1;
        }
    }
    return 0;
}

/* Escape while a menu is down: the menu up, nothing chosen.  An open menu holds the screen (wind_hold) -- every
 * program's drawing waits for it -- and only a click closed it: a menu opened by a stray click looked like a frozen
 * screen (2026-12-07) */
int menu_escape(int16_t key)
{
    if (open_.title < 0 || ((key >> 8) & 0xFF) != 0x01)
        return 0;
    close_menu(0);
    return 1;
}

/* the menu bar's owner, -1 none */
int menu_owner(void)
{
    return owner;
}

int menu_press(int16_t x, int16_t y)
{
    if (kb_open) {                              /* the keyboards' menu: a row chosen, or it closed */
        int r = kb_row_at(x, y);
        kb_close();
        if (r >= 0 && r < kb_n)
            kb_use(kb_codes[r]);
        return 1;
    }
    if (snd_open)                               /* the sound's control: its slider, Mute, or closed */
        return snd_press(x, y);
    int had_tip = tip_open;
    tip_close();                                /* a press anywhere: the network's details closed */
    if (y < WF_MENU_H - 1 && x >= st_left && open_.title < 0) {     /* the bar's right, the system's */
        if (kb_text[0] && x < net_x - STATUS_GAP / 2)
            kb_show();                          /* the indicator: the person's layouts (as Windows') */
        else if (on_net(x, y) && !had_tip)
            tip_show(gem_now());          /* the network's details at once */
        else if (on_snd(x, y))
            snd_show();                         /* the sound's control */
        return 1;
    }
    if (owner < 0 || !tree)
        return 0;
    if (open_.title < 0) {
        short t = title_at(x, y);
        if (t < 0)
            return 0;
        open_title(t);
        return 1;
    }
    short on = title_at(x, y);
    if (on >= 0) {                              /* a title: its menu, open -- as TOS's screen manager, never closed by */
        if (on != open_.title) {                /* a press there: the menus drop as the pointer comes onto a title, so */
            close_menu(0);                      /* a press that closed it undid what was just shown, and whether a */
            open_title(on);                     /* click on the title left a menu open hung on which came first, the */
        }                                       /* pointer's move or the press (ax0's LISTS after New, 2026-12-08) */
        return 1;
    }
    short title = open_.title;
    short i1 = item_at(1, x, y), i0 = item_at(0, x, y);
    short box = i1 >= 0 ? open_.box[1] : open_.box[0];
    short item = i1 >= 0 ? i1 : i0;
    if (item >= 0 && sub_of(item))
        return 1;                           /* an item with a submenu: it stays open */
    if (item >= 0) {
        close_menu(1);                      /* the title left selected, until menu_tnormal */
        selected(title, box, item);
    } else {
        close_menu(0);
    }
    return 1;
}

/* ---- the calls --------------------------------------------------------------------- */

/* The bars a program's covers (D130): the Desktop's under a console window's, a program's under another's.  When the
 * program whose bar is shown ends or takes its bar away, the one it covered is shown again -- most recent first, one that
 * is still there. */
static int below[16], nbelow;

static void uncover(int p)
{
    for (int k = 0; k < nbelow; k++)
        if (below[k] == p) {
            memmove(below + k, below + k + 1, (size_t)(nbelow - k - 1) * sizeof(below[0]));
            nbelow--;
            k--;
        }
}

static void let_go_menu(void);

static void show_below(void)
{
    while (nbelow > 0) {
        int p = below[--nbelow];
        if (p == owner || p < 0 || p >= GEM_SLOTS || gs->slot[p].state == GEM_FREE)
            continue;
        char name[24];
        snprintf(name, sizeof(name), GEM_MENU, p);
        void *a = gemsys_shm_open(name, NULL);
        if (!a)
            continue;
        copy = (struct gem_menu *)a, copy_at = a;
        owner = p;
        build();
        draw_bar();
        return;
    }
}

static void let_go_menu(void)
{
    if (open_.title >= 0)
        close_menu(0);
    if (copy_at)
        gemsys_shm_close(copy_at);
    copy = NULL, copy_at = NULL;
    owner = -1;
    build();
    draw_bar();
}

void menu_gone(int i)
{
    uncover(i);
    for (int a = 0; a < ACCS; a++)
        if (accs[a].id >= 0 && accs[a].ap_id == i)
            accs[a].id = -1, accs[a].name[0] = 0;
    if (owner == i) {
        let_go_menu();
        show_below();
    }
}

/* p's menu bar shown, the one shown kept under it (appl_control's APC_TOP: the dock's click): 1, or 0 if p
 * has none */
int menu_raise(int p)
{
    if (p == owner)
        return 1;
    if (p < 0 || p >= GEM_SLOTS || gs->slot[p].state == GEM_FREE)
        return 0;
    char name[24];
    snprintf(name, sizeof(name), GEM_MENU, p);
    void *a = gemsys_shm_open(name, NULL);
    if (!a)
        return 0;
    int was = owner;
    uncover(p);
    if (was >= 0)
        let_go_menu();
    if (was >= 0 && nbelow < (int)(sizeof(below) / sizeof(below[0])))
        below[nbelow++] = was;              /* covered, not lost */
    copy = (struct gem_menu *)a, copy_at = a;
    owner = p;
    build();
    draw_bar();
    return 1;
}

int menu_call(int i)
{
    struct gem_slot *s = &gs->slot[i];
    switch (s->op) {
    case 142: {                             /* the bare-metal edition's: the program's title, whole (D130) */
        size_t n = (size_t)(s->ndata > 0 ? s->ndata : 0);
        if (n >= sizeof(s->title))
            n = sizeof(s->title) - 1;
        memcpy(s->title, s->data, n);
        s->title[n] = 0;
        s->intout[0] = 1;
        if (owner == i && open_.title < 0) {
            build();
            draw_bar();
        }
        break;
    }
    case 30:                                /* menu_bar(show): 1 show, 0 hide, -1 whose, 2 changed */
        switch (s->intin[0]) {
        case -1:
            s->intout[0] = (int16_t)owner;
            break;
        case 1: {
            uncover(i);
            if (owner >= 0 && owner != i && nbelow < (int)(sizeof(below) / sizeof(below[0])))
                below[nbelow++] = owner;    /* its bar is covered, not lost */
            if (owner >= 0)
                let_go_menu();
            char name[24];
            snprintf(name, sizeof(name), GEM_MENU, i);
            void *a = gemsys_shm_open(name, NULL);
            s->intout[0] = a != NULL;
            if (!a)
                break;
            copy = (struct gem_menu *)a, copy_at = a;
            owner = i;
            build();
            draw_bar();
            break;
        }
        case 0:
            s->intout[0] = 1;
            if (owner == i) {
                let_go_menu();
                show_below();
            }
            break;
        case 2:
            s->intout[0] = 1;
            if (owner == i && open_.title < 0) {
                build();
                draw_bar();
            }
            break;
        }
        break;
    case 35: {                              /* menu_register(ap_id; name) */
        s->intout[0] = -1;
        for (int a = 0; a < ACCS; a++)
            if (accs[a].id < 0 || !accs[a].name[0]) {
                accs[a].id = (int16_t)a;
                accs[a].ap_id = s->intin[0] >= 0 ? s->intin[0] : (int16_t)i;
                size_t n = (size_t)(s->ndata > 0 ? s->ndata : 0);
                if (n > 29)
                    n = 29;
                accs[a].name[0] = '';           /* the words a fixed indent in, as every item's (D130) */
                memcpy(accs[a].name + 1, s->data, n);
                accs[a].name[n + 1] = 0;
                s->intout[0] = (int16_t)a;
                /* a desk accessory: not the focus until its window is on top (GEM's) -- appl_init made it so,
                 * the program before it has it back */
                /* C9b6c: only a desk accessory GEM.PRG started (/System/GEM/share/accessories) -- an application's
                 * menu_register, MultiTOS's way to be listed (WinDom's ApplInit's), keeps its focus */
                int was = gem_focus_was[i];
                if (gem_is_acc(i) && gs->focus == i && was > 0 && was != i && gs->slot[was].state != GEM_FREE)
                    gs->focus = (int16_t)was;
                if (owner >= 0 && open_.title < 0) {
                    build();
                    draw_bar();
                }
                break;
            }
        break;
    }
    default:
        return 0;
    }
    gem_answer(i);
    return 1;
}

void menu_init(void)
{
    for (int a = 0; a < ACCS; a++)
        accs[a].id = -1;
    words_now();
}

/* the object library's own, in GEM.PRG: its screen is the server's
 * workstation; no window clips what it draws here */
short wind_get_grect(short handle, short field, GRECT *r)
{
    (void)handle, (void)field;
    *r = (GRECT){ 0, 0, 0, 0 };
    return 0;
}

short aes_screen_handle(void)
{
    return vh;
}

int aes_screen_width(void)
{
    return (int)gs->width;
}

int aes_screen_height(void)
{
    return (int)gs->height;
}
