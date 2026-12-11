/* GemX -- the Desktop: an icon drawn, the dock, the desktop's icons (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"

GRECT cell(short x, short y)
{
    return (GRECT){ x, y, CELL_W, CELL_H };
}

/* ---- the dock ------------------------------------------------------------------------ */

static uint32_t pen_rgb(short pen)
{
    short rgb[3];
    vq_color(vh, pen, 1, rgb);
    uint32_t v = 0;
    for (int k = 0; k < 3; k++)                 /* as the VDI draws it (vdi_level_byte) */
        v = v << 8 | (uint32_t)(((long)rgb[k] * 65535 * 2 / 1000 + 1) / 2) >> 8;
    return v;
}

/* a dock's icon in colour, laid over the panel's colour; a form's rows
 * are of whole 16-pixel words */
#define DOCK_WORDS      ((DOCK_ICON + 15) / 16)
static void draw_colour(const uint32_t *argb, GRECT r)
{
    static uint32_t px[DOCK_WORDS * 16 * DOCK_ICON];
    uint32_t ground = pen_rgb(LOOK_PEN(TC_DOCK));      /* the theme's (G6c) */
    for (int y = 0; y < DOCK_ICON; y++)
        for (int x = 0; x < DOCK_ICON; x++) {
            uint32_t s = argb[y * DOCK_ICON + x], a = s >> 24, out = 0;
            for (int sh8 = 0; sh8 < 24; sh8 += 8) {
                uint32_t fc = (s >> sh8) & 0xFF, bc = (ground >> sh8) & 0xFF;
                out |= ((fc * a + bc * (255 - a)) / 255) << sh8;
            }
            px[y * DOCK_WORDS * 16 + x] = out;
        }
    MFDB mem = { px, DOCK_ICON, DOCK_ICON, DOCK_WORDS, 0, 32, 0, 0, 0 }, scr = { 0 };
    short p[8] = { 0, 0, DOCK_ICON - 1, DOCK_ICON - 1, r.g_x, r.g_y, (short)(r.g_x + DOCK_ICON - 1),
                   (short)(r.g_y + DOCK_ICON - 1) };
    vro_cpyfm(vh, S_ONLY, p, &mem, &scr);
}

/* the icons the screen's width holds */
static int dock_max(void)
{
    int m = (sw - 16) / DOCK_SLOT;
    return m < MAXDOCK ? m : MAXDOCK;
}

/* dock[k] for the program prog: a bundle's name (NAME.INF's, in the language of the day) and picture
 * (RESOURCE's), else Install application's picture, else a program's; the file's name */
static void dock_entry(int k, const char *prog, int kept)
{
    join(dock[k].prog, sizeof(dock[k].prog), prog, "", "");
    const char *b = strrchr(prog, '/') ? strrchr(prog, '/') + 1 : prog;
    snprintf(dock[k].name, sizeof(dock[k].name), "%.*s", (int)strcspn(b, "."), b);   /* its file's name */
    aes_name(prog, dock[k].aes);
    struct anode *an = app_node(prog);             /* Install application's picture, else a program's (C9b5d) */
    int mine = an && an->aicon >= 0 && an->aicon < NINF_ICONS && inf_ok[an->aicon];
    dock[k].argb = mine ? inf_px[an->aicon] : icon_ok[ICON_PROGRAM] ? icon_px[ICON_PROGRAM] : dock_pi;
    char dir[PBUF], prg[PBUF];
    join(dir, sizeof(dir), prog, "", "");
    char *cut = strrchr(dir, '/');
    if (cut && cut > dir + 2) {
        *cut = 0;
        if (ai_is_bundle(dir, prg, sizeof(prg))) {   /* C12: a bundle, its own name and picture */
            struct ai_inf inf;
            ai_inf_read(dir, day_lang(), &inf);
            if (inf.name[0])
                snprintf(dock[k].name, sizeof(dock[k].name), "%s", inf.name);
            char ico[PBUF];                         /* its own picture before Install application's */
            if (inf.icon[0] && !strchr(inf.icon, ':') && !strchr(inf.icon, '/') && !strstr(inf.icon, "..")) {
                snprintf(ico, sizeof(ico), "%s/RESOURCE/%s", dir, inf.icon);
                if (!ico_load(ico, 32, dock[k].px))
                    dock[k].argb = dock[k].px;
            }
        }
    }
    dock[k].running = 0;
    dock[k].kept = kept;
}

