/*
 * NAppGUI's draw2d on GEM (G13, design.md D64): images.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osimage.c
 *
 * GTK took its codecs from gdk-pixbuf; here they are stb_image's (PNG,
 * JPEG, GIF -- its frames and their times --, BMP and the rest it reads)
 * and stb_image_write's (PNG, JPEG, BMP: no GIF).  An image is a cairo
 * surface a frame, ARGB32 (premultiplied, cairo's), what draw2d draws.
 */

#include "draw2d_gemx.ixx"
#include "osimage.inl"
#include "../image.inl"
#include "../imgutil.inl"
#include "../dctxh.h"
#include "../pixbuf.h"
#include <core/heap.h>
#include <core/stream.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <string.h>

#define STBI_NO_STDIO
#define STBI_NO_THREAD_LOCALS
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb_image.h"

#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

struct _osimage_t
{
    uint32_t width;
    uint32_t height;
    uint32_t num_frames;
    uint32_t num_loops;
    cairo_surface_t **frames;
    real32_t *delays;
};

/*---------------------------------------------------------------------------*/

void osimage_alloc_globals(void)
{
}

/*---------------------------------------------------------------------------*/

void osimage_dealloc_globals(void)
{
}

/*---------------------------------------------------------------------------*/

static OSImage *i_osimage(const uint32_t width, const uint32_t height, const uint32_t num_frames)
{
    OSImage *image = heap_new0(OSImage);
    image->width = width;
    image->height = height;
    image->num_frames = num_frames;
    image->frames = heap_new_n0(num_frames, cairo_surface_t *);
    image->delays = heap_new_n0(num_frames, real32_t);
    return image;
}

/*---------------------------------------------------------------------------*/

/* a surface of straight RGBA bytes */
static cairo_surface_t *i_surface_rgba(const byte_t *rgba, const uint32_t width, const uint32_t height)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)width, (int)height);
    uint32_t *dst = (uint32_t *)cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s) / 4;
    uint32_t i, j;
    cairo_surface_flush(s);
    for (j = 0; j < height; ++j)
    {
        for (i = 0; i < width; ++i, rgba += 4)
        {
            uint32_t a = rgba[3];
            uint32_t r = (rgba[0] * a + 127) / 255, g = (rgba[1] * a + 127) / 255, b = (rgba[2] * a + 127) / 255;
            dst[j * stride + i] = (a << 24) | (r << 16) | (g << 8) | b;
        }
    }
    cairo_surface_mark_dirty(s);
    return s;
}

/*---------------------------------------------------------------------------*/

/* a surface's straight RGBA bytes, width * height * 4 */
static byte_t *i_rgba(cairo_surface_t *s, uint32_t *width, uint32_t *height)
{
    uint32_t w = (uint32_t)cairo_image_surface_get_width(s);
    uint32_t h = (uint32_t)cairo_image_surface_get_height(s);
    int stride = cairo_image_surface_get_stride(s) / 4;
    const uint32_t *src = NULL;
    byte_t *rgba = cast(bmem_malloc(w * h * 4), byte_t), *d = rgba;
    bool_t has_alpha = (bool_t)(cairo_image_surface_get_format(s) == CAIRO_FORMAT_ARGB32);
    uint32_t i, j;
    cairo_surface_flush(s);
    src = (const uint32_t *)cairo_image_surface_get_data(s);
    for (j = 0; j < h; ++j)
    {
        for (i = 0; i < w; ++i, d += 4)
        {
            uint32_t p = src[j * stride + i];
            uint32_t a = has_alpha ? p >> 24 : 255;
            uint32_t r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            if (a != 0 && a != 255)
            {
                r = (r * 255 + a / 2) / a;
                g = (g * 255 + a / 2) / a;
                b = (b * 255 + a / 2) / a;
            }
            d[0] = (byte_t)(r > 255 ? 255 : r);
            d[1] = (byte_t)(g > 255 ? 255 : g);
            d[2] = (byte_t)(b > 255 ? 255 : b);
            d[3] = (byte_t)a;
        }
    }
    *width = w;
    *height = h;
    return rgba;
}

/*---------------------------------------------------------------------------*/

