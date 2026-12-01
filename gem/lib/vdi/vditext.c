/* GemX -- VDI.SLB's text: the fonts and the text functions (G4c,
 * design.md D23, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Font 1, the system font, is GNU Unifont, monospaced (D97); vst_load_fonts
 * adds the TrueType fonts -- and GDOS's bitmap fonts, .FNT (G4g) -- in
 * ASSIGN.SYS's PATH while GEMVDI.PRG is resident (G4f), else in
 * /System/GEM/share/fonts -- every style of every TrueType and
 * OpenType file a font of its own: a collection's every face, a variable
 * font's every named instance (D99); ids from 2 in their files' names'
 * order, a bold file beside a regular one its bold.  FreeType reads them, cairo draws them, antialiased in
 * grey with light hinting (D23), at 96 dpi: a point is 4/3 of a pixel.
 *
 * A string is code points (intin), which the bindings make of UTF-8 -- a
 * byte outside UTF-8 read in GemX's PC code page (CODEPAGE, 858 by
 * default): an old program's own strings.  The text's height is the font's ascent in pixels (vst_height), or its
 * size in points (vst_point).  In replace mode the text's cell is pen 0
 * behind it, in transparent the glyphs alone.  Effects: bold (the bold
 * file, or cairo's emboldening), light (half the pen's colour), italic
 * (cairo's slant), underlined, outlined.
 */
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_TRUETYPE_TABLES_H
#include <math.h>
#include <osbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <fribidi.h>
#include <string.h>
#include <sys/stat.h>
#include <strings.h>
#include "gemvdi.h"
#include "vdi_int.h"
#include "codepages.h"     /* the bare-metal edition's, as GemX carries it */

#define MAX_FONTS   1000            /* the table grows to it, 32 at a time (D118) */

struct fnt;

struct font {
    short               id;
    char                name[33];
    char                family[50], style[50];  /* the font's own (D99) */
    short               weight, width, italic;  /* 100-950, 1-9 (5 normal), its slant */
    short               mono;                   /* every advance the same */
    char                path[192], bpath[192];  /* its file, its bold's (D99; ~/Fonts' long names) */
    long                index;                  /* its face in the file */
    FT_Face             face, bold;             /* NULL until it is used */
    cairo_font_face_t  *cff, *cff_bold;
    struct fnt         *bm[8];      /* a bitmap font's sizes (G4g); face NULL */
    int                 nbm;
};

static FT_Library ft;
static struct font *fonts;
static int nfonts, capacity;        /* fonts[0] the system font, once opened */

static const char *const font_dirs[] = { "/System/Fonts/" };     /* plan, section 5 */

/* A face's family, style, weight, width and slant, for the font selector (D99): the OS/2 table's for a face of
 * its own, its style's words for a variable font's named instance (whose OS/2 table is the default's). */
static void describe(struct font *f, int instance)
{
    FT_Face fc = f->face;
    snprintf(f->family, sizeof(f->family), "%s", fc->family_name ? fc->family_name : "?");
    snprintf(f->style, sizeof(f->style), "%s", fc->style_name && *fc->style_name ? fc->style_name : "Regular");
    f->weight = fc->style_flags & FT_STYLE_FLAG_BOLD ? 700 : 400;
    f->width = 5;
    f->italic = (fc->style_flags & FT_STYLE_FLAG_ITALIC) != 0;
    f->mono = FT_IS_FIXED_WIDTH(fc) != 0;
    if (!f->mono && !FT_Load_Char(fc, 'i', FT_LOAD_NO_SCALE)) {
        FT_Pos ai = fc->glyph->advance.x;
        if (!FT_Load_Char(fc, 'W', FT_LOAD_NO_SCALE))
            f->mono = ai == fc->glyph->advance.x;
    }
    TT_OS2 *os2 = instance ? NULL : FT_Get_Sfnt_Table(fc, FT_SFNT_OS2);
    if (os2 && os2->version != 0xFFFF && os2->usWeightClass >= 1 && os2->usWeightClass <= 1000) {
        f->weight = (short)os2->usWeightClass;
        if (os2->usWidthClass >= 1 && os2->usWidthClass <= 9)
            f->width = (short)os2->usWidthClass;
        return;
    }
    char s[50];                             /* the style, lower case, no blanks or dashes */
    size_t n = 0;
    for (const char *c = f->style; *c && n + 1 < sizeof(s); c++)
        if (*c != ' ' && *c != '-')
            s[n++] = (char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c);
    s[n] = 0;
    static const struct { const char *w; short v; } weights[] = {
        { "extrablack", 950 }, { "ultrablack", 950 }, { "extrabold", 800 }, { "ultrabold", 800 },
        { "semibold", 600 }, { "demibold", 600 }, { "extralight", 200 }, { "ultralight", 200 },
        { "hairline", 100 }, { "thin", 100 }, { "light", 300 }, { "medium", 500 }, { "black", 900 },
        { "heavy", 900 }, { "bold", 700 } }, widths[] = {
        { "ultracondensed", 1 }, { "extracondensed", 2 }, { "semicondensed", 4 }, { "condensed", 3 },
        { "ultraexpanded", 9 }, { "extraexpanded", 8 }, { "semiexpanded", 6 }, { "expanded", 7 } };
    for (size_t k = 0; k < sizeof(weights) / sizeof(weights[0]); k++)
        if (strstr(s, weights[k].w)) {
            f->weight = weights[k].v;
            break;
        }
    for (size_t k = 0; k < sizeof(widths) / sizeof(widths[0]); k++)
        if (strstr(s, widths[k].w)) {
            f->width = widths[k].v;
            break;
        }
    f->italic |= strstr(s, "italic") || strstr(s, "oblique");
}

/* The face `index` of the file (a collection's index, a named instance's above bit 16), looked at: its name,
 * family, style, weight -- the file closed again, opened when the font is used (font_ready): a process may hold
 * only so many files, and the fonts are many (D99). */
static int font_probe(struct font *f, short id, const char *path, long index, const char *bold)
{
    if (!ft && FT_Init_FreeType(&ft))
        return -1;
    memset(f, 0, sizeof(*f));
    if (FT_New_Face(ft, path, index, &f->face))
        return -1;
    f->id = id;
    f->index = index;
    snprintf(f->path, sizeof(f->path), "%s", path);
    snprintf(f->bpath, sizeof(f->bpath), "%s", bold ? bold : "");
    describe(f, (index >> 16) != 0);
    FT_Done_Face(f->face);
    f->face = NULL;
    /* its name: the family's, and its style's unless it is "Regular" -- "Fira Code Light", "Terminus (TTF) Bold"
     * (D99); vqt_name's 32 characters */
    char full[104];
    snprintf(full, sizeof(full), "%s %s", f->family, f->style);
    snprintf(f->name, sizeof(f->name), "%.32s", strcmp(f->style, "Regular") ? full : f->family);
    return 0;
}

/* a file's bytes, for a face of its own memory: no file kept open */
static unsigned char *slurp(const char *p, long *n)
{
    FILE *fp = fopen(p, "rb");
    if (!fp)
        return NULL;
    fseek(fp, 0, SEEK_END);
    long l = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *b = l > 0 ? malloc((size_t)l) : NULL;
    if (b && fread(b, 1, (size_t)l, fp) != (size_t)l) {
        free(b);
        b = NULL;
    }
    fclose(fp);
    *n = l;
    return b;
}

static FT_Error new_face(struct font *f, const char *path, long index, FT_Face *face)
{
    if (f == &fonts[0])                     /* the system font, Unifont's 5 MB: read as it is needed */
        return FT_New_Face(ft, path, index, face);
    long n = 0;
    unsigned char *m = slurp(path, &n);
    FT_Error e = m ? FT_New_Memory_Face(ft, m, n, index, face) : 1;
    if (e)
        free(m);
    return e;                               /* (the bytes live as long as the face: the process's) */
}