/* the dock: the space bee (the Desktop), the Assistant, the console, the kept applications (~/.config/gemx/DESKTOP.INF's
 * DOCK= lines, D59, D116), then the others running (dock_marks), as many as the screen holds */
void dock_layout(void)
{
    int most = dock_max();
    ndock = 0;
    snprintf(dock[ndock].name, sizeof(dock[ndock].name), "%s", _("Desktop"));
    dock[ndock].prog[0] = 0, dock[ndock].aes[0] = 0, dock[ndock].kept = 1;
    /* the Desktop's: GemX's mascot, the space bee (2026-12-11); else the busy bee; the π drawn here the last resort */
    const uint32_t *bee = spacebee_px(32);
    if (!bee)
        bee = bee_px();
    dock[ndock++].argb = bee ? bee : dock_pi;
    /* the Assistant, right after the Desktop (X21, the user's 2026-12-02): Mentor's owl; its app when there is
     * one, else a click says it is not here yet */
    snprintf(dock[ndock].name, sizeof(dock[ndock].name), "%s", _("Assistant"));
    dock[ndock].kept = 1;
    if (access(ASSISTANT_PROG, F_OK) == 0) {
        join(dock[ndock].prog, sizeof(dock[ndock].prog), ASSISTANT_PROG, "", "");
        aes_name(ASSISTANT_PROG, dock[ndock].aes);
    } else
        dock[ndock].prog[0] = 0, dock[ndock].aes[0] = 0;
    const uint32_t *owl = mentor_px();
    dock[ndock++].argb = owl ? owl : icon_ok[ICON_PROGRAM] ? icon_px[ICON_PROGRAM] : dock_pi;
    snprintf(dock[ndock].name, sizeof(dock[ndock].name), "%s", _("Console"));  /* the console window (C9b4b) */
    dock[ndock].prog[0] = 0, dock[ndock].kept = 1;
    if (console_app[0])
        aes_name(console_app, dock[ndock].aes);
    else
        dock[ndock].aes[0] = 0;
    dock[ndock++].argb = ico_load(icon_path("TERMINAL"), 32, terminal_px) ? dock_pi : terminal_px;
    char line[PBUF];
    FILE *f = fopen(DESK_INF, "r");
    while (f && fgets(line, sizeof(line), f) && ndock < most) {
        line[strcspn(line, "\r\n")] = 0;
        if (strncasecmp(line, "DOCK=", 5) || access(line + 5, F_OK) || !strcmp(line + 5, ASSISTANT_PROG))
            continue;                               /* (the Assistant has its own place) */
        dock_entry(ndock++, line + 5, 1);
    }
    if (f)
        fclose(f);
    nkept = ndock;
    for (int j = 0; j < nrun && ndock < most; j++) {
        if (run[j].prog[0])
            dock_entry(ndock, run[j].prog, 0);
        else {                                      /* a program not in /Applications: its AES name */
            int n = 8;
            while (n > 0 && run[j].aes[n - 1] == ' ')
                n--;
            snprintf(dock[ndock].name, sizeof(dock[ndock].name), "%.*s", n, run[j].aes);
            dock[ndock].prog[0] = 0;
            dock[ndock].argb = icon_ok[ICON_PROGRAM] ? icon_px[ICON_PROGRAM] : dock_pi;
            dock[ndock].kept = 0;
        }
        snprintf(dock[ndock].aes, sizeof(dock[ndock].aes), "%s", run[j].aes);
        dock[ndock++].running = 1;
    }
    short gap = ndock > nkept ? DOCK_SLOT / 3 : 0;  /* between the kept and the others, a line */
    short pw = (short)(ndock * DOCK_SLOT + gap);    /* its slots fill it: the mouse in it is over one */
    panel = (GRECT){ (short)((sw - pw) / 2), (short)(dockr.g_y + 2), pw, (short)(DOCK_H - 4) };
    for (int k = 0; k < ndock; k++) {
        dock[k].slot = (GRECT){ (short)(panel.g_x + k * DOCK_SLOT + (k >= nkept ? gap : 0)), panel.g_y, DOCK_SLOT,
                                panel.g_h };
        dock[k].r = (GRECT){ (short)(dock[k].slot.g_x + (DOCK_SLOT - DOCK_ICON) / 2),
                             (short)(panel.g_y + (panel.g_h - DOCK_ICON) / 2), DOCK_ICON, DOCK_ICON };
    }
    dock[0].running = 1;                            /* the Desktop runs: its dot always */
    printf("DESKTOP: the dock at y %d:", dock[0].r.g_y + DOCK_ICON / 2);     /* the gates' (desk64.py's dock_at) */
    for (int k = 0; k < ndock; k++)
        printf("%s %s %d", k ? " |" : "", dock[k].name, dock[k].r.g_x + DOCK_ICON / 2);
    printf("\n");
    /* where each picture came from (the gates': no application shows the program's picture) */
    printf("DESKTOP: the dock's pictures:");
    for (int k = 0; k < ndock; k++)
        printf("%s %s %s", k ? " |" : "", dock[k].name,
               dock[k].argb == dock_pi ? "drawn" : dock[k].argb == spacebee_px(32) ? "the space bee" :
               dock[k].argb == bee_px() ? "the bee" :
               dock[k].argb == mentor_px() ? "the owl" :
               icon_ok[ICON_PROGRAM] && dock[k].argb == icon_px[ICON_PROGRAM] ?
               "program" : dock[k].argb == dock[k].px ? "its own" : "the theme's");
    printf("\n");
    fflush(stdout);
    if (T) {
        put_rect(&T->dock, panel);
        T->ndock = ndock;
        for (int k = 0; k < ndock && k < 8; k++)
            put_rect(&T->dock_icon[k], dock[k].r);
    }
}

