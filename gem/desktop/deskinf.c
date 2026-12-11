/* GemX -- the Desktop: the icon theme, DESKTOP.INF, the bundles in /Applications (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"

uint32_t icon_px[ICONS][32 * 32];
int icon_ok[ICONS];
static char icon_dir[96];                  /* the theme's folder, found */
char icon_theme[16];                /* its name: the appearance theme's `icons` (D100) */

const char *icon_path(const char *file)
{
    static char path[128];
    join(path, sizeof(path), icon_dir, file, ".ICO");
    return path;
}
#define MAXNODES        160
struct anode *nodes;
int nnodes;
char autorun[PBUF];                  /* #Z's program, "" none */
char *inf_kept;                      /* the lines kept as read */
static int inf_rev = 2;

#define INSTALLER_BUNDLE "/Applications/Install.axf"
#define INSTALLER       INSTALLER_BUNDLE "/Install.prg"

/* the live system: started from the ISO's slot (its dm-verity device gemx-live, tools/mkiso.py) */
static int live_system(void)
{
    char cmd[4096];
    int fd = open("/proc/cmdline", O_RDONLY | O_CLOEXEC);
    ssize_t n = fd >= 0 ? read(fd, cmd, sizeof(cmd) - 1) : -1;
    if (fd >= 0)
        close(fd);
    if (n <= 0)
        return 0;
    cmd[n] = 0;
    return strstr(cmd, "gemx-live,") != NULL;
}

int is_desk_node(const struct anode *a)
{
    return strchr("MTOXV", a->type) != NULL;
}

int is_app_node(const struct anode *a)
{
    return strchr("GYFP", a->type) != NULL;
}

/* the Desktop's icon numbers -- its own eight first (IG_HARD... IG_DOCU, desk/deskapp.h), then the theme's other
 * pictures; each drawn from the theme's file, else GEM's one colour of its kind (icons.h) */
const struct desk_inf_icon inf_icon[] = {
    { "DISK", N_("Hard disk"), ICON_DISK },             /* IG_HARD */
    { "FLOPPY", N_("Floppy disk"), ICON_FLOPPY },       /* IG_FLOPPY */
    { "FOLDER", N_("Folder"), ICON_FOLDER },            /* IG_FOLDER */
    { "TRASH", N_("Trash"), ICON_TRASH },               /* IG_TRASH */
    { "PRINTER", N_("Printer"), ICON_FILE, "FILE" },    /* IG_PRINT: a picture of its own with printing (C9f) */
    { "USB", N_("Removable disk"), ICON_CARD, "CARD" }, /* IG_REMOV: /media's, a USB stick mostly */
    { "PROGRAM", N_("Program"), ICON_PROGRAM },         /* IG_APPL */
    { "FILE", N_("Document"), ICON_FILE },              /* IG_DOCU */
    { "RAM", N_("RAM disk"), ICON_RAM },
    { "SYSTEM", N_("System"), ICON_ROM },
    { "CDROM", N_("CD-ROM"), ICON_DISK },
    { "TERMINAL", N_("Console"), ICON_PROGRAM },
    { "HOME", N_("Home"), ICON_DISK, "DISK" },          /* IG_HOME: the person's folder (N11b) */
    { "APPS", N_("Applications"), ICON_DISK, "DISK" },  /* IG_APPS: the Applications volume */
};
uint32_t inf_px[NINF_ICONS][32 * 32];
int inf_ok[NINF_ICONS];

static void inf_icons_load(void)
{
    for (int k = 0; k < NINF_ICONS; k++)
        inf_ok[k] = ico_load(icon_path(inf_icon[k].file), 32, inf_px[k]) == 0 ||
                    (inf_icon[k].alt && ico_load(icon_path(inf_icon[k].alt), 32, inf_px[k]) == 0);
}