/* the font's faces, opened the first time it is used: its own, and its bold -- the bold file's, its own if it is
 * bold already, else cairo's emboldening on a face of its own (cairo keeps one font face an FT_Face, so the
 * regular's would be made bold too, D97) */
static int font_ready(struct font *f)
{
    if (f->face || f->nbm)
        return 0;
    if (!f->path[0] || new_face(f, f->path, f->index, &f->face)) {
        f->path[0] = 0;
        f->face = NULL;
        return -1;
    }
    f->cff = cairo_ft_font_face_create_for_ft_face(f->face, 0);
    if (f->bpath[0] && strcmp(f->bpath, f->path) && !new_face(f, f->bpath, 0, &f->bold)) {
        f->cff_bold = cairo_ft_font_face_create_for_ft_face(f->bold, 0);
    } else if (f->weight < 600 && !new_face(f, f->path, f->index, &f->bold)) {
        f->cff_bold = cairo_ft_font_face_create_for_ft_face(f->bold, 0);
        cairo_ft_font_face_set_synthesize(f->cff_bold, CAIRO_FT_SYNTHESIZE_BOLD);
    } else {
        f->bold = NULL;
        f->cff_bold = f->cff;
    }
    return 0;
}

/* fonts[nfonts] there to be filled: 0, or -1 when MAX_FONTS are (or no memory) */
static int room(void)
{
    if (nfonts >= MAX_FONTS)
        return -1;
    if (nfonts < capacity)
        return 0;
    struct font *more = realloc(fonts, (size_t)(capacity + 32) * sizeof(*more));
    if (!more)
        return -1;
    fonts = more;
    capacity += 32;
    return 0;
}

/* The system font: GNU Unifont, /System/Fonts/UNIFONT.OTF (D97) -- 8x16 at 16 pixels, every glyph on the
 * pixels' grid; no bold of its own, so its bold is cairo's. */
static int system_font(void)
{
    if (nfonts)
        return 0;
    if (room())
        return -1;
    for (unsigned d = 0; d < sizeof(font_dirs) / sizeof(font_dirs[0]); d++) {
        char p[80], b[80];
        snprintf(p, sizeof(p), "%sUNIFONT.OTF", font_dirs[d]);
        snprintf(b, sizeof(b), "%sUNIFONB.OTF", font_dirs[d]);         /* none: cairo's bold */
        if (!font_probe(&fonts[0], 1, p, 0, b) && !font_ready(&fonts[0])) {
            snprintf(fonts[0].name, sizeof(fonts[0].name), "%.32s", fonts[0].family);   /* "Unifont" */
            nfonts = 1;
            return 0;
        }
    }
    return -1;
}

static struct font *font_of(struct ws *w)
{
    if (system_font())
        return NULL;
    struct font *f = &fonts[w->t_font < nfonts ? w->t_font : 0];
    return font_ready(f) ? &fonts[0] : f;
}

/* ---- GDOS's bitmap fonts (.FNT, G4g) ------------------------------------------- */

/* A .FNT is one size of a font: an 88-byte header -- its id, its points,
 * its name, its first and last characters, top (the baseline's distance
 * from the cell's top), the widest cell, thickening, flags -- a table of
 * each character's x in the font's form, and the form: form_h rows of
 * form_w bytes, bit 7 the left pixel.  GEM's header is in either byte
 * order (a PC's or the ST's: whichever makes sense); flag 4 says the form's
 * words are the 68000's, else a PC's with their bytes swapped.  cairo
 * draws them as a user font, a pixel a square, so the text functions are
 * the same for both kinds; at the font's own size only, unantialiased.
 * The characters are the font's own codes: Unicode below 256 taken as
 * them. */

struct fnt {
    short    id, points, top, form_h, first, last, max_cell, thicken;
    char     name[33];
    int      form_w;
    uint16_t *offs;                 /* last - first + 2 x's in the form */
    uint8_t  *form;                 /* rows of form_w bytes, bit 7 the left */
    cairo_font_face_t *cff, *cff_bold;
};

struct fnt_face {
    const struct fnt *f;
    int bold;
};

static const cairo_user_data_key_t fnt_key;

static unsigned get16(const uint8_t *p, int be)
{
    return be ? (unsigned)p[0] << 8 | p[1] : (unsigned)p[1] << 8 | p[0];
}

static unsigned long get32(const uint8_t *p, int be)
{
    return be ? (unsigned long)get16(p, 1) << 16 | get16(p + 2, 1)
              : (unsigned long)get16(p + 2, 0) << 16 | get16(p, 0);
}

/* The header read in byte order be: 0 if it makes sense in the file. */
static int fnt_header(const uint8_t *b, size_t n, int be, struct fnt *f)
{
    if (n < 88)
        return -1;
    f->id = (short)get16(b, be);
    f->points = (short)get16(b + 2, be);
    f->first = (short)get16(b + 36, be);
    f->last = (short)get16(b + 38, be);
    f->top = (short)get16(b + 40, be);
    f->max_cell = (short)get16(b + 52, be);
    f->thicken = (short)get16(b + 58, be);
    unsigned long off = get32(b + 72, be), dat = get32(b + 76, be);
    f->form_w = (int)get16(b + 80, be);
    f->form_h = (short)get16(b + 82, be);
    if (f->first < 0 || f->first > f->last || f->last > 255 || f->form_h < 1 || f->form_h > 255 ||
        f->top < 0 || f->top > f->form_h || f->form_w < 1 ||
        off + 2ul * (unsigned long)(f->last - f->first + 2) > n ||
        dat + (unsigned long)f->form_w * (unsigned long)f->form_h > n)
        return -1;
    memcpy(f->name, b + 4, 32);
    f->name[32] = 0;
    for (int k = 31; k >= 0 && (f->name[k] == ' ' || !f->name[k]); k--)
        f->name[k] = 0;
    int nch = f->last - f->first + 2;
    f->offs = malloc((size_t)nch * sizeof(uint16_t));
    f->form = malloc((size_t)f->form_w * f->form_h);
    if (!f->offs || !f->form)
        return -1;
    for (int k = 0; k < nch; k++)
        f->offs[k] = (uint16_t)get16(b + off + 2 * k, be);
    if (f->offs[nch - 1] > f->form_w * 8)
        return -1;
    memcpy(f->form, b + dat, (size_t)f->form_w * f->form_h);
    if (!(get16(b + 66, be) & 4))           /* a PC's words: their bytes swapped */
        for (size_t k = 0; k + 1 < (size_t)f->form_w * f->form_h; k += 2) {
            uint8_t t = f->form[k];
            f->form[k] = f->form[k + 1];
            f->form[k + 1] = t;
        }
    return 0;
}

static const struct fnt *fnt_of(cairo_scaled_font_t *sf, int *bold)
{
    const struct fnt_face *ff = cairo_font_face_get_user_data(cairo_scaled_font_get_font_face(sf), &fnt_key);
    *bold = ff->bold;
    return ff->f;
}

static cairo_status_t fnt_init(cairo_scaled_font_t *sf, cairo_t *cr, cairo_font_extents_t *e)
{
    (void)cr;
    int bold;
    const struct fnt *f = fnt_of(sf, &bold);
    double u = 1.0 / f->form_h;
    e->ascent = f->top * u;
    e->descent = (f->form_h - f->top) * u;
    e->height = 1;
    e->max_x_advance = (f->max_cell + (bold ? f->thicken : 0)) * u;
    e->max_y_advance = 0;
    return CAIRO_STATUS_SUCCESS;
}

static cairo_status_t fnt_glyph_of(cairo_scaled_font_t *sf, unsigned long cp, unsigned long *glyph)
{
    int bold;
    const struct fnt *f = fnt_of(sf, &bold);
    *glyph = cp >= (unsigned long)f->first && cp <= (unsigned long)f->last ? cp : (unsigned long)'?';
    return CAIRO_STATUS_SUCCESS;
}