/* DESKTOP.INF's text with prog's DOCK= line taken out and, keep, put last; a new string */
static char *dock_lines(const char *text, const char *prog, int keep)
{
    size_t n = text ? strlen(text) : 0;
    char *out = malloc(n + strlen(prog) + 16), *o = out;
    if (!out)
        return NULL;
    const char *l = text;
    while (l && *l) {
        size_t len = strcspn(l, "\n");
        size_t body = len && l[len - 1] == '\r' ? len - 1 : len;
        int mine = body == strlen(prog) + 5 && !strncasecmp(l, "DOCK=", 5) && !strncasecmp(l + 5, prog, body - 5);
        if (!mine) {
            memcpy(o, l, len);
            o += len;
            *o++ = '\n';
            if (body == len) {                      /* CR LF, as the Desktop writes its lines */
                o[-1] = '\r';
                *o++ = '\n';
            }
        }
        l += len + (l[len] == '\n');
    }
    if (keep)
        o += sprintf(o, "DOCK=%s\r\n", prog);
    *o = 0;
    return out;
}

/* prog kept in the dock (keep), or not: DESKTOP.INF's DOCK= lines, the file's and those Save desktop writes */
void dock_keep(const char *prog, int keep)
{
    char *text = NULL, l[512];
    size_t n = 0;
    FILE *f = fopen(DESK_INF, "r");
    while (f && fgets(l, sizeof(l), f)) {
        size_t k = strlen(l);
        char *more = realloc(text, n + k + 1);
        if (!more)
            break;
        text = more;
        memcpy(text + n, l, k + 1);
        n += k;
    }
    if (f)
        fclose(f);
    char *now = dock_lines(text, prog, keep);
    if (now && (f = fopen(DESK_INF, "w"))) {
        fputs(now, f);
        fclose(f);
    }
    free(now);
    free(text);
    char *kept = dock_lines(inf_kept, prog, keep);
    if (kept) {
        free(inf_kept);
        inf_kept = kept;
    }
    printf("DESKTOP: %s %s the dock\n", prog, keep ? "kept in" : "taken out of");
    fflush(stdout);
}