/* a drive's icon number by its letter */
short drive_icon(int d)
{
    if (d < 2)
        return IG_FLOPPY;
    switch ('A' + d) {
    case 'R':
        return IG_RAM;
    case 'Y':
        return IG_REMOV;
    case 'Z':
        return IG_SYSTEM;
    default:
        return IG_HARD;
    }
}

/* the Desktop's scan_2 and scan_str: two hex digits after blanks; a string after blanks, to its '@' */
static const char *scan_2(const char *p, short *v)
{
    while (*p == ' ')
        p++;
    unsigned x = 0;
    for (int k = 0; k < 2 && isxdigit((unsigned char)*p); k++, p++)
        x = x * 16 + (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : (toupper((unsigned char)*p) - 'A' + 10));
    *v = (short)x;
    return p;
}

static const char *scan_str(const char *p, char *out, size_t n)
{
    while (*p == ' ')
        p++;
    size_t k = 0;
    while (*p && *p != '@' && *p != '\r' && *p != '\n') {
        if (k + 1 < n)
            out[k++] = *p;
        p++;
    }
    out[k] = 0;
    return *p == '@' ? p + 1 : p;
}

struct anode *node_new(char type)
{
    if (!nodes)
        nodes = calloc(MAXNODES, sizeof(*nodes));
    if (!nodes || nnodes >= MAXNODES)
        return NULL;
    struct anode *a = &nodes[nnodes++];
    memset(a, 0, sizeof(*a));
    a->type = type;
    a->aicon = a->dicon = -1;
    a->appdir = 1, a->isfull = 1;
    return a;
}

void node_free(int k)
{
    memmove(&nodes[k], &nodes[k + 1], (size_t)(nnodes - k - 1) * sizeof(*nodes));
    nnodes--;
}

/* a line of the file: a node, or kept as it is */
static void inf_line(const char *l)
{
    char t = l[1];
    const char *p = l + 2;
    if (strchr("MTOXVGYFPIND", t) && t) {
        struct anode *a = node_new(t);
        if (!a)
            return;
        if (is_desk_node(a)) {
            p = scan_2(p, &a->x);
            p = scan_2(p, &a->y);
        }
        p = scan_2(p, &a->aicon);
        p = scan_2(p, &a->dicon);
        a->aicon = a->aicon == 0xFF ? -1 : a->aicon, a->dicon = a->dicon == 0xFF ? -1 : a->dicon;
        if (*p)
            p++;                                    /* the blank before the strings */
        if (is_desk_node(a)) {
            a->letter = *p && *p != ' ' ? *p : 0;
            p += *p ? (p[1] ? 2 : 1) : 0;
        }
        p = scan_str(p, a->appl, sizeof(a->appl));
        p = scan_str(p, a->data, sizeof(a->data));
        if (strchr("GYFPIN", t) && *p == ' ' && isxdigit((unsigned char)p[1])) {
            p++;
            unsigned fl = (unsigned)(isdigit((unsigned char)*p) ? *p - '0' : toupper((unsigned char)*p) - 'A' + 10);
            a->appdir = (fl & 1) != 0;              /* INF_AT_APPDIR */
            a->isfull = (fl & 2) != 0;              /* INF_AT_ISFULL */
            short fk;
            p = scan_2(p + 1, &fk);
            a->funkey = (unsigned char)fk;
            scan_str(p, a->args, sizeof(a->args));
        }
        if ((t == 'X' || t == 'V') && inf_rev < 2) {    /* the Desktop's revision 0 and 1: the label first */
            char s[PBUF];
            snprintf(s, sizeof(s), "%s", a->appl);
            snprintf(a->appl, sizeof(a->appl), "%s", a->data);
            snprintf(a->data, sizeof(a->data), "%s", s);
        }
        return;
    }
    if (t == 'R') {
        short r;
        scan_2(p, &r);
        inf_rev = r;
        return;
    }
    if (t == 'Z') {                                 /* "#Z 01 /path/PROG.PRG@" */
        short gem;
        p = scan_2(p, &gem);
        scan_str(p, autorun, sizeof(autorun));
        return;
    }
    if (t == 'E')
        return;                                     /* deskinf_read's */
    inf_line_keep(l);
}