/* A character: its pixels as squares, from the baseline; bold: each
 * thickened to the right by the font's thickening. */
static cairo_status_t fnt_render(cairo_scaled_font_t *sf, unsigned long glyph, cairo_t *cr,
                                 cairo_text_extents_t *ext)
{
    int bold;
    const struct fnt *f = fnt_of(sf, &bold);
    double u = 1.0 / f->form_h;
    int extra = bold ? (f->thicken > 0 ? f->thicken : 1) : 0;
    if (glyph < (unsigned long)f->first || glyph > (unsigned long)f->last) {
        ext->x_advance = 0;
        return CAIRO_STATUS_SUCCESS;
    }
    int i = (int)glyph - f->first, x0 = f->offs[i], x1 = f->offs[i + 1];
    for (int r = 0; r < f->form_h; r++)
        for (int x = x0; x < x1; x++)
            if (f->form[(size_t)r * f->form_w + x / 8] & (0x80 >> (x % 8)))
                cairo_rectangle(cr, (x - x0) * u, (r - f->top) * u, (1 + extra) * u, u);
    cairo_fill(cr);
    ext->x_advance = (x1 - x0 + extra) * u;
    return CAIRO_STATUS_SUCCESS;
}

static cairo_font_face_t *fnt_face(const struct fnt *f, int bold)
{
    cairo_font_face_t *c = cairo_user_font_face_create();
    struct fnt_face *ff = malloc(sizeof(*ff));
    if (!ff)
        return c;
    ff->f = f;
    ff->bold = bold;
    cairo_font_face_set_user_data(c, &fnt_key, ff, free);
    cairo_user_font_face_set_init_func(c, fnt_init);
    cairo_user_font_face_set_render_glyph_func(c, fnt_render);
    cairo_user_font_face_set_unicode_to_glyph_func(c, fnt_glyph_of);
    return c;
}

/* A .FNT file, read; NULL if it is not one. */
static struct fnt *fnt_load(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp)
        return NULL;
    static uint8_t buf[256 * 1024];
    size_t n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    struct fnt *f = calloc(1, sizeof(*f));
    if (!f)
        return NULL;
    int ok = !fnt_header(buf, n, 0, f);     /* a PC's header, else the ST's */
    if (!ok) {
        free(f->offs);
        free(f->form);
        memset(f, 0, sizeof(*f));
        ok = !fnt_header(buf, n, 1, f);
    }
    if (!ok) {
        free(f->offs);
        free(f->form);
        free(f);
        return NULL;
    }
    f->cff = fnt_face(f, 0);
    f->cff_bold = fnt_face(f, 1);
    return f;
}

/* A bitmap font's size for a height in pixels: the largest no taller,
 * else the smallest.  by_top: by the baseline's height (vst_height),
 * else by the cell's (the size chosen). */
static const struct fnt *fnt_size(const struct font *f, double px, int by_top)
{
    const struct fnt *best = NULL, *least = NULL;
    for (int k = 0; k < f->nbm; k++) {
        const struct fnt *s = f->bm[k];
        int h = by_top ? s->top : s->form_h;
        if (!least || h < (by_top ? least->top : least->form_h))
            least = s;
        if (h <= px + 0.01 && (!best || h > (by_top ? best->top : best->form_h)))
            best = s;
    }
    return best ? best : least;
}

/* By points (vst_point): the largest no bigger, else the smallest. */
static const struct fnt *fnt_points(const struct font *f, int points)
{
    const struct fnt *best = NULL, *least = NULL;
    for (int k = 0; k < f->nbm; k++) {
        const struct fnt *s = f->bm[k];
        if (!least || s->points < least->points)
            least = s;
        if (s->points <= points && (!best || s->points > best->points))
            best = s;
    }
    return best ? best : least;
}


/* ---- loading: vst_load_fonts ------------------------------------------------- */

/* a GDOS's fonts (vdi_gdos_fonts): its PATH and the .FNT files its ASSIGN.SYS names; gdos_n < 0 none */
#define GDOS_FONTS      64
static char gdos_dir[190];
static char gdos_names[GDOS_FONTS][16];
static int gdos_n = -1;

/* GEM68 (2026-11-22): an Atari program's C:\ASSIGN.SYS read, its fonts its workstations' -- the .FNT files it names
 * in its PATH, as GDOS loads them, not the system's 56 (Timeworks Publisher's FONTWID.PRG keeps a table of about
 * twenty and measures each font vst_load_fonts gives).  They come first in the table, the system's after them with
 * ids from 1000 (GDOS's are its fonts' own: Swiss 2, Dutch 14), which the AES's own workstation still finds; a
 * workstation marked so (vdi_ws_gdos) counts only them.  Before the first vst_load_fonts; dir a folder of this
 * system's, names the files' (any case). */
void vdi_gdos_fonts(const char *dir, const char *const *names, int n)
{
    snprintf(gdos_dir, sizeof(gdos_dir), "%s%s", dir, dir[0] && dir[strlen(dir) - 1] != '/' ? "/" : "");
    gdos_n = 0;
    for (int i = 0; i < n && gdos_n < GDOS_FONTS; i++)
        snprintf(gdos_names[gdos_n++], sizeof(gdos_names[0]), "%s", names[i]);
}

static int ngdos;                           /* the GDOS's fonts loaded: fonts[1..ngdos] */

void vdi_ws_gdos(short handle)
{
    struct ws *w = vdi_ws_of(handle);
    if (w)
        w->gdos = 1;
}

/* a new font's id: its place in the table; the system's from 1000 beside a GDOS's */
static short new_id(void)
{
    return (short)(nfonts + 1 + (gdos_n >= 0 ? 1000 : 0));
}

static int gdos_named(const char *nm)
{
    for (int i = 0; i < gdos_n; i++)
        if (!strcasecmp(gdos_names[i], nm))
            return 1;
    return 0;
}

/* vst_load_fonts' directories, each ending in '\\': a GDOS's PATH (vdi_gdos_fonts), GEMVDI's PATH, ';'
 * between them, else font_dirs. */
static int load_dirs(char dirs[4][192])
{
    const struct gemvdi_state *gv = vdi_gemvdi();
    int n = 0;
    if (gdos_n >= 0)
        snprintf(dirs[n++], 192, "%s", gdos_dir);    /* the GDOS's PATH first (its .FNT files only) */
    if (gv && gv->font_path[0]) {
        const char *s = gv->font_path;
        while (*s && n < 4) {
            size_t l = strcspn(s, ";");
            if (l && l < 62) {
                memcpy(dirs[n], s, l);
                if (dirs[n][l - 1] != '\\')
                    dirs[n][l++] = '\\';
                dirs[n++][l] = 0;
            }
            s += l + (s[l] == ';');
        }
        return n;
    }
    for (unsigned d = 0; d < sizeof(font_dirs) / sizeof(font_dirs[0]) && n < 3; d++)
        snprintf(dirs[n++], 192, "%s", font_dirs[d]);
    /* the person's own, ~/Fonts (2026-11-21): fonts they add, never the system's -- after it, so a family's style in
     * both is the system's */
    const char *home = getenv("HOME");
    if (home && home[0] == '/' && strlen(home) < 56) {
        struct stat st;
        snprintf(dirs[n], 192, "%s/Fonts/", home);
        if (stat(dirs[n], &st) == 0 && S_ISDIR(st.st_mode))
            n++;
    }
    return n;
}

/* The names documents ask for, answered by the Liberation fonts (OFL), whose every character is as wide as the
 * one they stand for: a document made with Arial keeps its lines and pages (Papyrus: no "Font family not present").
 * Each style of the family a font of its own under the name asked for, as fontconfig answers them on Linux */
