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
 */
#include "../lib/sys/gemsys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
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
 * after them; any other box is the program's own, shown as it is, the accessories after it (NAppGUI's: About, a
 * line, Quit) -- a line before them unless the box's last item is one.  Objects added after the program's, so
 * every number the program knows stays. */
static void desk_menu(short first, short desk)
{
    name_of(owner);
    if (owner == wind_desk_owner() && !gs->slot[owner].title[0])
        snprintf(prog_name, sizeof(prog_name), "\x02 %s ", "Desk");    /* (the Desktop's; a GEM68 program's own
                                                                         * desk keeps its "NAME (68K)") */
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

/* a key as a menu shows it: 1, 2 or 3 and its letter or number, or 0 */
static int parse_key(const char *k, uint8_t *ch)
{
    int kind = 0;
    if (k[0] == '^' && k[1] && !k[2]) {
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
    uint8_t ch;
    char key[16];                           /* as it is shown */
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
            size_t lead = 0;
            while (s[lead] == ' ')
                lead++;
            if (!s[lead] || s[lead] == '-')
                continue;                       /* blank, or a line */
            size_t e = strlen(s);
            while (e > lead && s[e - 1] == ' ')
                e--;
            size_t b = e;
            while (b > lead && s[b - 1] != ' ')
                b--;
            struct ikey *k = &v[nv];
            char raw[16];
            k->kind = 0;
            k->ch = 0;
            if (b > lead + 2 && s[b - 1] == ' ' && s[b - 2] == ' ' && e - b < sizeof(raw)) {
                memcpy(raw, s + b, e - b);
                raw[e - b] = 0;
                k->kind = parse_key(raw, &k->ch);
            }
            if (k->kind == 1)
                snprintf(k->key, sizeof(k->key), "Ctrl+%c", k->ch);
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
                accel[naccel].kind = (uint8_t)k->kind, accel[naccel].ch = k->ch;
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
    seen = copy->seq;
}

/* The keyboard in force at the bar's right (D104): C9b5d, the bare-metal edition's own two letters for its layout (US, GR,
 * DE, FR, UK, SF, SG, RU...), as the user asked; drawn again when it changes (menu_keyb_tick) */
#define KEYB_W          44
static char kb_text[12];
static OBJECT kb_obj[1];

static void draw_keyb(void)
{
    char n[9] = "";
    gemsys_keyb_name(n);
    snprintf(kb_text, sizeof(kb_text), "%.8s", n);
    short w = (short)gs->width;
    kb_obj[0] = (OBJECT){ -1, -1, -1, G_STRING, OF_LASTOB, 0, { .free_string = kb_text },
                          (short)(w - KEYB_W), 0, (short)(KEYB_W - 6), (short)(WF_MENU_H - 1) };
    short p[4] = { (short)(w - KEYB_W), 0, (short)(w - 1), (short)(WF_MENU_H - 2) };
    gem_cursor_off();
    vs_clip(vh, 0, p);
    vsf_color(vh, LOOK_PEN(TC_BAR));
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    vr_recfl(vh, p);
    gem_cursor_on();
    if (!kb_text[0])
        return;
    short tw = (short)aes_text_width(kb_text);
    kb_obj[0].ob_x = (short)(w - 8 - tw);
    kb_obj[0].ob_width = (short)(tw + 2);
    look_context(LOOK_MENU_BAR);
    aes_objc_draw(kb_obj, 0, MAX_DEPTH, (short)(w - KEYB_W), 0, KEYB_W, (short)(WF_MENU_H - 1));
    look_context(LOOK_OBJECTS);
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
    short h = (short)(kb_n * KB_ROW_H), x = (short)(gs->width - w - 2), y = (short)(WF_MENU_H - 1);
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

/* from GEM.PRG's loop: Ctrl+Shift looked at each time; the layout every 250 ms, drawn again when another */
void menu_keyb_tick(void)
{
    static char last[9];
    static long when;
    long t = (long)gem_now();                   /* C9b5c: clock() is a process's CPU time, which the bare-metal edition keeps none of */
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
    if (owner >= 0 && tree) {
        look_context(LOOK_MENU_BAR);            /* GEM's white and black the bar's (G6c) */
        aes_objc_draw(tree, bar_obj, MAX_DEPTH, 0, 0, (short)(w - KEYB_W), (short)(WF_MENU_H - 1));
        look_context(LOOK_OBJECTS);
    }
    draw_keyb();                                /* the keyboard in force (D104) */
}

void menu_redraw(void)
{
    draw_bar();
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

static void selected(short title, short box, short item)
{
    if (desk_box >= 0 && box == desk_box && item >= nobj + X_ACC && item < nobj + X_END) {    /* an accessory's */
        int a = item - (nobj + X_ACC);
        if (accs[a].id >= 0) {
            int16_t m[8] = { AC_OPEN, 0, 0, accs[a].id, accs[a].id, 0, 0, 0 };
            gem_message(accs[a].ap_id, m);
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
    gem_message(owner, m);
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
            break;
        }
        case 2:
            hit = (ks & 8) && scan == letter_scan((char)accel[k].ch);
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
    if (y < WF_MENU_H - 1 && x >= (int16_t)gs->width - KEYB_W && open_.title < 0) {
        kb_show();                              /* the indicator: the person's layouts (as Windows') */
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