/* a line written back as it was read */
void inf_line_keep(const char *l)
{
    size_t n = strlen(l), have = inf_kept ? strlen(inf_kept) : 0;
    char *more = realloc(inf_kept, have + n + 3);
    if (!more)
        return;
    inf_kept = more;
    snprintf(inf_kept + have, n + 3, "%s\r\n", l);
}

/* the desktop's icons the Desktop makes when a file has none: the drives along the top from the left, the trash
 * at the foot of the left */
void inf_defaults(void)
{
    struct volume v[16];                            /* the volumes (deskvol.c), not the drives */
    int nv = volumes(v, 16);
    short col = 0;
    for (int k = 0; k < nv; k++) {
        struct anode *a = node_new('M');
        if (!a)
            break;
        a->x = col++, a->y = 0;
        a->aicon = v[k].icon;
        a->letter = 0;
        snprintf(a->appl, sizeof(a->appl), "%s", v[k].label);
        snprintf(a->data, sizeof(a->data), "%s", v[k].path);
    }
    struct anode *t = node_new('T');
    if (t) {
        t->x = 0, t->y = 0x7F;                      /* the foot: put on the grid's last row */
        t->aicon = IG_TRASH;
        t->appl[0] = 0;                             /* no label of its own: "Trash" in the language of the day */
    }
    /* the live system (X24b, X24c: started from the ISO -- its person's Desktop is new at each start): the
     * installer's icon under the drives, and the installer started with the Desktop */
    if (live_system() && !access(INSTALLER, X_OK) && (t = node_new('V')) != NULL) {
        t->x = 0, t->y = 1;
        t->aicon = IG_APPL;
        snprintf(t->appl, sizeof(t->appl), "%s", INSTALLER_BUNDLE);
        snprintf(t->data, sizeof(t->data), "%s", _("Install GemX"));
        snprintf(autorun, sizeof(autorun), "%s", INSTALLER);
    }
    /* NOTEPAD.PRG for text (the user's, 2026-10-22): its bundle's NAME.INF's types, as every bundle's
     * (bundle_types, C12) */
}

/* the file read: its nodes, #Z, the kept lines (#E is deskinf_read's); 0 read, -1 none */
int inf_read(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    nnodes = 0;
    autorun[0] = 0;
    free(inf_kept);
    inf_kept = NULL;
    inf_rev = 2;
    char l[PBUF * 2 + 200];
    while (fgets(l, sizeof(l), f)) {
        l[strcspn(l, "\r\n")] = 0;
        if (l[0] == '#' && l[1])
            inf_line(l);
        else if (l[0])
            inf_line_keep(l);                   /* DOCK=, and the like: ours, kept */
    }
    fclose(f);
    int desk = 0;
    for (int k = 0; k < nnodes; k++)
        desk += is_desk_node(&nodes[k]);
    if (!desk)
        inf_defaults();
    return 0;
}

/* Save desktop: the whole file, as the Desktop writes it -- 0, or -1 */
int inf_write(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f)
        return -1;
    fprintf(f, "#R 02\r\n");
    for (int k = 0; k < nnodes; k++)
        if (autorun[0] && is_app_node(&nodes[k]) && !strcasecmp(nodes[k].appl, autorun))
            fprintf(f, "#Z %02X %s@\r\n", nodes[k].type == 'G' || nodes[k].type == 'Y', autorun);
    fputs(deskinf_e_line(), f);
    if (inf_kept)
        fputs(inf_kept, f);
    for (int k = 0; k < nnodes; k++) {
        const struct anode *a = &nodes[k];
        fprintf(f, "#%c", a->type);
        if (is_desk_node(a))
            fprintf(f, " %02X %02X", a->x & 0xFF, a->y & 0xFF);
        fprintf(f, " %02X %02X", a->aicon & 0xFF, a->dicon & 0xFF);
        if (is_desk_node(a))
            fprintf(f, " %c", a->letter ? a->letter : ' ');
        fprintf(f, " %s@ %s@", a->appl, a->data);
        if (strchr("GYFPIN", a->type))
            fprintf(f, " %X%02X %s@", (a->appdir ? 1 : 0) | (a->isfull ? 2 : 0), a->funkey, a->args);
        fprintf(f, "\r\n");
    }
    return fclose(f) ? -1 : 0;
}