static const struct { const char *name, *family; } font_alias[] = {
    { "Arial", "Liberation Sans" }, { "Helvetica", "Liberation Sans" },
    { "Times New Roman", "Liberation Serif" }, { "Times", "Liberation Serif" },
    { "Courier New", "Liberation Mono" }, { "Courier", "Liberation Mono" },
    { "Arial Narrow", "Liberation Sans Narrow" }, { "Helvetica Narrow", "Liberation Sans Narrow" },
};

static void aliases(void)
{
    int real = nfonts;
    for (unsigned a = 0; a < sizeof(font_alias) / sizeof(font_alias[0]); a++) {
        int have = 0;                           /* (a font of that name of its own: it, no alias) */
        for (int k = 1; k < real; k++)
            have |= !strcasecmp(fonts[k].family, font_alias[a].name);
        for (int k = 1; k < real && !have && !room(); k++) {
            if (strcmp(fonts[k].family, font_alias[a].family) || fonts[k].nbm)
                continue;
            struct font *f = &fonts[nfonts];
            if (font_probe(f, new_id(), fonts[k].path, fonts[k].index, fonts[k].bpath[0] ? fonts[k].bpath : NULL))
                continue;
            snprintf(f->family, sizeof(f->family), "%s", font_alias[a].name);
            char full[120];
            snprintf(full, sizeof(full), "%s %s", f->family, f->style);
            snprintf(f->name, sizeof(f->name), "%.32s", strcmp(f->style, "Regular") ? full : f->family);
            nfonts++;
        }
    }
}

static int loaded_once;

static int load_fonts(void)
{
    if (system_font())
        return 0;
    if (loaded_once)
        return nfonts - 1;
    loaded_once = 1;
    char dirs[4][192];             /* (a GEM68 program's own folder can be deep) */
    int ndirs = load_dirs(dirs);
    char (*names)[128] = malloc(MAX_FONTS * sizeof(*names));     /* (8.3 in /System/Fonts; any in ~/Fonts) */
    for (int d = 0; names && d < ndirs && !room(); d++) {
        /* the outline fonts, *.TTF and *.OTF, each style's file a font of its own (D99) -- but the system
         * font's, font 1 */
        static _DTA dta;                /* C9b3: GEMDOS's DTA, its name at dta_name */
        Fsetdta(&dta);
        char pat[220];
        int n = 0;
        static const char *const kinds[] = { "*.TTF", "*.OTF" };
        for (int kk = 0; kk < 2; kk++) {
            snprintf(pat, sizeof(pat), "%.191s%s", dirs[d], kinds[kk]);
            for (long r = Fsfirst(pat, 0); r >= 0 && n < MAX_FONTS; r = Fsnext()) {
                const char *nm = dta.dta_name;
                if (strlen(nm) < 5 || !strcmp(nm, "UNIFONT.OTF") || (gdos_n >= 0 && d == 0))
                    continue;           /* the system font; the GDOS's folder: its .FNT files only */
                snprintf(names[n++], sizeof(names[0]), "%s", nm);
            }
        }
        for (int i = 0; i < n; i++)          /* their names' order */
            for (int j = i + 1; j < n; j++)
                if (strcmp(names[j], names[i]) < 0) {
                    char t[sizeof(names[0])];
                    memcpy(t, names[i], sizeof(t));
                    memcpy(names[i], names[j], sizeof(t));
                    memcpy(names[j], t, sizeof(t));
                }
        for (int i = 0; i < n && !room(); i++) {
            char p[330], b[330];
            snprintf(p, sizeof(p), "%.191s%.127s", dirs[d], names[i]);
            size_t l = strlen(p);
            /* its bold, for vst_effects: the file whose name ends in B (an italic's, I, in Z); a bold's itself */
            char last = p[l - 5], bl = last == 'I' ? 'Z' : 'B';
            if (last == 'B' || last == 'Z')
                snprintf(b, sizeof(b), "%s", p);
            else
                snprintf(b, sizeof(b), "%.*s%c%s", (int)(l - 5), p, bl, p + l - 4);
            /* each face of the file -- a collection's several -- and each named instance of a variable one:
             * Thin, Light, Medium, SemiBold, Condensed ... each a font (D99) */
            FT_Face probe;
            long nfaces = 1;
            if (!FT_New_Face(ft, p, -1, &probe)) {
                nfaces = probe->num_faces;
                FT_Done_Face(probe);
            }
            for (long fi = 0; fi < nfaces && !room(); fi++) {
                long ninst = 0;
                if (!FT_New_Face(ft, p, fi, &probe)) {
                    ninst = probe->style_flags >> 16;
                    FT_Done_Face(probe);
                }
                for (long ii = ninst ? 1 : 0; ii <= ninst && !room(); ii++) {
                    long index = ii << 16 | fi;
                    if (font_probe(&fonts[nfonts], new_id(), p, index, index ? NULL : b))
                        continue;
                    int dup = 0;            /* a family's style seen in an earlier folder: that one */
                    for (int k = 1; k < nfonts; k++)
                        dup |= !strcmp(fonts[k].family, fonts[nfonts].family) &&
                               !strcmp(fonts[k].style, fonts[nfonts].style);
                    if (!dup)
                        nfonts++;
                }
            }
        }
        /* GDOS's .FNT files, a size each: gathered by their fonts' ids */
        snprintf(pat, sizeof(pat), "%.191s*.FNT", dirs[d]);
        n = 0;
        for (long r = Fsfirst(pat, 0); r >= 0 && n < MAX_FONTS; r = Fsnext())
            if (gdos_n < 0 || (d == 0 && gdos_named(dta.dta_name)))
                snprintf(names[n++], sizeof(names[0]), "%s", dta.dta_name);
        for (int i = 0; i < n; i++)
            for (int j = i + 1; j < n; j++)
                if (strcmp(names[j], names[i]) < 0) {
                    char t[sizeof(names[0])];
                    memcpy(t, names[i], sizeof(t));
                    memcpy(names[i], names[j], sizeof(t));
                    memcpy(names[j], t, sizeof(t));
                }
        for (int i = 0; i < n; i++) {
            char p[330];
            snprintf(p, sizeof(p), "%.191s%.127s", dirs[d], names[i]);
            struct fnt *b = fnt_load(p);
            if (!b)
                continue;
            int k, same = 0;
            for (k = 1; k < nfonts && !(fonts[k].nbm && fonts[k].id == b->id); k++)
                ;
            if (k < nfonts) {                   /* another size; an earlier folder's first */
                for (int j = 0; j < fonts[k].nbm; j++)
                    same |= fonts[k].bm[j]->points == b->points;
                if (!same && fonts[k].nbm < 8)
                    fonts[k].bm[fonts[k].nbm++] = b;
            } else if (!room()) {
                struct font *f = &fonts[nfonts++];
                memset(f, 0, sizeof(*f));
                f->id = b->id;
                snprintf(f->name, sizeof(f->name), "%s", b->name);
                f->bm[0] = b;
                f->nbm = 1;
            }
        }
        if (gdos_n >= 0 && d == 0)
            ngdos = nfonts - 1;                 /* the GDOS's: fonts[1..ngdos] */
    }
    free(names);
    aliases();
    return nfonts - 1;
}

/* ---- the text's metrics ------------------------------------------------------ */

/* The em's pixels that give an ascent of `px` pixels in font f. */
static double size_for_ascent(struct font *f, double px)
{
    if (f->nbm)
        return fnt_size(f, px, 1)->form_h;
    double asc = f->face->ascender > 0 ? f->face->ascender : f->face->units_per_EM;
    return px * f->face->units_per_EM / asc;
}

