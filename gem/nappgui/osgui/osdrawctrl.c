/*
 * NAppGUI's osgui on GEM (G13, design.md D64, D73): the parts of
 * controls drawn in views (list boxes', tables').
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osdrawctrl.c
 *
 * What NAppGUI's custom-drawn controls ask drawn -- a row's background,
 * a column's header, its sort arrow, the focus's frame, a check box,
 * text -- drawn with cairo on the view's drawing context in GEM's look
 * (D73's Classic): black on white, grey lines, the chosen row black with
 * white text (grey with black text when the view has not the focus), a
 * check box a white square with a cross in it.
 */

#include "osglobals_gemx.inl"
#include "../osdrawctrl.h"
#include <draw2d/draw.h>
#include <draw2d/dctxh.h>
#include <draw2d/font.h>
#include <draw2d/color.h>
#include <sewer/cassert.h>
#include <cairo.h>

/* a check box's side, in pixels */
static const uint32_t i_CHECK_SIZE = 14;

/*---------------------------------------------------------------------------*/

static void i_source(cairo_t *cairo, const color_t color)
{
    real32_t r, g, b, a;
    color_get_rgbaf(color, &r, &g, &b, &a);
    cairo_set_source_rgba(cairo, (double)r, (double)g, (double)b, (double)a);
}

/*---------------------------------------------------------------------------*/

static void i_fill(cairo_t *cairo, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const color_t color)
{
    cairo_save(cairo);
    i_source(cairo, color);
    cairo_rectangle(cairo, (double)x, (double)y, (double)width, (double)height);
    cairo_fill(cairo);
    cairo_restore(cairo);
}

/*---------------------------------------------------------------------------*/

/* a rectangle's outline, a pixel wide, inside it */
static void i_frame(cairo_t *cairo, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const color_t color)
{
    if (width < 1 || height < 1)
        return;
    cairo_save(cairo);
    cairo_set_antialias(cairo, CAIRO_ANTIALIAS_NONE);
    cairo_set_line_width(cairo, 1.);
    cairo_set_dash(cairo, NULL, 0, 0.);
    i_source(cairo, color);
    cairo_rectangle(cairo, (double)x + .5, (double)y + .5, (double)width - 1., (double)height - 1.);
    cairo_stroke(cairo);
    cairo_restore(cairo);
}

/*---------------------------------------------------------------------------*/

static color_t i_white(void)
{
    return color_rgb(255, 255, 255);
}

/*---------------------------------------------------------------------------*/

static color_t i_black(void)
{
    return color_rgb(0, 0, 0);
}

/*---------------------------------------------------------------------------*/

Font *osdrawctrl_font(const DCtx *ctx)
{
    unref(ctx);
    return font_system(font_regular_size(), 0);
}

/*---------------------------------------------------------------------------*/

uint32_t osdrawctrl_row_padding(const DCtx *ctx)
{
    unref(ctx);
    return 4;
}

/*---------------------------------------------------------------------------*/

uint32_t osdrawctrl_check_width(const DCtx *ctx)
{
    unref(ctx);
    return i_CHECK_SIZE;
}

/*---------------------------------------------------------------------------*/

uint32_t osdrawctrl_check_height(const DCtx *ctx)
{
    unref(ctx);
    return i_CHECK_SIZE;
}

/*---------------------------------------------------------------------------*/