/* a pattern of a list ("*.TXT,*.DOC") a name matches */
int wild_list(const char *list, const char *name)
{
    char one[64];
    while (*list) {
        size_t n = strcspn(list, ",; ");
        snprintf(one, sizeof(one), "%.*s", (int)n, list);
        if (one[0] && wild(one, name))
            return 1;
        list += n;
        while (*list == ',' || *list == ';' || *list == ' ')
            list++;
    }
    return 0;
}

/* whether a list is all wildcards, "*.*": its application the default viewer (the Desktop's is_viewer) */
int all_wild(const char *s)
{
    if (!s[0])
        return 0;
    for (; *s; s++)
        if (*s != '*' && *s != '?' && *s != '.')
            return 0;
    return 1;
}

/* the installed application whose program path is (exactly), or NULL */
struct anode *app_node(const char *path)
{
    for (int k = 0; k < nnodes; k++)
        if (is_app_node(&nodes[k]) && nodes[k].appl[0] != '*' && !strcasecmp(nodes[k].appl, path))
            return &nodes[k];
    return NULL;
}

/* the icon number a window's item has: a mask's (#I, #N, #D), an application's own, else -1 (its kind's) */
short item_icon(const char *path, const char *name, int folder, int prog)
{
    if (prog) {
        struct anode *a = app_node(path);
        if (a && a->aicon >= 0)
            return a->aicon;
    }
    for (int k = 0; k < nnodes; k++) {
        const struct anode *a = &nodes[k];
        char want = folder ? 'D' : prog ? 'I' : 'N';
        if (a->type != want || !a->data[0] || all_wild(a->data))
            continue;
        if (wild_list(a->data, name))
            return folder || !prog ? a->dicon : a->aicon >= 0 ? a->aicon : a->dicon;
    }
    return -1;
}

void icons_load(const char *name)
{
    static const char *const at[] = { "/System/GEM/libexec/Desktop.axf/RESOURCE/ICONS/" };   /* C12 */
    int got = 0;
    snprintf(icon_theme, sizeof(icon_theme), "%s", name);
    for (size_t d = 0; d < sizeof(at) / sizeof(at[0]) && !got; d++) {
        join(icon_dir, sizeof(icon_dir), at[d], name, "/");
        for (int k = 0; k < ICONS; k++) {
            icon_ok[k] = ico_load(icon_path(icon_file[k]), 32, icon_px[k]) == 0;
            got += icon_ok[k];
        }
    }
    inf_icons_load();                       /* the Desktop's numbers' pictures (C9b5d2) */
    printf("DESKTOP: icon theme %s, %d of %d icons\n", name, got, ICONS);
    if (T)
        snprintf(T->icons, sizeof(T->icons), "%s", name);
}

/* a 32-bit image laid over what is on the screen, inside c (a raster copy
 * is not clipped): what is there read, the image blended in, put back */