static void use_font(struct ws *w, struct font *f)
{
    if (f->nbm) {                           /* a bitmap font: a size of its own */
        const struct fnt *s = fnt_size(f, w->t_size, 0);
        cairo_set_font_face(w->cr, w->t_effects & 1 ? s->cff_bold : s->cff);
        cairo_font_options_t *o = cairo_font_options_create();
        cairo_font_options_set_antialias(o, CAIRO_ANTIALIAS_NONE);
        cairo_set_font_options(w->cr, o);
        cairo_font_options_destroy(o);
        cairo_matrix_t m;
        cairo_matrix_init_scale(&m, s->form_h, s->form_h);
        if (w->t_effects & 4)
            m.xy = -0.21 * s->form_h;
        cairo_set_font_matrix(w->cr, &m);
        return;
    }
    int bold = w->t_effects & 1, italic = w->t_effects & 4;
    cairo_font_face_t *cff = bold ? f->cff_bold : f->cff;
    cairo_set_font_face(w->cr, cff);
    cairo_set_font_size(w->cr, w->t_size);
    cairo_font_options_t *o = cairo_font_options_create();
    /* the system font, Unifont, at its own 16 pixels or a multiple: its outlines on the pixels' grid, drawn as the
     * bitmap they are -- no shades, no hinting to move them (D97) */
    int native = f == &fonts[0] && w->t_size >= 16 && fmod(w->t_size, 16.0) == 0.0;
    /* no shades in XOR, reverse transparent, or a screen of indexes (G4h) */
    cairo_font_options_set_antialias(o, native || w->wrmode == MD_XOR || w->wrmode == MD_ERASE || vdi_indexed(w)
                                            ? CAIRO_ANTIALIAS_NONE
                                            : CAIRO_ANTIALIAS_GRAY);
    /* a printer's page: the outlines as they are, no hinting (D117) */
    cairo_font_options_set_hint_style(o, native || w->prn ? CAIRO_HINT_STYLE_NONE : CAIRO_HINT_STYLE_SLIGHT);
    /* the font's own metrics: hinted, the ascent and the descent were each
       rounded up, Terminus's 16-pixel cell 17 (D53) */
    cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_OFF);
    cairo_set_font_options(w->cr, o);
    cairo_font_options_destroy(o);
    cairo_matrix_t m;
    cairo_matrix_init_scale(&m, w->t_size, w->t_size);
    if (italic)
        m.xy = -0.21 * w->t_size;   /* about 12 degrees */
    cairo_set_font_matrix(w->cr, &m);
}

/* GEM's four sizes: a character's width and height, a cell's. */
static void sizes(struct ws *w, short *po)
{
    struct font *f = font_of(w);
    if (!f) {
        memset(po, 0, 8 * sizeof(short));
        return;
    }
    use_font(w, f);
    cairo_font_extents_t fe;
    cairo_font_extents(w->cr, &fe);
    cairo_text_extents_t te;
    cairo_text_extents(w->cr, "H", &te);
    cairo_text_extents_t me;
    cairo_text_extents(w->cr, "M", &me);
    po[0] = (short)lround(me.x_advance);
    po[1] = (short)lround(-te.y_bearing);
    /* the cell: the widest character's -- the system font's an ordinary one's (Unifont has double-width glyphs
     * too; its cell is 8 wide, D97) */
    po[2] = (short)lround(f == &fonts[0] ? me.x_advance : fe.max_x_advance);
    po[3] = (short)lround(fe.ascent + fe.descent);
}

/* whether a line has right-to-left characters: Hebrew, Arabic, Syriac,
 * Thaana, NKo and their presentation forms */
static int has_rtl(const short *in, int n)
{
    for (int i = 0; i < n; i++) {
        unsigned c = (unsigned short)in[i];
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF))
            return 1;
    }
    return 0;
}

/* a line in the order it is drawn, when it has right-to-left text (G7e,
 * D75): FriBidi's, Arabic's letters in their joined shapes; NULL when
 * it has none (or no memory) */
static short *visual(const short *in, int n)
{
    if (n <= 0 || !has_rtl(in, n))
        return NULL;
    FriBidiChar *l = malloc((size_t)n * sizeof(*l)), *v = malloc((size_t)n * sizeof(*v));
    short *out = malloc((size_t)n * sizeof(*out));
    FriBidiParType base = FRIBIDI_PAR_ON;
    int ok = l && v && out;
    for (int i = 0; ok && i < n; i++)
        l[i] = (unsigned short)in[i];
    ok = ok && fribidi_log2vis(l, n, &base, v, NULL, NULL, NULL);
    for (int i = 0; ok && i < n; i++)
        out[i] = (short)v[i];
    free(l);
    free(v);
    if (!ok) {
        free(out);
        return NULL;
    }
    return out;
}

/* intin's code points as UTF-8 (n of them, at most 4 bytes each), in the
 * order they are drawn. */
static char *utf8_of(const short *in, int n)
{
    short *vis = visual(in, n);
    if (vis)
        in = vis;
    char *s = malloc((size_t)n * 4 + 1), *p = s;
    if (!s) {
        free(vis);
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        unsigned c = (unsigned short)in[i];
        if (c < 0x80) {
            *p++ = (char)c;
        } else if (c < 0x800) {
            *p++ = (char)(0xC0 | c >> 6);
            *p++ = (char)(0x80 | (c & 0x3F));
        } else {
            *p++ = (char)(0xE0 | c >> 12);
            *p++ = (char)(0x80 | (c >> 6 & 0x3F));
            *p++ = (char)(0x80 | (c & 0x3F));
        }
    }
    *p = 0;
    free(vis);
    return s;
}

/* ---- drawing ------------------------------------------------------------------- */

/* C9b5c: the font a character (one, UTF-8) is drawn in -- the font's own when it has it, else the system
 * font's: GNU Unifont has nearly every character, Arabic among them, which Noto Sans, the AES's, has none
 * of (each one drew as a box) */
static struct font *glyph_font(struct font *f, const char *one)
{
    if (f == &fonts[0] || f->nbm || !f->face || !nfonts || !fonts[0].face)
        return f;
    const unsigned char *u = (const unsigned char *)one;
    unsigned cp = u[0] < 0x80 ? u[0]
                : u[0] < 0xE0 ? (u[0] & 0x1Fu) << 6 | (u[1] & 0x3Fu)
                : (u[0] & 0x0Fu) << 12 | (u[1] & 0x3Fu) << 6 | (u[2] & 0x3Fu);
    if (cp < 0x80 || FT_Get_Char_Index(f->face, cp) || !FT_Get_Char_Index(fonts[0].face, cp))
        return f;
    return &fonts[0];
}

/* s's advance in f, at w's size: each character in its glyph_font -- cairo's whole-string measure when the
 * font has them all */
static double advance_of(struct ws *w, struct font *f, const char *s)
{
    int other = 0;
    for (const char *q = s; *q && !other; ) {
        const char *e = q + 1;
        while ((*e & 0xC0) == 0x80)
            e++;
        char one[8];
        memcpy(one, q, (size_t)(e - q));
        one[e - q] = 0;
        other = glyph_font(f, one) != f;
        q = e;
    }
    use_font(w, f);
    cairo_text_extents_t te;
    if (!other) {
        cairo_text_extents(w->cr, s, &te);
        return te.x_advance;
    }
    double x = 0;
    for (const char *q = s; *q; ) {
        const char *e = q + 1;
        while ((*e & 0xC0) == 0x80)
            e++;
        char one[8];
        memcpy(one, q, (size_t)(e - q));
        one[e - q] = 0;
        struct font *g = glyph_font(f, one);
        if (g != f)
            use_font(w, g);
        cairo_text_extents(w->cr, one, &te);
        x += te.x_advance;
        if (g != f)
            use_font(w, f);
        q = e;
    }
    return x;
}

/* The text at (x, y), as the alignment places it against it; `stretch`
 * the extra pixels v_justified spreads (wordspace: between words, else
 * between characters). */
