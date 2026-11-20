/*
 * NAppGUI's draw2d on GEM (G13): text laid out without Pango.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: textlay.inl
 *
 */

#include "draw2d_gemx.ixx"

__EXTERN_C

void _textlay_extents(const OSFont *font, const char_t *text, const real32_t xscale, const real32_t refwidth, real32_t *width, real32_t *height);

void _textlay_draw(cairo_t *cairo, const OSFont *font, const char_t *text, const double x, const double y, const real32_t xscale, const real32_t width, const align_t intalign, const ellipsis_t ellipsis, const bool_t path);

real32_t _textlay_width(const OSFont *font, const char_t *text, const uint32_t nbytes);

__END_C