static void draw_argb(const uint32_t *img, int w, int h, short x, short y, GRECT c, int sel)
{
    GRECT a;
    if (!isect((GRECT){ x, y, (short)w, (short)h }, c, &a))
        return;
    static uint32_t buf[64 * 64];
    short words = (short)((a.g_w + 15) / 16);
    if (words * 16 * a.g_h > 64 * 64)
        return;
    MFDB mem = { buf, a.g_w, a.g_h, words, 0, 32, 0, 0, 0 }, scr = { 0 };
    short in[8] = { a.g_x, a.g_y, (short)(a.g_x + a.g_w - 1), (short)(a.g_y + a.g_h - 1), 0, 0,
                    (short)(a.g_w - 1), (short)(a.g_h - 1) };
    short outp[8] = { 0, 0, (short)(a.g_w - 1), (short)(a.g_h - 1), a.g_x, a.g_y, (short)(a.g_x + a.g_w - 1),
                      (short)(a.g_y + a.g_h - 1) };
    vro_cpyfm(vh, S_ONLY, in, &scr, &mem);
    for (int j = 0; j < a.g_h; j++)
        for (int i = 0; i < a.g_w; i++) {
            uint32_t s = img[(a.g_y - y + j) * w + (a.g_x - x + i)], al = s >> 24;
            if (sel)
                s = ico_selected(s);
            uint32_t *d = &buf[j * words * 16 + i], out = 0;
            for (int b = 0; b < 24; b += 8)
                out |= ((((s >> b) & 255) * al + ((*d >> b) & 255) * (255 - al)) / 255) << b;
            *d = out;
        }
    vro_cpyfm(vh, S_ONLY, outp, &mem, &scr);
}

/* an image, w x h (at most 64 square), drawn at x, y over what is on the screen (the About box's bee) */
void draw_image(const uint32_t *img, int w, int h, short x, short y)
{
    draw_argb(img, w, h, x, y, (GRECT){ x, y, (short)w, (short)h }, 0);
}

/* GemX's mark, the busy bee (2026-11-11): the theme's BEE, else TOS4's (Hedera and Tango have none), read once;
 * NULL when neither is there */
const uint32_t *bee_px(void)
{
    static uint32_t px[32 * 32];
    static int state;                               /* 0 not read, 1 read, -1 none */
    static char theme[16];
    if (state && !strcmp(theme, icon_theme))
        return state > 0 ? px : NULL;
    snprintf(theme, sizeof(theme), "%s", icon_theme);
    state = ico_load(icon_path("BEE"), 32, px) == 0 ||
            ico_load("/System/GEM/libexec/Desktop.axf/RESOURCE/ICONS/TOS4/BEE.ICO", 32, px) == 0 ? 1 : -1;
    return state > 0 ? px : NULL;
}

/* GemX's mascot, the space bee of the boot screen (the user's 2026-12-11: the dock's first place, the About box):
 * the Desktop bundle's RESOURCE/SPACEBEE.ICO (tools/spacebee.py, cut from doc/images/gemx-boot.png as AESBuilder's
 * icon is), 32 or 64 pixels square, read once; NULL when it is not there (the busy bee, then) */
const uint32_t *spacebee_px(int size)
{
    static uint32_t px32[32 * 32], px64[64 * 64];
    static int state32, state64;                    /* 0 not read, 1 read, -1 none */
    int *state = size == 64 ? &state64 : &state32;
    uint32_t *px = size == 64 ? px64 : px32;
    if (!*state)
        *state = ico_load("/System/GEM/libexec/Desktop.axf/RESOURCE/SPACEBEE.ICO", size == 64 ? 64 : 32, px) == 0 ? 1 : -1;
    return *state > 0 ? px : NULL;
}

/* Mentor's owl (X21, 2026-12-02: Athena's bird, the Assistant's picture on the dock): the theme's MENTOR, else
 * TOS4's, as the bee; NULL when neither is there */
const uint32_t *mentor_px(void)
{
    static uint32_t px[32 * 32];
    static int state;
    static char theme[16];
    if (state && !strcmp(theme, icon_theme))
        return state > 0 ? px : NULL;
    snprintf(theme, sizeof(theme), "%s", icon_theme);
    state = ico_load(icon_path("MENTOR"), 32, px) == 0 ||
            ico_load("/System/GEM/libexec/Desktop.axf/RESOURCE/ICONS/TOS4/MENTOR.ICO", 32, px) == 0 ? 1 : -1;
    return state > 0 ? px : NULL;
}