ctrl_msel_t osdrawctrl_multisel(const DCtx *ctx, const vkey_t key)
{
    unref(ctx);
    if (key == ekKEY_LCTRL || key == ekKEY_RCTRL)
        return ekCTRL_MSEL_SINGLE;
    else if (key == ekKEY_LSHIFT || key == ekKEY_RSHIFT)
        return ekCTRL_MSEL_BURST;
    return ekCTRL_MSEL_NO;
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_clear(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const enum_t nonused)
{
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    unref(nonused);
    i_fill(cairo, x, y, width, height, i_white());
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_header(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state)
{
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    color_t back = color_rgb(224, 224, 224);
    switch (state)
    {
    case ekCTRL_STATE_NORMAL:
    case ekCTRL_STATE_BKNORMAL:
    case ekCTRL_STATE_DISABLED:
        back = color_rgb(224, 224, 224);
        break;

    case ekCTRL_STATE_HOT:
    case ekCTRL_STATE_BKHOT:
        back = color_rgb(240, 240, 240);
        break;

    case ekCTRL_STATE_PRESSED:
    case ekCTRL_STATE_BKPRESSED:
        back = color_rgb(192, 192, 192);
        break;

    default:
        cassert_default(state);
    }

    i_fill(cairo, x, y, width, height, back);
    i_frame(cairo, x, y, width, height, _osglobals_border_color());
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_indicator(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const indicator_t indicator)
{
    static const double i_SIZE = 8.;
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    double cx = (double)x + (double)width / 2.;
    double top = (double)y;
    unref(height);
    if (indicator != ekINDUP_ARROW && indicator != ekINDDOWN_ARROW)
        return;

    cairo_save(cairo);
    i_source(cairo, _osglobals_text_color());
    if (indicator == ekINDUP_ARROW)
    {
        cairo_move_to(cairo, cx, top);
        cairo_line_to(cairo, cx + i_SIZE / 2., top + i_SIZE / 2.);
        cairo_line_to(cairo, cx - i_SIZE / 2., top + i_SIZE / 2.);
    }
    else
    {
        cairo_move_to(cairo, cx - i_SIZE / 2., top);
        cairo_line_to(cairo, cx + i_SIZE / 2., top);
        cairo_line_to(cairo, cx, top + i_SIZE / 2.);
    }
    cairo_close_path(cairo);
    cairo_fill(cairo);
    cairo_restore(cairo);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_fill(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state)
{
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    color_t color = i_white();
    switch (state)
    {
    case ekCTRL_STATE_NORMAL:
    case ekCTRL_STATE_BKNORMAL:
    case ekCTRL_STATE_DISABLED:
        color = i_white();
        break;

    case ekCTRL_STATE_HOT:
    case ekCTRL_STATE_BKHOT:
        color = color_rgb(232, 232, 232);
        break;

    case ekCTRL_STATE_PRESSED:
        color = _osglobals_sel_color();
        break;

    case ekCTRL_STATE_BKPRESSED:
        color = color_rgb(192, 192, 192);
        break;

    default:
        cassert_default(state);
    }

    i_fill(cairo, x, y, width, height, color);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_focus(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state)
{
    static const double i_DASH[2] = {1., 1.};
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    if (width < 4 || height < 4)
        return;
    cairo_save(cairo);
    cairo_set_antialias(cairo, CAIRO_ANTIALIAS_NONE);
    cairo_set_line_width(cairo, 1.);
    cairo_set_dash(cairo, i_DASH, 2, 0.);
    /* on the chosen row's black, white */
    i_source(cairo, state == ekCTRL_STATE_PRESSED ? _osglobals_seltext_color() : _osglobals_text_color());
    cairo_rectangle(cairo, (double)x + 1.5, (double)y + 1.5, (double)width - 3., (double)height - 3.);
    cairo_stroke(cairo);
    cairo_restore(cairo);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_line(DCtx *ctx, const int32_t x0, const int32_t y0, const int32_t x1, const int32_t y1)
{
    draw_line_imp(ctx, (real32_t)x0, (real32_t)y0, (real32_t)x1, (real32_t)y1, TRUE);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_text(DCtx *ctx, const char_t *text, const int32_t x, const int32_t y, const ctrl_state_t state)
{
    color_t color = dctx_text_color(ctx);
    color_t ncolor = color;

    if (color == kCOLOR_TRANSPARENT)
    {
        switch (state)
        {
        case ekCTRL_STATE_NORMAL:
        case ekCTRL_STATE_BKNORMAL:
        case ekCTRL_STATE_HOT:
        case ekCTRL_STATE_BKHOT:
        case ekCTRL_STATE_BKPRESSED:
            ncolor = _osglobals_text_color();
            break;
        case ekCTRL_STATE_PRESSED:
            ncolor = _osglobals_seltext_color();
            break;
        case ekCTRL_STATE_DISABLED:
            ncolor = color_rgb(128, 128, 128);
            break;
        default:
            cassert_default(state);
        }
    }
    /* a colour of the program's, but white on the chosen row's black */
    else if (state == ekCTRL_STATE_PRESSED)
    {
        ncolor = _osglobals_seltext_color();
    }

    draw_text_color(ctx, ncolor);
    draw_text_raster(ctx, text, (real32_t)x, (real32_t)y);
    draw_text_color(ctx, color);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_image(DCtx *ctx, const Image *image, const int32_t x, const int32_t y, const ctrl_state_t state)
{
    draw_image(ctx, image, (real32_t)x, (real32_t)y);
    unref(state);
}

/*---------------------------------------------------------------------------*/

static void i_check(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state, const bool_t checked)
{
    cairo_t *cairo = cast(dctx_native(ctx), cairo_t);
    color_t ink = state == ekCTRL_STATE_DISABLED ? color_rgb(128, 128, 128) : i_black();
    color_t paper = (state == ekCTRL_STATE_HOT || state == ekCTRL_STATE_BKHOT) ? color_rgb(240, 240, 240) : i_white();
    i_fill(cairo, x, y, width, height, paper);
    i_frame(cairo, x, y, width, height, ink);
    if (checked == TRUE && width > 6 && height > 6)
    {
        /* GEM's cross */
        cairo_save(cairo);
        cairo_set_line_width(cairo, 2.);
        cairo_set_dash(cairo, NULL, 0, 0.);
        cairo_set_line_cap(cairo, CAIRO_LINE_CAP_BUTT);
        i_source(cairo, ink);
        cairo_move_to(cairo, (double)x + 3., (double)y + 3.);
        cairo_line_to(cairo, (double)(x + (int32_t)width) - 3., (double)(y + (int32_t)height) - 3.);
        cairo_move_to(cairo, (double)(x + (int32_t)width) - 3., (double)y + 3.);
        cairo_line_to(cairo, (double)x + 3., (double)(y + (int32_t)height) - 3.);
        cairo_stroke(cairo);
        cairo_restore(cairo);
    }
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_checkbox(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state)
{
    i_check(ctx, x, y, width, height, state, TRUE);
}

/*---------------------------------------------------------------------------*/

void osdrawctrl_uncheckbox(DCtx *ctx, const int32_t x, const int32_t y, const uint32_t width, const uint32_t height, const ctrl_state_t state)
{
    i_check(ctx, x, y, width, height, state, FALSE);
}
