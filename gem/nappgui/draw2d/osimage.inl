/*
 * NAppGUI's draw2d on GEM (G13).
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osimage.inl
 *
 */

#include "../draw2d.ixx"
#include <cairo.h>

__EXTERN_C

cairo_surface_t *_osimage_surface(const OSImage *image, const uint32_t frame_index);

__END_C