/* the first start's dock: NetSurf kept in it (the user can take it out); DOCKSET=1 says it was done */
void dock_defaults(void)
{
    char line[PBUF];
    FILE *f = fopen(DESK_INF, "r");
    while (f && fgets(line, sizeof(line), f))
        if (!strncasecmp(line, "DOCKSET=", 8)) {
            fclose(f);
            return;
        }
    if (f)
        fclose(f);
    static const char netsurf[] = "/Applications/NetSurf.axf/NetSurf.prg";
    if (!access(netsurf, F_OK))
        dock_keep(netsurf, 1);
    f = fopen(DESK_INF, "a");
    if (f) {
        fputs("DOCKSET=1\r\n", f);
        fclose(f);
    }
    inf_line_keep("DOCKSET=1");
}

static void draw_dock(GRECT c)
{
    GRECT a;
    if (!isect(c, panel, &a))
        return;
    clip(a);
    short p[4] = { panel.g_x, panel.g_y, (short)(panel.g_x + panel.g_w - 1), (short)(panel.g_y + panel.g_h - 1) };
    vsf_color(vh, LOOK_PEN(TC_DOCK));
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 1);
    vsl_color(vh, LOOK_PEN(TC_DOCK_FRAME));
    v_rfbox(vh, p);
    for (int k = 0; k < ndock; k++) {
        draw_colour(dock[k].argb, dock[k].r);
        if (dock[k].running) {                      /* a running application's dot, under it */
            short cx = (short)(dock[k].r.g_x + DOCK_ICON / 2), cy = (short)(panel.g_y + panel.g_h - 3);
            short m1[4] = { (short)(cx - 2), (short)(cy - 1), (short)(cx + 1), (short)(cy + 1) },
                  m2[4] = { (short)(cx - 1), (short)(cy - 2), cx, (short)(cy + 2) };
            vsf_color(vh, LOOK_PEN(TC_DOCK_MARK));
            vsf_perimeter(vh, 0);
            vr_recfl(vh, m1);
            vr_recfl(vh, m2);
        }
    }
    if (ndock > nkept) {                            /* the kept ones, then the others running */
        short x = (short)(dock[nkept].slot.g_x - DOCK_SLOT / 6);
        short l[4] = { x, (short)(panel.g_y + 6), x, (short)(panel.g_y + panel.g_h - 7) };
        vsl_color(vh, LOOK_PEN(TC_DOCK_FRAME));
        v_pline(vh, 2, l);
    }
    vs_clip(vh, 0, p);
}

/* the name of the dock's icon k over it; k -1 none */
void show_label(int k)
{
    if (label.px) {                                 /* the last gone: what is under it drawn again by GEM.PRG
                                                       -- a window may have opened there since it came */
        form_dial(FMD_FINISH, 0, 0, 0, 0, label.r.g_x, label.r.g_y, label.r.g_w, label.r.g_h);
        free(label.px);
        label.px = NULL;
    }
    hover = k;
    if (T) {
        T->hover = k;
        T->label = (struct desk_rect){ 0, 0, 0, 0 };
    }
    if (k < 0)
        return;
    short w = (short)(strlen(dock[k].name) * 8 + 20), h = 20;
    label.r = (GRECT){ (short)(dock[k].r.g_x + DOCK_ICON / 2 - w / 2), (short)(dockr.g_y - h - 4), w, h };
    short wpl = (short)((w + 15) / 16);
    label.px = calloc((size_t)wpl * 64 * h, 1);
    if (!label.px)
        return;
    MFDB mem = { label.px, w, h, wpl, 0, 32, 0, 0, 0 }, scr = { 0 };
    short p[8] = { label.r.g_x, label.r.g_y, (short)(label.r.g_x + w - 1), (short)(label.r.g_y + h - 1),
                   0, 0, (short)(w - 1), (short)(h - 1) };
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    vro_cpyfm(vh, S_ONLY, p, &scr, &mem);
    TEDINFO te = { dock[k].name, "", "", 3, 0, TE_CNTR, (short)(BLACK << 12 | BLACK << 8 | WHITE), 0, 1, 0, 0 };
    OBJECT o = { -1, -1, -1, G_BOXTEXT, OF_LASTOB, 0, { .tedinfo = &te }, label.r.g_x, label.r.g_y, w, h };
    objc_draw(&o, 0, 0, label.r.g_x, label.r.g_y, w, h);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
    if (T)
        put_rect(&T->label, label.r);
}