/* ---- application bundles, /Applications/NAME.axf (C12) ------------------------------------------------ */

/* a bundle's picture, its NAME.INF's icon (RESOURCE\ICON, the Desktop's .ICO), read once */
#define BUNDLE_ICONS    32
static struct { char path[PBUF]; uint32_t px[32 * 32]; } bicon[BUNDLE_ICONS];
int nbicon;

/* the language of the day, two letters ("el"); "" English, the bundle's own name */
const char *day_lang(void)
{
    static char ll[3];
    const char *l = getenv("LANG");
    snprintf(ll, sizeof(ll), "%.2s", l && strcmp(l, "C") && strcmp(l, "POSIX") ? l : "");
    for (int k = 0; ll[k]; k++)
        ll[k] = (char)tolower((unsigned char)ll[k]);
    return ll;
}

/* bundle's icon file icon: 1 + its place in bicon[], 0 none (no such file, or all places taken) */
static short bundle_icon(const char *bundle, const char *icon)
{
    char p[PBUF];
    if (!icon[0] || strchr(icon, ':') || strchr(icon, '/') || strstr(icon, ".."))
        return 0;                                   /* a file in RESOURCE\, nothing else */
    snprintf(p, sizeof(p), "%s/RESOURCE/%s", bundle, icon);
    for (int k = 0; k < nbicon; k++)
        if (!strcasecmp(bicon[k].path, p))
            return (short)(k + 1);
    if (nbicon >= BUNDLE_ICONS || ico_load(p, 32, bicon[nbicon].px))
        return 0;
    snprintf(bicon[nbicon].path, sizeof(bicon[nbicon].path), "%s", p);
    return (short)++nbicon;
}

/* it, the folder path ('\' last or not), made a bundle's icon if path is one: its program's kind, its
 * NAME.INF's picture and name in the language of the day */
void bundle_dress(struct item *it, const char *path)
{
    char b[PBUF], prg[PBUF];
    join(b, sizeof(b), path, "", "");
    size_t l = strlen(b);
    if (l > 1 && b[l - 1] == '/')
        b[l - 1] = 0;
    if (!ai_is_bundle(b, prg, sizeof(prg)))
        return;
    struct ai_inf inf;
    ai_inf_read(b, day_lang(), &inf);
    it->bundle = 1;
    it->kind = ICON_PROGRAM;
    snprintf(it->label, sizeof(it->label), "%s", inf.name);
    it->bimg = bundle_icon(b, inf.icon);
    struct anode *a = app_node(prg);                /* Install application's picture, if it gave one */
    it->img = a && a->aicon >= 0 && a->aicon < NINF_ICONS ? a->aicon : -1;
}

/* a bundle's program, "/Applications/My big application.axf/My big application.prg", for its item; 0 not one */
int bundle_prog(const struct item *it, char *prg, size_t n)
{
    char b[PBUF];
    join(b, sizeof(b), it->path, "", "");
    size_t l = strlen(b);
    if (l > 1 && b[l - 1] == '/')
        b[l - 1] = 0;
    return it->bundle && ai_is_bundle(b, prg, n);
}

/* every bundle in /Applications whose NAME.INF names the documents it opens (types): a #G line for its
 * program (#F a console one), as Install application writes it, unless it has one -- each start, and
 * after an install */
void bundle_types(void)
{
    DIR *d = opendir(AI_APPS);
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char b[PBUF], prg[PBUF];
        join(b, sizeof(b), AI_APPS "/", e->d_name, "");
        if (e->d_name[0] == '.' || !ai_is_bundle(b, prg, sizeof(prg)) || app_node(prg))
            continue;
        struct ai_inf inf;
        if (ai_inf_read(b, NULL, &inf) < 0 || !inf.types[0])
            continue;
        struct anode *g = node_new(strcasecmp(inf.kind, "console") ? 'G' : 'F');
        if (!g)
            break;
        snprintf(g->appl, sizeof(g->appl), "%s", prg);
        snprintf(g->data, sizeof(g->data), "%s", inf.types);
        g->aicon = IG_APPL;
        g->dicon = IG_DOCU;
        printf("DESKTOP: bundle %s opens %s\n", prg, g->data);   /* desk64.py's, app64.py's */
    }
    if (d)
        closedir(d);
    fflush(stdout);
}