static void draw(struct ws *w, short x, short y, const char *s, double stretch, int wordspace)
{
    struct font *f = font_of(w);
    if (!f || !*s)
        return;
    cairo_t *cr = w->cr;
    cairo_save(cr);
    use_font(w, f);
    cairo_font_extents_t fe;
    cairo_font_extents(cr, &fe);
    double width = advance_of(w, f, s) + stretch;
    double dx = w->t_halign == 1 ? -width / 2 : w->t_halign == 2 ? -width : 0;
    double dy = 0;
    switch (w->t_valign) {
    case 1: dy = fe.ascent / 2; break;              /* half */
    case 2: dy = fe.ascent; break;                  /* ascent */
    case 3: dy = -fe.descent; break;                /* bottom */
    case 4: dy = -fe.descent; break;                /* descent */
    case 5: dy = fe.ascent; break;                  /* top */
    }
    cairo_translate(cr, x, y);
    if (w->t_rotation)
        cairo_rotate(cr, -w->t_rotation * M_PI / 1800.0);
    cairo_translate(cr, dx, dy);
    if (w->wrmode == MD_REPLACE) {                  /* the cell, pen 0 */
        cairo_save(cr);
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
        vdi_source_pen(w, WHITE);
        cairo_rectangle(cr, 0, -fe.ascent, width, fe.ascent + fe.descent);
        cairo_fill(cr);
        cairo_restore(cr);
    }
    vdi_source_pen(w, w->t_color);
    if ((w->t_effects & 2) && w->wrmode != MD_XOR && !vdi_indexed(w)) {    /* light: half the pen */
        const short *p = vdi_ws_rgb(w, w->t_color);
        cairo_set_source_rgb(cr, (p[0] + 1000) / 2000.0, (p[1] + 1000) / 2000.0, (p[2] + 1000) / 2000.0);
    }
    /* the glyphs, the stretch spread over the gaps */
    int gaps = 0;
    for (const char *q = s; *q; q++)
        gaps += wordspace ? *q == ' ' : (q[1] != 0 && (q[1] & 0xC0) != 0x80);
    double extra = gaps ? stretch / gaps : 0, pen_x = 0;
    for (const char *q = s; *q; ) {
        const char *e = q + 1;
        while ((*e & 0xC0) == 0x80)
            e++;
        char one[8];
        memcpy(one, q, (size_t)(e - q));
        one[e - q] = 0;
        struct font *g = glyph_font(f, one);       /* C9b5c: Unifont's, a character f has not */
        if (g != f)
            use_font(w, g);
        cairo_move_to(cr, pen_x, 0);
        if (w->t_effects & 16) {                    /* outlined */
            cairo_text_path(cr, one);
            cairo_set_line_width(cr, 1);
            cairo_stroke(cr);
        } else {
            cairo_show_text(cr, one);
        }
        cairo_text_extents_t oe;
        cairo_text_extents(cr, one, &oe);
        if (g != f)
            use_font(w, f);
        pen_x += oe.x_advance;
        if (wordspace ? *q == ' ' : *e != 0)
            pen_x += extra;
        q = e;
    }
    if (w->t_effects & 8) {                         /* underlined */
        cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
        cairo_rectangle(cr, 0, fe.descent / 2, width, fmax(1, w->t_size / 14));
        cairo_fill(cr);
    }
    cairo_restore(cr);
}

/* ---- the opcodes ------------------------------------------------------------- */

void vdi_text_init(struct ws *w, short font_id, short color)
{
    w->t_font = 0;
    (void)font_id;
    w->t_color = vdi_clamp_pen(color);
    w->t_rotation = 0;
    w->t_effects = 0;
    w->t_halign = w->t_valign = 0;
    w->t_size = 16;                 /* Unifont at 16 px, 12pt (D53, D97) */
}

/* ---- tos.hyp coverage (vdix.c): the workstation's font for NVDI's and SpeedoGDOS's calls ------------------ */

/* its FreeType face (NULL: a GDOS bitmap font), its em's pixels, its id */
FT_Face vdi_ws_face(struct ws *w)
{
    struct font *f = font_of(w);
    return f ? f->face : NULL;
}

double vdi_ws_em(struct ws *w)
{
    return w->t_size > 0 ? w->t_size : 16;
}

short vdi_ws_font_id(struct ws *w)
{
    struct font *f = font_of(w);
    return f ? f->id : 1;
}

/* vst_name: the font of that name (its family, or its whole name), its id; 0 none */
short vdi_font_by_name(struct ws *w, const char *name)
{
    if (system_font() || !name)
        return 0;
    for (int i = 0; i < nfonts; i++)
        if (!strcasecmp(fonts[i].name, name) || !strcasecmp(fonts[i].family, name)) {
            w->t_font = i;
            return fonts[i].id;
        }
    return 0;
}

static short set_font(struct ws *w, short id)
{
    if (system_font())
        return 1;
    for (int i = 0; i < nfonts; i++)
        if (fonts[i].id == id) {
            w->t_font = i;
            return id;
        }
    w->t_font = 0;
    return 1;
}