OSImage *osimage_create_from_pixels(const uint32_t width, const uint32_t height, const pixformat_t format, const byte_t *pixel_data)
{
    OSImage *image = i_osimage(width, height, 1);
    byte_t *rgba = cast(bmem_malloc(width * height * 4), byte_t);
    uint32_t i, n = width * height;
    switch (format)
    {
    case ekRGBA32:
        memcpy(rgba, pixel_data, n * 4);
        break;
    case ekRGB24:
        for (i = 0; i < n; ++i)
        {
            rgba[i * 4] = pixel_data[i * 3];
            rgba[i * 4 + 1] = pixel_data[i * 3 + 1];
            rgba[i * 4 + 2] = pixel_data[i * 3 + 2];
            rgba[i * 4 + 3] = 255;
        }
        break;
    case ekGRAY8:
        for (i = 0; i < n; ++i)
        {
            rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = pixel_data[i];
            rgba[i * 4 + 3] = 255;
        }
        break;
    case ekINDEX1:
    case ekINDEX2:
    case ekINDEX4:
    case ekINDEX8:
    case ekFIMAGE:
    default:
        cassert_default(format);
    }
    image->frames[0] = i_surface_rgba(rgba, width, height);
    bmem_free(rgba);
    return image;
}

/*---------------------------------------------------------------------------*/

OSImage *osimage_create_from_data(const byte_t *data, const uint32_t size)
{
    int w = 0, h = 0, n = 0;
    cassert_no_null(data);
    cassert(size > 0);
    if (size >= 6 && (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0) && _imgutil_num_frames(data, size) > 1)
    {
        int *delays = NULL, z = 0;
        stbi_uc *frames = stbi_load_gif_from_memory(cast_const(data, stbi_uc), (int)size, &delays, &w, &h, &z, &n, 4);
        if (frames != NULL && z > 0)
        {
            OSImage *image = i_osimage((uint32_t)w, (uint32_t)h, (uint32_t)z);
            int i;
            for (i = 0; i < z; ++i)
            {
                image->frames[i] = i_surface_rgba(frames + (size_t)i * (size_t)w * (size_t)h * 4, (uint32_t)w, (uint32_t)h);
                image->delays[i] = delays != NULL ? .001f * (real32_t)delays[i] : .1f;
            }
            stbi_image_free(frames);
            STBI_FREE(delays);
            return image;
        }
    }
    {
        stbi_uc *rgba = stbi_load_from_memory(cast_const(data, stbi_uc), (int)size, &w, &h, &n, 4);
        if (rgba != NULL)
        {
            OSImage *image = i_osimage((uint32_t)w, (uint32_t)h, 1);
            image->frames[0] = i_surface_rgba(rgba, (uint32_t)w, (uint32_t)h);
            stbi_image_free(rgba);
            return image;
        }
    }
    /* not an image stb_image reads: an empty one, as a broken one would draw */
    {
        OSImage *image = i_osimage(1, 1, 1);
        image->frames[0] = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
        return image;
    }
}

/*---------------------------------------------------------------------------*/

OSImage *osimage_create_from_type(const char_t *file_type)
{
    unref(file_type);
    cassert(FALSE);
    return NULL;
}

/*---------------------------------------------------------------------------*/

static cairo_surface_t *i_scaled(cairo_surface_t *src, const uint32_t w0, const uint32_t h0, const uint32_t w, const uint32_t h)
{
    cairo_surface_t *dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, (int)w, (int)h);
    cairo_t *cr = cairo_create(dst);
    cairo_scale(cr, (double)w / (double)w0, (double)h / (double)h0);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

/*---------------------------------------------------------------------------*/

OSImage *osimage_create_scaled(const OSImage *image, const uint32_t new_width, const uint32_t new_height)
{
    OSImage *scaled = NULL;
    uint32_t i;
    cassert_no_null(image);
    scaled = i_osimage(new_width, new_height, image->num_frames);
    scaled->num_loops = image->num_loops;
    for (i = 0; i < image->num_frames; ++i)
    {
        scaled->frames[i] = i_scaled(image->frames[i], image->width, image->height, new_width, new_height);
        scaled->delays[i] = image->delays[i];
    }
    return scaled;
}

/*---------------------------------------------------------------------------*/

OSImage *osimage_from_context(DCtx **ctx)
{
    OSImage *image = NULL;
    uint32_t w, h;
    byte_t *rgba = NULL;
    cassert_no_null(ctx);
    cassert_no_null(*ctx);
    rgba = i_rgba((*ctx)->surface, &w, &h);
    if ((*ctx)->format == ekGRAY8)
    {
        uint32_t i;
        for (i = 0; i < w * h; ++i)
        {
            byte_t *p = rgba + i * 4;
            byte_t gray = (byte_t)((77 * p[0] + 148 * p[1] + 30 * p[2]) / 255);
            p[0] = p[1] = p[2] = gray;
        }
    }
    image = i_osimage(w, h, 1);
    image->frames[0] = i_surface_rgba(rgba, w, h);
    bmem_free(rgba);
    dctx_destroy(ctx);
    return image;
}