/* ---- the desktop's icons ------------------------------------------------------------- */

static short drive_kind(int d)
{
    if (d < 2)
        return ICON_FLOPPY;
    switch ('A' + d) {
    case 'R':
        return ICON_RAM;
    case 'Y':
        return ICON_CARD;
    case 'Z':
        return ICON_ROM;
    default:
        return ICON_DISK;
    }
}

/* the Desktop's grid: cells of an icon's size from the work area's top left (C9b5d2) */
static short grid_cols(void)
{
    short c = (short)((work.g_w - 8) / CELL_W);
    return c > 0 ? c : 1;
}

static short grid_rows(void)
{
    short r = (short)((work.g_h - 8) / CELL_H);
    return r > 0 ? r : 1;
}

static void cell_xy(short col, short row, short *x, short *y)
{
    col = col < 0 ? 0 : col >= grid_cols() ? (short)(grid_cols() - 1) : col;
    row = row < 0 ? 0 : row >= grid_rows() ? (short)(grid_rows() - 1) : row;
    *x = (short)(work.g_x + 4 + col * CELL_W);
    *y = (short)(work.g_y + 4 + row * CELL_H);
}

/* the cell a point is in */
void xy_cell(short x, short y, short *col, short *row)
{
    short c = (short)((x - work.g_x - 4) / CELL_W), r = (short)((y - work.g_y - 4) / CELL_H);
    *col = c < 0 ? 0 : c >= grid_cols() ? (short)(grid_cols() - 1) : c;
    *row = r < 0 ? 0 : r >= grid_rows() ? (short)(grid_rows() - 1) : r;
}

/* whether a desktop node is at a cell (but the node skip) */
int cell_taken(short col, short row, int skip)
{
    for (int k = 0; k < nnodes; k++) {
        if (k == skip || !is_desk_node(&nodes[k]))
            continue;
        short c = nodes[k].x >= grid_cols() ? (short)(grid_cols() - 1) : nodes[k].x;
        short r = nodes[k].y >= grid_rows() ? (short)(grid_rows() - 1) : nodes[k].y;
        if (c == col && r == row)
            return 1;
    }
    return 0;
}

/* the first free cell from col, row on, along the rows */
void free_cell(short *col, short *row)
{
    int n = grid_cols() * grid_rows(), at = *row * grid_cols() + *col;
    for (int k = 0; k < n; k++) {
        int i = (at + k) % n;
        short c = (short)(i % grid_cols()), r = (short)(i / grid_cols());
        if (!cell_taken(c, r, -1)) {
            *col = c, *row = r;
            return;
        }
    }
}

