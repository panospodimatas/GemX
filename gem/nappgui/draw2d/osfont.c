/*
 * NAppGUI's draw2d on GEM (G13, design.md D53, D64): fonts.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osfont.c
 *
 * The system's faces (C:\SYSTEM\FONTS, the VDI's): Noto Sans, the system
 * family and the AES's text (D53), and Terminus, the monospace one, each
 * in regular and bold; italic is FreeType's oblique of the upright face
 * (cairo's synthesis), as Noto Sans has no italic here.  Any other family
 * is Noto Sans.  A font is cairo's scaled font of the face at its size in
 * pixels (13: the AES's 10 points); its metrics and every text's extents
 * are cairo's (textlay.c), as what draws it.
 */

#include "draw2d_gemx.ixx"
#include "textlay.inl"
#include "../font.h"
#include "../font.inl"
#include "../dctxh.h"
#include "../draw2d.inl"
#include <core/arrpt.h>
#include <core/heap.h>
#include <core/strings.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <cairo-ft.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <threads.h>

#define FONT_DIR "/System/Fonts/"                   /* GemX: the same names as the bare-metal edition's (tools/userland.py) */
#define SYSTEM_FAMILY "Noto Sans"
#define MONO_FAMILY "Fira Code"               /* D96 */

static String *i_SYSTEM_FONT_FAMILY = NULL;
static real32_t kFONT_REGULAR_SIZE = 13.f;
static real32_t kFONT_SMALL_SIZE = 11.f;
static real32_t kFONT_MINI_SIZE = 9.f;

/* the faces: Noto Sans and Fira Code, regular and bold, loaded once */
static FT_Library i_FT = NULL;
static cairo_font_face_t *i_FACES[2][2];
static once_flag i_ONCE = ONCE_FLAG_INIT;
static const char_t *i_FILES[2][2] = {{FONT_DIR "NOTOSANS.TTF", FONT_DIR "NOTOSANB.TTF"},
                                      {FONT_DIR "FIRACODE.TTF", FONT_DIR "FIRACODB.TTF"}};

static const cairo_user_data_key_t i_FT_KEY = {0};

static void i_ft_done(void *face)
{
    FT_Done_Face((FT_Face)face);
}

/*---------------------------------------------------------------------------*/

static void i_load_faces(void)
{
    uint32_t f, b;
    if (FT_Init_FreeType(&i_FT) != 0)
        return;
    for (f = 0; f < 2; ++f)
    {
        for (b = 0; b < 2; ++b)
        {
            FT_Face face = NULL;
            if (FT_New_Face(i_FT, i_FILES[f][b], 0, &face) == 0)
            {
                i_FACES[f][b] = cairo_ft_font_face_create_for_ft_face(face, 0);
                cairo_font_face_set_user_data(i_FACES[f][b], &i_FT_KEY, face, i_ft_done);
            }
        }
    }
}

/*---------------------------------------------------------------------------*/

void osfont_alloc_globals(void)
{
    if (i_SYSTEM_FONT_FAMILY == NULL)
        i_SYSTEM_FONT_FAMILY = str_c(SYSTEM_FAMILY);
}

/*---------------------------------------------------------------------------*/

void osfont_dealloc_globals(void)
{
    str_destopt(&i_SYSTEM_FONT_FAMILY);
}

/*---------------------------------------------------------------------------*/

static uint32_t i_family_index(const char_t *family)
{
    if (str_equ_c(family, "__MONOSPACE__") == TRUE || str_equ_nocase(family, MONO_FAMILY) == TRUE)
        return 1;
    return 0;
}

/*---------------------------------------------------------------------------*/

OSFont *osfont_create(const char_t *family, const real32_t size, const real32_t width, const real32_t xscale, const uint32_t style)
{
    OSFont *font = heap_new0(OSFont);
    uint32_t f = 0, b = 0;
    cairo_font_face_t *face = NULL;
    cairo_matrix_t fm, ctm;
    cairo_font_options_t *opts = NULL;
    cairo_font_extents_t fe;
    unref(width);
    unref(xscale);
    call_once(&i_ONCE, i_load_faces);
    f = i_family_index(family);
    b = (style & ekFBOLD) ? 1 : 0;
    face = i_FACES[f][b] != NULL ? i_FACES[f][b] : i_FACES[f][0] != NULL ? i_FACES[f][0] : i_FACES[0][0];
    if (face != NULL && (style & ekFITALIC))
    {
        /* an oblique of its own: synthesis is the face's setting */
        FT_Face ft = (FT_Face)cairo_font_face_get_user_data(face, &i_FT_KEY);
        FT_Face ft2 = NULL;
        if (ft != NULL && FT_New_Face(i_FT, i_FILES[f][b && i_FACES[f][1] != NULL ? 1 : 0], 0, &ft2) == 0)
        {
            face = cairo_ft_font_face_create_for_ft_face(ft2, 0);
            cairo_font_face_set_user_data(face, &i_FT_KEY, ft2, i_ft_done);
            cairo_ft_font_face_set_synthesize(face, CAIRO_FT_SYNTHESIZE_OBLIQUE |
                                                        ((style & ekFBOLD) && i_FACES[f][1] == NULL ? CAIRO_FT_SYNTHESIZE_BOLD : 0));
        }
        else
        {
            cairo_font_face_reference(face);
        }
    }
    else if (face != NULL)
    {
        cairo_font_face_reference(face);
    }
    str_copy_c(font->family, sizeof(font->family), f == 1 ? MONO_FAMILY : SYSTEM_FAMILY);
    font->size = size;
    font->style = style;
    font->face = face;
    font->mono = (bool_t)(f == 1);
    cairo_matrix_init_scale(&fm, (double)size, (double)size);
    cairo_matrix_init_identity(&ctm);
    opts = cairo_font_options_create();
    cairo_font_options_set_hint_metrics(opts, CAIRO_HINT_METRICS_ON);
    font->scaled = face != NULL ? cairo_scaled_font_create(face, &fm, &ctm, opts) : NULL;
    cairo_font_options_destroy(opts);
    if (font->scaled != NULL)
    {
        cairo_scaled_font_extents(font->scaled, &fe);
        font->ascent = (real32_t)fe.ascent;
        font->descent = (real32_t)fe.descent;
        font->height = (real32_t)(uint32_t)(fe.ascent + fe.descent + .999);
    }
    else
    {
        font->ascent = size * .8f;
        font->descent = size * .2f;
        font->height = size;
    }
    return font;
}