void vdi_text(struct ws *w, short op, short sub, short *c, short *in, short *pt, short *io, short *po)
{
    switch (op) {
    case 8: {                                       /* v_gtext(x, y; the string) */
        char *s = utf8_of(in, c[3]);
        if (s)
            draw(w, pt[0], pt[1], s, 0, 0);
        free(s);
        vdi_flush(w);
        break;
    }
    case 11:                                        /* v_justified: GDP 10 */
        if (sub == 10) {
            char *s = utf8_of(in + 2, c[3] - 2);
            struct font *f = font_of(w);
            if (s && f)                     /* (a width of 0 or less: no justifying, the text as v_gtext draws it --
                                             * SYSINFO.PRG's headings came out squeezed into a blot, 2026-12-01) */
                draw(w, pt[0], pt[1], s, pt[2] > 0 ? pt[2] - advance_of(w, f, s) : 0, in[0] != 0);
            free(s);
            vdi_flush(w);
        }
        break;
    case 12: {                                      /* vst_height(height) */
        struct font *f = font_of(w);
        if (f)
            w->t_size = size_for_ascent(f, pt[1] < 1 ? 1 : pt[1]);
        sizes(w, po);
        c[2] = 2;
        break;
    }
    case 107: {                                     /* vst_point(points) */
        short p = in[0] < 1 ? 1 : in[0];
        w->t_size = p * w->dpi / 72.0;     /* the screen's 96 dpi, a printer's own */
        io[0] = p;
        struct font *bf = font_of(w);
        if (bf && bf->nbm) {                /* a bitmap font's sizes */
            const struct fnt *s = fnt_points(bf, p);
            w->t_size = s->form_h;
            io[0] = s->points;
        }
        c[4] = 1;
        sizes(w, po);
        c[2] = 2;
        break;
    }
    case 13:                                        /* vst_rotation(tenths) */
        w->t_rotation = (short)(((in[0] % 3600) + 3600) % 3600);
        io[0] = w->t_rotation;
        c[4] = 1;
        break;
    case 21:                                        /* vst_font(id) */
        io[0] = set_font(w, in[0]);
        c[4] = 1;
        break;
    case 22:                                        /* vst_color */
        w->t_color = vdi_clamp_pen(in[0]);
        io[0] = w->t_color;
        c[4] = 1;
        break;
    case 106:                                       /* vst_effects */
        w->t_effects = (short)(in[0] & 0x1F);
        io[0] = w->t_effects;
        c[4] = 1;
        break;
    case 39:                                        /* vst_alignment(h, v) */
        w->t_halign = in[0] >= 0 && in[0] <= 2 ? in[0] : 0;
        w->t_valign = in[1] >= 0 && in[1] <= 5 ? in[1] : 0;
        io[0] = w->t_halign;
        io[1] = w->t_valign;
        c[4] = 2;
        break;
    case 38:                                        /* vqt_attributes */
        io[0] = font_of(w) ? font_of(w)->id : 1;
        io[1] = w->t_color;
        io[2] = w->t_rotation;
        io[3] = w->t_halign;
        io[4] = w->t_valign;
        io[5] = w->wrmode;
        c[4] = 6;
        sizes(w, po);
        c[2] = 2;
        break;
    case 116: {                                     /* vqt_extent(string) */
        char *s = utf8_of(in, c[3]);
        struct font *f = font_of(w);
        double wd = 0, ht = 0;
        if (s && f) {
            wd = advance_of(w, f, s);               /* uses f, as it leaves it */
            cairo_font_extents_t fe;
            cairo_font_extents(w->cr, &fe);
            ht = fe.ascent + fe.descent;
        }
        free(s);
        short ww = (short)lround(wd), hh = (short)lround(ht);
        short e[8] = { 0, 0, ww, 0, ww, hh, 0, hh };
        memcpy(po, e, sizeof(e));
        c[2] = 4;
        break;
    }
    case 117: {                                     /* vqt_width(character) */
        struct font *f = font_of(w);
        char *s = utf8_of(in, 1);
        io[0] = -1;
        memset(po, 0, 6 * sizeof(short));
        const struct fnt *bs = f && f->nbm ? fnt_size(f, w->t_size, 0) : NULL;
        if (f && s && (bs ? in[0] >= bs->first && in[0] <= bs->last
                          : FT_Get_Char_Index(f->face, (unsigned short)in[0]) != 0)) {
            use_font(w, f);
            cairo_text_extents_t te;
            cairo_text_extents(w->cr, s, &te);
            io[0] = in[0];
            po[0] = (short)lround(te.x_advance);
            po[2] = (short)lround(te.x_bearing);
            po[4] = (short)lround(te.x_advance - te.x_bearing - te.width);
        }
        free(s);
        c[4] = 1;
        c[2] = 3;
        break;
    }
    case 119:                                       /* vst_load_fonts */
        io[0] = (short)load_fonts();
        if (w->gdos && gdos_n >= 0)
            io[0] = (short)ngdos;                   /* a program's under a GDOS: its fonts alone */
        w->t_loaded = io[0];                        /* vq_extnd(0)'s work_out[10] counts them (D118) */
        c[4] = 1;
        break;
    case 120:                                       /* vst_unload_fonts: kept, the
                                                       program's other workstations may
                                                       use them; this one's count none */
        w->t_loaded = 0;
        break;
    case 130: {                                     /* vqt_name(index) */
        int i = in[0] - 1;
        if (sub == 0xAD) {                          /* GemX's: its family, style, weight, width, slant (D99) */
            memset(io, 0, 103 * sizeof(short));
            if (!system_font() && i >= 0 && i < nfonts) {
                const struct font *f = &fonts[i];
                const char *fam = f->family[0] ? f->family : f->name, *sty = f->style[0] ? f->style : "Regular";
                io[0] = f->id;
                for (int k = 0; k < 49 && fam[k]; k++)
                    io[1 + k] = (unsigned char)fam[k];
                for (int k = 0; k < 49 && sty[k]; k++)
                    io[50 + k] = (unsigned char)sty[k];
                io[99] = f->weight ? f->weight : 400;
                io[100] = f->width ? f->width : 5;
                io[101] = f->italic;
                io[102] = f->nbm ? -1 : f->mono;    /* -1: not known */
            }
            c[4] = 103;
            break;
        }
        memset(io, 0, 33 * sizeof(short));
        if (!system_font() && i >= 0 && i < nfonts) {
            io[0] = fonts[i].id;
            for (int k = 0; k < 32 && fonts[i].name[k]; k++)
                io[1 + k] = (unsigned char)fonts[i].name[k];
        }
        c[4] = 33;
        if (c[3] >= 2) {                            /* NVDI's vqt_ext_name(index, 0): vector or not, the format */
            int vec = !system_font() && i >= 0 && i < nfonts && !fonts[i].nbm;
            io[33] = (short)vec;                    /* 1 a vector font */
            io[34] = (short)(vec ? 4 : 1);          /* 4 TrueType (FreeType's: OpenType too), 1 a bitmap one */
            c[4] = 35;
        }
        break;
    }
    case 131: {                                     /* vqt_fontinfo */
        struct font *f = font_of(w);
        memset(po, 0, 10 * sizeof(short));
        io[0] = 32;                                 /* the lowest and highest */
        io[1] = (short)0xFFFF;                      /* characters: Unicode's BMP */
        if (f) {
            if (f->nbm) {                       /* a bitmap font's own range */
                const struct fnt *s = fnt_size(f, w->t_size, 0);
                io[0] = s->first;
                io[1] = s->last;
            }
            use_font(w, f);
            cairo_font_extents_t fe;
            cairo_font_extents(w->cr, &fe);
            cairo_text_extents_t te;
            cairo_text_extents(w->cr, "x", &te);
            cairo_text_extents_t me;
            cairo_text_extents(w->cr, "M", &me);
            po[0] = (short)lround(f == &fonts[0] ? me.x_advance : fe.max_x_advance);   /* the cell (D97) */
            po[1] = (short)lround(fe.descent);      /* bottom */
            po[3] = (short)lround(fe.descent);      /* descent */
            po[5] = (short)lround(-te.y_bearing / 2 + 0.0);  /* half */
            po[7] = (short)lround(fe.ascent);       /* ascent */
            po[9] = (short)lround(fe.ascent);       /* top */
        }
        c[4] = 2;
        c[2] = 5;
        break;
    }
    }
}

/* ---- the bindings ------------------------------------------------------------ */

/* the Atari's characters below 20h and its 7Fh, as Terminus has them (no
 * glyph: 0, the byte kept): its arrows up, down, right, left (01h-04h, a
 * box character's), the check mark, the note, CR and FF's pictures, the
 * clock face's digits (10h-19h), schwa, the house; tab, line feed, CR and
 * escape are left to be what they are */
static const uint16_t atari_low[32] = {
    0, 0x2191, 0x2193, 0x2192, 0x2190, 0x00D7, 0, 0, 0x2713, 0, 0, 0x266A, 0x240C, 0, 0, 0,
    '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 0x0259, 0, 0, 0, 0, 0,
};

/* a byte that is no part of UTF-8 -- an old program's own strings, in
 * GemX's 8-bit set (a ported program built with a PC code page): that
 * page's character (CODEPAGE, 858 by default; D33, the user's 2026-11-22).
 * The Atari programs' bytes never come here: GEM68 makes them UTF-8. */
static unsigned legacy(unsigned b)
{
    if (b < 0x20)
        return atari_low[b] ? atari_low[b] : b;
    if (b == 0x7F)
        return 0x2302;
    static const uint16_t *set;
    if (!set)
        set = codepage_now();
    return set[b - 0x80] ? set[b - 0x80] : '?';
}

/* s's code points into in (at most n); how many.  UTF-8, a byte outside
 * a whole sequence read in the Atari's set (legacy); a character past
 * 16 bits a replacement character. */
static int codes(const char *s, short *in, int n)
{
    int k = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && k < n) {
        unsigned c = *p++;
        int more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : c >= 0xE0 && c < 0xF0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
        int whole = more >= 0;
        for (int i = 0; i < more && whole; i++)
            whole = (p[i] & 0xC0) == 0x80;
        if (!whole || (more == 0 && (c < 0x20 || c == 0x7F))) {
            c = legacy(c);
        } else if (more == 1) {
            c = (c & 0x1F) << 6 | (p[0] & 0x3F);
        } else if (more == 2) {
            c = (c & 0x0F) << 12 | (p[0] & 0x3F) << 6 | (p[1] & 0x3F);
        } else if (more == 3) {
            c = 0xFFFD;
        }
        if (whole)
            p += more;
        in[k++] = (short)c;
    }
    return k;
}

static void tcall(short op, short sub, short h, short npt, short *pt, short nin, short *in, short *io,
                  short *po)
{
    short contrl[16] = { op, npt, 0, nin, 0, sub, h };
    static short dummy[64];
    VDIPB pb = { contrl, in ? in : dummy, pt ? pt : dummy, io ? io : dummy, po ? po : dummy };
    vdi(&pb);
}