/* an item for name in dir (dir ending with \): a folder or a file, its picture Install icon's or Install
 * application's */
void item_from(struct item *it, const char *dir, const char *name, int folder)
{
    memset(it, 0, sizeof(*it));
    it->node = -1;
    join(it->name, sizeof(it->name), name, "", "");
    it->folder = (unsigned char)folder;
    join(it->path, sizeof(it->path), dir, name, folder ? "/" : "");
    it->kind = kind_of(name, folder);
    {
        char p[PBUF];
        join(p, sizeof(p), dir, name, "");
        it->img = item_icon(p, name, folder, it->kind == ICON_PROGRAM);     /* Install icon's, an application's */
        if (folder)
            bundle_dress(it, p);                    /* a bundle: its program's icon (C12) */
    }
    char at[PBUF];
    struct stat st;
    join(at, sizeof(at), dir, name, "");
    if (!stat(at, &st)) {
        it->size = folder ? 0 : (unsigned long long)st.st_size;
        it->mtime = (long long)st.st_mtime;
    }
}

/* its program's AES name: the file's, without its type, in capitals, eight */
void aes_name(const char *run, char out[9])
{
    const char *b = strrchr(run, '/') ? strrchr(run, '/') + 1 : run;
    int k = 0;
    for (; k < 8 && b[k] && b[k] != '.'; k++)
        out[k] = (char)toupper((unsigned char)b[k]);
    for (; k < 8; k++)
        out[k] = ' ';
    out[8] = 0;
}

/* ---- an icon drawn ------------------------------------------------------------------- */

void draw_icon(const struct item *it, short x, short y, GRECT c, int on_desk)
{
    char text[48];
    short_name(it->label[0] ? it->label : it->name, text, sizeof(text));
    /* its picture: a bundle's own (C12), an the Desktop icon number's (C9b5d2), else its kind's */
    int img = it->img >= 0 && it->img < NINF_ICONS ? it->img : -1;
    short mk = img >= 0 ? inf_icon[img].kind : it->kind;
    const uint32_t *px = it->bimg > 0 && it->bimg <= nbicon ? bicon[it->bimg - 1].px
                       : img >= 0 && inf_ok[img] ? inf_px[img] : icon_ok[mk] ? icon_px[mk] : NULL;
    int colour = px != NULL;
    /* its name in a box with room for the system font, which G_ICON then
     * draws it in, on the theme's list ground (D53, D73) */
    /* on the desktop itself, its name the Desktop's own (desk_label: the theme's desktop-text on its colour) */
    ICONBLK ib = { colour ? NULL : (short *)icon_mask[mk], colour ? NULL : (short *)icon_data[mk], on_desk ? "" : text,
                   (short)(BLACK << 12 | WHITE << 8), 0, 0, ICON_X, ICON_Y, 32, 32,
                   2, TEXT_Y, on_desk ? 0 : TEXT_W, on_desk ? 0 : TEXT_H };
    OBJECT o = { -1, -1, -1, G_ICON, OF_LASTOB, it->sel ? OS_SELECTED : 0, { .iconblk = &ib },
                 x, y, CELL_W, CELL_H };
    objc_draw(&o, 0, 0, c.g_x, c.g_y, c.g_w, c.g_h);    /* its name; in GEM's colour its image too */
    if (colour)
        draw_argb(px, 32, 32, (short)(x + ICON_X), (short)(y + ICON_Y), c, it->sel);
    if (on_desk)
        desk_label(text, x, y, it->sel, c);
}