/*---------------------------------------------------------------------------*/

void osfont_destroy(OSFont **font)
{
    cassert_no_null(font);
    cassert_no_null(*font);
    if ((*font)->scaled != NULL)
        cairo_scaled_font_destroy((*font)->scaled);
    if ((*font)->face != NULL)
        cairo_font_face_destroy((*font)->face);
    heap_delete(font, OSFont);
}

/*---------------------------------------------------------------------------*/

String *osfont_family_name(const OSFont *font)
{
    cassert_no_null(font);
    return str_c(font->family);
}

/*---------------------------------------------------------------------------*/

font_family_t osfont_system(const char_t *family)
{
    if (str_equ(i_SYSTEM_FONT_FAMILY, family) == TRUE)
        return ekFONT_FAMILY_SYSTEM;
    if (str_equ_c(MONO_FAMILY, family) == TRUE)
        return ekFONT_FAMILY_MONOSPACE;
    return ENUM_MAX(font_family_t);
}

/*---------------------------------------------------------------------------*/

real32_t osfont_ascent(const OSFont *font)
{
    cassert_no_null(font);
    return font->ascent;
}

/*---------------------------------------------------------------------------*/

real32_t osfont_descent(const OSFont *font)
{
    cassert_no_null(font);
    return font->descent;
}

/*---------------------------------------------------------------------------*/

real32_t osfont_leading(const OSFont *font, const real32_t size)
{
    cassert_no_null(font);
    return font->height - size;
}

/*---------------------------------------------------------------------------*/

real32_t osfont_cell_size(const OSFont *font)
{
    cassert_no_null(font);
    return font->height;
}

/*---------------------------------------------------------------------------*/

real32_t osfont_avg_width(const OSFont *font, const real32_t xscale)
{
    real32_t width = 0, height = 0;
    uint32_t len = 0;
    const char_t *str = _draw2d_str_avg_char_width(&len);
    cassert_no_null(font);
    osfont_extents(font, str, xscale, -1, &width, &height);
    unref(height);
    return width / (real32_t)len;
}

/*---------------------------------------------------------------------------*/

bool_t osfont_is_monospace(const OSFont *font)
{
    cassert_no_null(font);
    return font->mono;
}

/*---------------------------------------------------------------------------*/

void osfont_extents(const OSFont *font, const char_t *text, const real32_t xscale, const real32_t refwidth, real32_t *width, real32_t *height)
{
    _textlay_extents(font, text, xscale, refwidth, width, height);
}

/*---------------------------------------------------------------------------*/

const void *osfont_native(const OSFont *font)
{
    cassert_no_null(font);
    return cast(font, void);
}

/*---------------------------------------------------------------------------*/

const void *osfont_native_dpi(OSFont *font, const uint32_t dpi)
{
    cassert_no_null(font);
    unref(dpi);
    return cast(font, void);
}

/*---------------------------------------------------------------------------*/

void osfont_metrics_dpi(const uint32_t dpi)
{
    unref(dpi);
}

/*---------------------------------------------------------------------------*/

real32_t font_regular_size(void)
{
    return kFONT_REGULAR_SIZE;
}

/*---------------------------------------------------------------------------*/

real32_t font_small_size(void)
{
    return kFONT_SMALL_SIZE;
}

/*---------------------------------------------------------------------------*/

real32_t font_mini_size(void)
{
    return kFONT_MINI_SIZE;
}

/*---------------------------------------------------------------------------*/

bool_t font_exists_family(const char_t *font_family)
{
    return (bool_t)(str_equ_nocase(font_family, SYSTEM_FAMILY) == TRUE || str_equ_nocase(font_family, MONO_FAMILY) == TRUE);
}

/*---------------------------------------------------------------------------*/

static ArrPt(String) *i_installed_families(const bool_t only_mono)
{
    ArrPt(String) *fonts = arrpt_create(String);
    if (only_mono == FALSE)
    {
        String *font = str_c(SYSTEM_FAMILY);
        arrpt_append(fonts, font, String);
    }
    {
        String *font = str_c(MONO_FAMILY);
        arrpt_append(fonts, font, String);
    }
    return fonts;
}

/*---------------------------------------------------------------------------*/

ArrPt(String) *font_installed_families(void)
{
    return i_installed_families(FALSE);
}

/*---------------------------------------------------------------------------*/

ArrPt(String) *font_installed_monospace(void)
{
    return i_installed_families(TRUE);
}

/*---------------------------------------------------------------------------*/

void dctx_set_default_osfont(DCtx *ctx, const void *font)
{
    const OSFont *ofont = cast_const(font, OSFont);
    unref(ctx);
    if (ofont == NULL)
        return;
    str_destopt(&i_SYSTEM_FONT_FAMILY);
    i_SYSTEM_FONT_FAMILY = str_c(ofont->family);
    kFONT_REGULAR_SIZE = ofont->size;
    kFONT_SMALL_SIZE = kFONT_REGULAR_SIZE - 2.f;
    kFONT_MINI_SIZE = kFONT_REGULAR_SIZE - 4.f;
}