/*---------------------------------------------------------------------------*/

void osimage_destroy(OSImage **image)
{
    uint32_t i;
    cassert_no_null(image);
    cassert_no_null(*image);
    for (i = 0; i < (*image)->num_frames; ++i)
    {
        if ((*image)->frames[i] != NULL)
            cairo_surface_destroy((*image)->frames[i]);
    }
    heap_delete_n(&(*image)->frames, (*image)->num_frames, cairo_surface_t *);
    heap_delete_n(&(*image)->delays, (*image)->num_frames, real32_t);
    heap_delete(image, OSImage);
}

/*---------------------------------------------------------------------------*/

void osimage_info(const OSImage *image, uint32_t *width, uint32_t *height, pixformat_t *format, Pixbuf **pixels)
{
    cassert_no_null(image);
    ptr_assign(width, image->width);
    ptr_assign(height, image->height);
    if (format != NULL || pixels != NULL)
    {
        uint32_t w, h, i, n;
        byte_t *rgba = i_rgba(image->frames[0], &w, &h);
        bool_t alpha = FALSE, gray = TRUE;
        pixformat_t lformat;
        n = w * h;
        for (i = 0; i < n; ++i)
        {
            const byte_t *p = rgba + i * 4;
            if (p[3] != 255)
                alpha = TRUE;
            if (p[0] != p[1] || p[0] != p[2])
                gray = FALSE;
        }
        lformat = alpha ? ekRGBA32 : gray ? ekGRAY8 : ekRGB24;
        ptr_assign(format, lformat);
        if (pixels != NULL)
        {
            Pixbuf *pb = pixbuf_create(w, h, lformat);
            byte_t *d = pixbuf_data(pb);
            for (i = 0; i < n; ++i)
            {
                const byte_t *p = rgba + i * 4;
                if (lformat == ekRGBA32)
                {
                    memcpy(d, p, 4);
                    d += 4;
                }
                else if (lformat == ekRGB24)
                {
                    memcpy(d, p, 3);
                    d += 3;
                }
                else
                {
                    *d++ = p[0];
                }
            }
            *pixels = pb;
        }
        bmem_free(rgba);
    }
}

/*---------------------------------------------------------------------------*/

bool_t osimage_available_codec(const OSImage *image, const codec_t codec)
{
    unref(image);
    return (bool_t)(codec == ekJPG || codec == ekPNG || codec == ekBMP);
}

/*---------------------------------------------------------------------------*/

static void i_write(void *context, void *data, int size)
{
    stm_write(cast(context, Stream), cast_const(data, byte_t), (uint32_t)size);
}

/*---------------------------------------------------------------------------*/

void osimage_write(const OSImage *image, const codec_t codec, Stream *stm)
{
    uint32_t w, h;
    byte_t *rgba = NULL;
    cassert_no_null(image);
    rgba = i_rgba(image->frames[0], &w, &h);
    switch (codec)
    {
    case ekPNG:
        stbi_write_png_to_func(i_write, stm, (int)w, (int)h, 4, rgba, (int)w * 4);
        break;
    case ekJPG:
        stbi_write_jpg_to_func(i_write, stm, (int)w, (int)h, 4, rgba, 90);
        break;
    case ekBMP:
        stbi_write_bmp_to_func(i_write, stm, (int)w, (int)h, 4, rgba);
        break;
    case ekGIF:
    default:
        cassert_default(codec);
    }
    bmem_free(rgba);
}

/*---------------------------------------------------------------------------*/

void osimage_frames(const OSImage *image, uint32_t *num_frames, uint32_t *num_loops)
{
    cassert_no_null(image);
    ptr_assign(num_frames, image->num_frames);
    ptr_assign(num_loops, image->num_loops);
}

/*---------------------------------------------------------------------------*/

void osimage_frame(const OSImage *image, const uint32_t frame_index, real32_t *frame_length)
{
    cassert_no_null(image);
    cassert_no_null(frame_length);
    cassert(frame_index < image->num_frames);
    *frame_length = image->delays[frame_index];
}

/*---------------------------------------------------------------------------*/

const void *osimage_native(const OSImage *image)
{
    return cast_const(_osimage_surface(image, 0), void);
}

/*---------------------------------------------------------------------------*/

cairo_surface_t *_osimage_surface(const OSImage *image, const uint32_t frame_index)
{
    cassert_no_null(image);
    return image->frames[frame_index < image->num_frames ? frame_index : 0];
}
