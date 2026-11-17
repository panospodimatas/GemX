/*
 * NAppGUI's draw2d on OpenTOS (G13, design.md D64): GTK's cairo drawing,
 * text through cairo's FreeType fonts with no Pango, images by stb_image.
 * OpenTOS port, MIT (as NAppGUI's).
 *
 * File: draw2d_opentos.ixx
 *
 */

#ifndef __DRAWLIB_OPENTOS_IXX__
#define __DRAWLIB_OPENTOS_IXX__

#include "../draw2d.ixx"
#include <cairo.h>

#if !defined(__OPENTOS__) && !defined(__GEMX__)
#error This file is only for OpenTOS and Gem-X
#endif

typedef enum _fillmode_t
{
    ekFILL_SOLID,
    ekFILL_LINEAR
} fillmode_t;

/* A font: a face of the system's (C:\SYSTEM\FONTS) at a size in pixels,
 * cairo's scaled font for it and its metrics */
struct _osfont_t
{
    char_t family[64];
    real32_t size;
    uint32_t style;
    cairo_font_face_t *face;
    cairo_scaled_font_t *scaled;
    real32_t ascent;
    real32_t descent;
    real32_t height;
    bool_t mono;
};

struct _dctx_t
{
    pixformat_t format;
    double offset_x;
    double offset_y;
    uint32_t width;
    uint32_t height;
    cairo_t *cairo;
    cairo_matrix_t origin;
    cairo_surface_t *surface;
    cairo_pattern_t *lpattern;
    cairo_extend_t wrap_mode;
    cairo_matrix_t transform;
    cairo_matrix_t pattern_matrix;
    color_t text_color;
    color_t fill_color;
    color_t stroke_color;
    color_t source_color;
    fillmode_t fillmode;
    double line_dash[16];
    int dash_count;
    real32_t text_width;
    align_t text_halign;
    align_t text_valign;
    align_t text_intalign;
    ellipsis_t ellipsis;
    Font *font;
    align_t image_halign;
    align_t image_valign;
    bool_t cartesian_system;
    bool_t raster_mode;
    bool_t fill_line;
};

#endif