void v_gtext(short h, short x, short y, const char *s)
{
    short in[512], pt[2] = { x, y };
    tcall(8, 0, h, 1, pt, (short)codes(s, in, 512), in, NULL, NULL);
}

void v_justified(short h, short x, short y, const char *s, short length, short wordspace, short charspace)
{
    short in[514], pt[4] = { x, y, length, 0 };
    in[0] = wordspace;
    in[1] = charspace;
    tcall(11, 10, h, 2, pt, (short)(2 + codes(s, in + 2, 512)), in, NULL, NULL);
}

void vst_height(short h, short height, short *cw, short *ch, short *cellw, short *cellh)
{
    short pt[2] = { 0, height }, po[4] = { 0 };
    tcall(12, 0, h, 1, pt, 0, NULL, NULL, po);
    *cw = po[0], *ch = po[1], *cellw = po[2], *cellh = po[3];
}

short vst_point(short h, short point, short *cw, short *ch, short *cellw, short *cellh)
{
    short in[1] = { point }, io[1] = { 0 }, po[4] = { 0 };
    tcall(107, 0, h, 0, NULL, 1, in, io, po);
    *cw = po[0], *ch = po[1], *cellw = po[2], *cellh = po[3];
    return io[0];
}

static short tset1(short op, short h, short v)
{
    short in[1] = { v }, io[1] = { 0 };
    tcall(op, 0, h, 0, NULL, 1, in, io, NULL);
    return io[0];
}

short vst_rotation(short h, short angle) { return tset1(13, h, angle); }
short vst_font(short h, short id) { return tset1(21, h, id); }
short vst_color(short h, short color) { return tset1(22, h, color); }
short vst_effects(short h, short effects) { return tset1(106, h, effects); }

void vst_alignment(short h, short hin, short vin, short *hout, short *vout)
{
    short in[2] = { hin, vin }, io[2] = { 0 };
    tcall(39, 0, h, 0, NULL, 2, in, io, NULL);
    *hout = io[0];
    *vout = io[1];
}

void vqt_attributes(short h, short *attrib)
{
    short io[6], po[4];
    tcall(38, 0, h, 0, NULL, 0, NULL, io, po);
    memcpy(attrib, io, 6 * sizeof(short));
    memcpy(attrib + 6, po, 4 * sizeof(short));
}

void vqt_extent(short h, const char *s, short *extent)
{
    short in[512];
    tcall(116, 0, h, 0, NULL, (short)codes(s, in, 512), in, NULL, extent);
}

short vqt_width(short h, short ch, short *cellw, short *left, short *right)
{
    short in[1] = { ch }, io[1] = { 0 }, po[6] = { 0 };
    tcall(117, 0, h, 0, NULL, 1, in, io, po);
    *cellw = po[0], *left = po[2], *right = po[4];
    return io[0];
}

short vst_load_fonts(short h, short reserved)
{
    (void)reserved;
    short io[1] = { 0 };
    tcall(119, 0, h, 0, NULL, 0, NULL, io, NULL);
    return io[0];
}

void vst_unload_fonts(short h, short reserved)
{
    (void)reserved;
    tcall(120, 0, h, 0, NULL, 0, NULL, NULL, NULL);
}

short vqt_name(short h, short index, char *name)
{
    short in[1] = { index }, io[33] = { 0 };
    tcall(130, 0, h, 0, NULL, 1, in, io, NULL);
    for (int k = 0; k < 32; k++)
        name[k] = (char)io[1 + k];
    name[32] = 0;
    return io[0];
}

/* GemX's: font `index`'s family and style (49 characters each, UTF-8), its weight (100-950), width (1-9, 5
 * normal) and slant, whether it is monospaced (-1 not known); its id (D99) */
short vqt_xname(short h, short index, char *family, char *style, short *weight, short *width, short *italic,
                short *mono)
{
    short in[1] = { index }, io[103] = { 0 };
    tcall(130, 0xAD, h, 0, NULL, 1, in, io, NULL);
    for (int k = 0; k < 49; k++) {
        if (family)
            family[k] = (char)io[1 + k];
        if (style)
            style[k] = (char)io[50 + k];
    }
    if (family)
        family[49] = 0;
    if (style)
        style[49] = 0;
    if (weight)
        *weight = io[99];
    if (width)
        *width = io[100];
    if (italic)
        *italic = io[101];
    if (mono)
        *mono = io[102];
    return io[0];
}

void vqt_fontinfo(short h, short *minade, short *maxade, short *distances, short *maxwidth, short *effects)
{
    short io[2] = { 0 }, po[10] = { 0 };
    tcall(131, 0, h, 0, NULL, 0, NULL, io, po);
    *minade = io[0];
    *maxade = io[1];
    *maxwidth = po[0];
    distances[0] = po[1];
    distances[1] = po[3];
    distances[2] = po[5];
    distances[3] = po[7];
    distances[4] = po[9];
    effects[0] = po[2];
    effects[1] = po[4];
    effects[2] = po[6];
}

/* ---- for G4e: the alpha screen's cells, the string device's echo ------------- */

struct tstate {
    int    font;
    double size;
    short  rotation, color, effects, halign, valign, wrmode;
};

static void t_save(struct ws *w, struct tstate *s)
{
    *s = (struct tstate){ w->t_font, w->t_size, w->t_rotation, w->t_color, w->t_effects,
                          w->t_halign, w->t_valign, w->wrmode };
}

static void t_restore(struct ws *w, const struct tstate *s)
{
    w->t_font = s->font, w->t_size = s->size, w->t_rotation = s->rotation;
    w->t_color = s->color, w->t_effects = s->effects, w->t_halign = s->halign;
    w->t_valign = s->valign, w->wrmode = s->wrmode;
}

/* The system font at its own size, from a cell's top left. */
static void t_system(struct ws *w)
{
    w->t_font = 0;
    w->t_size = 16;                 /* 8x16 cells (D53) */
    w->t_rotation = w->t_effects = w->t_halign = 0;
    w->t_valign = 5;
}

void vdi_alpha_cell(struct ws *w, int *cw, int *ch)
{
    struct tstate s;
    short po[4] = { 0 };
    t_save(w, &s);
    t_system(w);
    sizes(w, po);
    t_restore(w, &s);
    *cw = po[2];
    *ch = po[3];
}

/* n code points at (x, y), a cell's top left: black on pen 0's white, or
 * reversed. */
void vdi_alpha_text(struct ws *w, int x, int y, const short *cp, int n, int reverse)
{
    char *str = utf8_of(cp, n);
    if (!str)
        return;
    struct tstate s;
    int cw, ch;
    vdi_alpha_cell(w, &cw, &ch);
    t_save(w, &s);
    t_system(w);
    if (reverse) {
        cairo_save(w->cr);
        cairo_set_operator(w->cr, CAIRO_OPERATOR_SOURCE);
        vdi_source_raw(w->cr, BLACK);
        cairo_rectangle(w->cr, x, y, n * cw, ch);
        cairo_fill(w->cr);
        cairo_restore(w->cr);
        w->wrmode = MD_TRANS;
        w->t_color = WHITE;
    } else {
        w->wrmode = MD_REPLACE;
        w->t_color = BLACK;
    }
    draw(w, (short)x, (short)y, str, 0, 0);
    t_restore(w, &s);
    vdi_flush(w);
    free(str);
}

/* The string device's echo: what has been typed, at (x, y), in the
 * text's own attributes. */
void vdi_text_echo(struct ws *w, short x, short y, const short *cp, int n)
{
    char *str = utf8_of(cp, n);
    if (str && *str)
        draw(w, x, y, str, 0, 0);
    vdi_flush(w);
    free(str);
}

int vdi_codes(const char *s, short *in, int n)
{
    return codes(s, in, n);
}

char *vdi_utf8(const short *in, int n)
{
    return utf8_of(in, n);
}