/* the desktop's icons from DESKTOP.INF's nodes: drives, the trash, the printer, shortcuts */
void desk_icons(void)
{
    nd = 0;
    for (int k = 0; k < nnodes && nd < DESK_ICONS; k++) {
        const struct anode *a = &nodes[k];
        if (!is_desk_node(a))
            continue;
        struct item *it = &dicons[nd++];
        memset(it, 0, sizeof(*it));
        it->node = (short)k;
        it->img = a->aicon >= 0 && a->aicon < NINF_ICONS ? a->aicon : -1;
        const char *b = strrchr(a->appl, '/') ? strrchr(a->appl, '/') + 1 : a->appl;
        switch (a->type) {
        case 'M': {                                 /* a volume, its path in data (deskvol.c) */
            struct volume v;
            int there = volume_of(a->data, &v) >= 0;
            snprintf(it->name, sizeof(it->name), "%s", a->appl[0] ? a->appl : there ? v.label : a->data);
            join(it->path, sizeof(it->path), a->data[0] ? a->data : "/",
                 a->data[0] && a->data[strlen(a->data) - 1] == '/' ? "" : "/", "");
            it->kind = there ? v.kind : ICON_DISK;
            it->folder = 1;
            if (it->img < 0)
                it->img = there ? v.icon : IG_HARD;
            break;
        }
        case 'T':                                   /* the trash: the recoverable Trash folder */
            snprintf(it->name, sizeof(it->name), "%s", a->appl[0] ? a->appl : _("Trash"));
            join(it->path, sizeof(it->path), trash_dir, "", "");
            it->kind = trash_items() ? ICON_TRASHFUL : ICON_TRASH;
            it->folder = 1;
            it->img = -1;                           /* empty or full, as its kind says */
            break;
        case 'O':                                   /* the printer: printing comes with C9f */
            snprintf(it->name, sizeof(it->name), "%s", a->appl[0] ? a->appl : _("Printer"));
            it->kind = ICON_FILE;
            if (it->img < 0)
                it->img = IG_PRINT;
            break;
        case 'X':                                   /* a file's shortcut */
            snprintf(it->name, sizeof(it->name), "%s", a->data[0] ? a->data : b);
            join(it->path, sizeof(it->path), a->appl, "", "");
            it->kind = kind_of(b, 0);
            if (it->img < 0)
                it->img = item_icon(a->appl, b, 0, it->kind == ICON_PROGRAM);
            break;
        case 'V':                                   /* a folder's */
            snprintf(it->name, sizeof(it->name), "%s", a->data[0] ? a->data : b);
            join(it->path, sizeof(it->path), a->appl, a->appl[0] && a->appl[strlen(a->appl) - 1] == '/' ? "" : "/", "");
            it->kind = ICON_FOLDER;
            it->folder = 1;
            {
                short own = it->img;
                bundle_dress(it, a->appl);          /* a bundle's: its program's icon (C12) */
                if (it->bundle && a->data[0] && strcasecmp(a->data, b))
                    it->label[0] = 0;               /* a label of the user's own */
                if (it->bundle && own != IG_APPL && own != IG_FOLDER)
                    it->img = own;                  /* Install icon's */
            }
            break;
        }
        cell_xy(a->x, a->y, &it->x, &it->y);
        if (T) {
            printf("DESKTOP: icon %s at %d,%d\n", it->name, it->x + ICON_X + 16, it->y + ICON_Y + 16);   /* the gates' */
            fflush(stdout);
        }
    }
}

void note_desk(void)
{
    if (!T)
        return;
    T->nicons = nd < DESK_ICONS ? nd : DESK_ICONS;
    for (int k = 0; k < T->nicons; k++) {
        T->icon[k].r = (struct desk_rect){ (short)(dicons[k].x + ICON_X), (short)(dicons[k].y + ICON_Y), 32, 32 };
        T->icon[k].kind = dicons[k].kind;
        T->icon[k].sel = dicons[k].sel;
        join(T->icon[k].name, sizeof(T->icon[k].name), dicons[k].name, "", "");
    }
}

/* the desktop's part c drawn: its icons, the dock (GEM.PRG has filled its ground) */
void desk_draw(GRECT c, int ground)
{
    GRECT v, a;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(0, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    while (v.g_w && v.g_h) {
        if (isect(v, c, &a)) {
            if (ground) {
                clip(a);
                box_fill(a, LOOK_PEN(TC_DESKTOP), look_metric(TM_DESKTOP_PATTERN) ? FIS_PATTERN : FIS_SOLID,
                         (short)look_metric(TM_DESKTOP_PATTERN));     /* GEM's green pattern in gem */
            }
            for (int k = 0; k < nd; k++) {
                GRECT b;
                if (isect(a, cell(dicons[k].x, dicons[k].y), &b))
                    draw_icon(&dicons[k], dicons[k].x, dicons[k].y, b, 1);
            }
            draw_dock(a);
        }
        wind_get(0, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
    vs_clip(vh, 0, (short[4]){ 0 });
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/* ---- folder windows ------------------------------------------------------------------ */

struct fwin *fw_of(short h)
{
    for (int k = 0; k < MAXWIN; k++)
        if (win[k].h == h && h > 0)
            return &win[k];
    return NULL;
}
