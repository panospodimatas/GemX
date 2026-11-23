/*
 * NAppGUI's osgui on GEM (G13, design.md D53, D57, D64).
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osgui_gemx.c
 *
 * The library's GEM: appl_init, a virtual workstation of the AES's screen
 * (its text in the AES's font, Noto Sans at 10 points, to measure what
 * the AES draws; a few pens of its own for NAppGUI's colours), the menu
 * bar, and the loop: evnt_multi's messages to the window they name, a
 * press of the left button to the window under it, a key to the topmost
 * of the library's windows, the mouse's moves (polled each round, the
 * AES has no event for them) to the view under it.
 */

#include "osgui_gemx.inl"
#include "oswindow_gemx.inl"
#include "osglobals_gemx.inl"
#include "oscontrol_gemx.inl"
#include "osmenu_gemx.inl"
#include "../osgui.h"
#include "../osgui.inl"
#include "../oswindow.inl"
#include <draw2d/dctxh.h>
#include <draw2d/font.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <look.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static short i_AP = -1;
static short i_VH = 0;
static short i_FONT_ID = 1;
static int16_t i_LINE_HEIGHT = 16;
static bool_t i_INITIALIZED = FALSE;
static bool_t i_QUIT = FALSE;
static FPtr_osgui_idle i_IDLE = NULL;
static void *i_IDLE_DATA = NULL;
static FPtr_osgui_lang i_LANG = NULL;
static void *i_LANG_DATA = NULL;
static int16_t i_MOUSE_X = -1;
static int16_t i_MOUSE_Y = -1;

/*---------------------------------------------------------------------------*/

static void i_text_font(void)
{
    short cw, ch, bw, bh, ha, va;
    vst_font(i_VH, i_FONT_ID);
    vst_point(i_VH, 10, &cw, &ch, &bw, &bh);
    vst_effects(i_VH, 0);
    vst_alignment(i_VH, 0, 5, &ha, &va);
}

/*---------------------------------------------------------------------------*/

void _osgui_start_imp(void)
{
    if (i_AP < 0)
    {
        short wc, hc, wb, hb, wi[11] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2}, wo[57];
        short n, k;
        i_AP = appl_init();
        i_VH = graf_handle(&wc, &hc, &wb, &hb);
        v_opnvwk(wi, &i_VH, wo);
        /* the AES's text: Noto Sans, not its bold (lib/aes/objc.c) */
        n = (short)(1 + vst_load_fonts(i_VH, 0));
        for (k = 2; k <= n; ++k)
        {
            char name[33] = "";
            short f = vqt_name(i_VH, k, name);
            if (strncmp(name, "Noto Sans", 9) == 0 && strstr(name, "Bold") == NULL)
            {
                i_FONT_ID = f;
                break;
            }
        }
        i_text_font();
        {
            short ext[8];
            vqt_extent(i_VH, (char *)"Ag", ext);
            i_LINE_HEIGHT = (int16_t)(ext[5] - ext[1]);
            if (i_LINE_HEIGHT <= 0)
                i_LINE_HEIGHT = hc;
        }
    }
}

/*---------------------------------------------------------------------------*/

void _osgui_finish_imp(void)
{
    _osglobals_finish();
    if (i_AP >= 0)
    {
        v_clsvwk(i_VH);
        appl_exit();
        i_AP = -1;
    }
}

/*---------------------------------------------------------------------------*/

void _osgui_attach_menubar(OSWindow *window, OSMenu *menu)
{
    _oswindow_set_menubar(window, menu);
}

/*---------------------------------------------------------------------------*/

void _osgui_detach_menubar(OSWindow *window, OSMenu *menu)
{
    _oswindow_unset_menubar(window, menu);
}

/*---------------------------------------------------------------------------*/

void _osgui_change_menubar(OSWindow *window, OSMenu *previous_menu, OSMenu *new_menu)
{
    _oswindow_unset_menubar(window, previous_menu);
    _oswindow_set_menubar(window, new_menu);
}

/*---------------------------------------------------------------------------*/

void _osgui_message_loop_imp(void)
{
    _osgui_reset_loop();
    while (_osgui_loop_quit() == FALSE)
        _osgui_dispatch(10);
}

/*---------------------------------------------------------------------------*/

bool_t _osgui_is_pre_initialized_imp(void)
{
    return i_INITIALIZED;
}

/*---------------------------------------------------------------------------*/

void _osgui_pre_initialize_imp(void)
{
    /* the system font: the AES's (D53), Noto Sans; 13 pixels, its 10 points */
    Font *font = font_create("Noto Sans", 13, 0);
    dctx_set_default_osfont(NULL, font_native(font));
    font_destroy(&font);
    _osglobals_init();
    i_INITIALIZED = TRUE;
}

/*---------------------------------------------------------------------------*/

short _osgui_vh(void)
{
    return i_VH;
}

/*---------------------------------------------------------------------------*/

void _osgui_text_extents(const char_t *text, int16_t *width, int16_t *height)
{
    char_t line[512];
    int16_t w = 0, h = 0;
    const char_t *s = text;
    cassert_no_null(text);
    i_text_font();
    for (;;)
    {
        const char_t *e = strchr(s, '\n');
        size_t n = e != NULL ? (size_t)(e - s) : strlen(s);
        short ext[8];
        if (n >= sizeof(line))
            n = sizeof(line) - 1;
        memcpy(line, s, n);
        line[n] = 0;
        vqt_extent(i_VH, line, ext);
        if (ext[2] - ext[0] > w)
            w = (int16_t)(ext[2] - ext[0]);
        h += i_LINE_HEIGHT;
        if (e == NULL)
            break;
        s = e + 1;
    }
    if (width != NULL)
        *width = w;
    if (height != NULL)
        *height = h;
}

/*---------------------------------------------------------------------------*/

int16_t _osgui_line_height(void)
{
    return i_LINE_HEIGHT;
}

/*---------------------------------------------------------------------------*/

/* NAppGUI's colour (0xAABBGGRR) as NVDI 5's: GemX sets a fill's, a line's or a text's colour in RGB itself
 * (vs?_fg_color, libvdi's vdix.c) -- the bare-metal edition retuned GEM's pens 240-242 for each, and rounded every channel to
 * the VDI's 0..1000 */
static COLOR_ENTRY i_rgb(const color_t color)
{
    COLOR_ENTRY ce;
    ce.rgb.reserved = 0;
    ce.rgb.red = (unsigned short)((color & 0xFF) * 257);
    ce.rgb.green = (unsigned short)(((color >> 8) & 0xFF) * 257);
    ce.rgb.blue = (unsigned short)(((color >> 16) & 0xFF) * 257);
    return ce;
}

/*---------------------------------------------------------------------------*/

static bool_t i_clip(const GRECT *clip)
{
    short pxy[4];
    if (clip == NULL)
    {
        vs_clip(i_VH, 0, pxy);
        return TRUE;
    }
    if (clip->g_w <= 0 || clip->g_h <= 0)
        return FALSE;
    pxy[0] = clip->g_x;
    pxy[1] = clip->g_y;
    pxy[2] = (short)(clip->g_x + clip->g_w - 1);
    pxy[3] = (short)(clip->g_y + clip->g_h - 1);
    vs_clip(i_VH, 1, pxy);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

void _osgui_fill(const GRECT *rect, const color_t color, const GRECT *clip)
{
    short pxy[4];
    COLOR_ENTRY ce = i_rgb(color);
    if ((color >> 24) == 0 || rect->g_w <= 0 || rect->g_h <= 0 || i_clip(clip) == FALSE)
        return;
    vswr_mode(i_VH, 1);
    vsf_interior(i_VH, 1);
    vsf_fg_color(i_VH, CSPACE_RGB, &ce);
    vsf_perimeter(i_VH, 0);
    pxy[0] = rect->g_x;
    pxy[1] = rect->g_y;
    pxy[2] = (short)(rect->g_x + rect->g_w - 1);
    pxy[3] = (short)(rect->g_y + rect->g_h - 1);
    vr_recfl(i_VH, pxy);
}

/*---------------------------------------------------------------------------*/

/* the pieces of r that s does not cover: up to four */
static uint32_t i_sub(const GRECT *r, const GRECT *s, GRECT *out)
{
    GRECT i;
    uint32_t n = 0;
    if (_oscontrol_intersect(r, s, &i) == FALSE)
    {
        out[0] = *r;
        return 1;
    }
    if (i.g_y > r->g_y)
        out[n++] = (GRECT){r->g_x, r->g_y, r->g_w, (short)(i.g_y - r->g_y)};
    if (i.g_y + i.g_h < r->g_y + r->g_h)
        out[n++] = (GRECT){r->g_x, (short)(i.g_y + i.g_h), r->g_w, (short)(r->g_y + r->g_h - i.g_y - i.g_h)};
    if (i.g_x > r->g_x)
        out[n++] = (GRECT){r->g_x, i.g_y, (short)(i.g_x - r->g_x), i.g_h};
    if (i.g_x + i.g_w < r->g_x + r->g_w)
        out[n++] = (GRECT){(short)(i.g_x + i.g_w), i.g_y, (short)(r->g_x + r->g_w - i.g_x - i.g_w), i.g_h};
    return n;
}

/*---------------------------------------------------------------------------*/

#define i_MAX_PIECES 64

void _osgui_fill_around(const GRECT *rect, const color_t color, const GRECT *holes, const uint32_t nholes)
{
    GRECT pieces[i_MAX_PIECES], next[i_MAX_PIECES];
    uint32_t n = 1, k, j;
    pieces[0] = *rect;
    for (k = 0; k < nholes && n > 0; ++k)
    {
        uint32_t m = 0;
        for (j = 0; j < n; ++j)
        {
            GRECT out[4];
            uint32_t p = i_sub(&pieces[j], &holes[k], out), q;
            for (q = 0; q < p; ++q)
            {
                if (m == i_MAX_PIECES)
                {
                    /* too many pieces: the whole filled, as before */
                    _osgui_fill(rect, color, rect);
                    return;
                }
                next[m++] = out[q];
            }
        }
        memcpy(pieces, next, m * sizeof(GRECT));
        n = m;
    }
    for (j = 0; j < n; ++j)
        _osgui_fill(&pieces[j], color, &pieces[j]);
}

/*---------------------------------------------------------------------------*/

void _osgui_frame(const GRECT *rect, const color_t color, const GRECT *clip)
{
    short pxy[10];
    COLOR_ENTRY ce = i_rgb(color);
    if ((color >> 24) == 0 || rect->g_w <= 0 || rect->g_h <= 0 || i_clip(clip) == FALSE)
        return;
    vswr_mode(i_VH, 1);
    vsl_fg_color(i_VH, CSPACE_RGB, &ce);
    vsl_width(i_VH, 1);
    vsl_type(i_VH, 1);
    pxy[0] = rect->g_x;
    pxy[1] = rect->g_y;
    pxy[2] = (short)(rect->g_x + rect->g_w - 1);
    pxy[3] = rect->g_y;
    pxy[4] = pxy[2];
    pxy[5] = (short)(rect->g_y + rect->g_h - 1);
    pxy[6] = rect->g_x;
    pxy[7] = pxy[5];
    pxy[8] = rect->g_x;
    pxy[9] = rect->g_y;
    v_pline(i_VH, 5, pxy);
}

/*---------------------------------------------------------------------------*/

void _osgui_text(const char_t *text, const int16_t x, const int16_t y, const color_t color, const GRECT *clip)
{
    COLOR_ENTRY ce = i_rgb(color);
    if (i_clip(clip) == FALSE)
        return;
    i_text_font();
    vswr_mode(i_VH, 2);
    vst_fg_color(i_VH, CSPACE_RGB, &ce);
    v_gtext(i_VH, x, y, (char *)text);
    vswr_mode(i_VH, 1);
}

/*---------------------------------------------------------------------------*/

void _osgui_blit(const uint32_t *pixels, const int32_t stride, const int16_t width, const int16_t height, const int16_t x, const int16_t y, const GRECT *clip)
{
    MFDB src, scr;
    GRECT r = {x, y, width, height}, c;
    short pxy[8];
    if (width <= 0 || height <= 0)
        return;
    if (clip != NULL)
    {
        if (_oscontrol_intersect(&r, clip, &c) == FALSE)
            return;
    }
    else
    {
        c = r;
    }
    memset(&src, 0, sizeof(src));
    memset(&scr, 0, sizeof(scr));
    src.fd_addr = cast(pixels, void);
    src.fd_w = (short)(stride / 4);
    src.fd_h = height;
    src.fd_wdwidth = (short)(stride / 64);
    src.fd_stand = 0;
    src.fd_nplanes = 32;
    pxy[0] = (short)(c.g_x - x);
    pxy[1] = (short)(c.g_y - y);
    pxy[2] = (short)(pxy[0] + c.g_w - 1);
    pxy[3] = (short)(pxy[1] + c.g_h - 1);
    pxy[4] = c.g_x;
    pxy[5] = c.g_y;
    pxy[6] = (short)(c.g_x + c.g_w - 1);
    pxy[7] = (short)(c.g_y + c.g_h - 1);
    i_clip(NULL);
    vro_cpyfm(i_VH, 3, pxy, &src, &scr);
}

/*---------------------------------------------------------------------------*/

/* GEM's scan codes (the PC's set 1) -> NAppGUI's keys */
static const vkey_t i_SCAN[0x60] = {
    /* 00 */ ekKEY_UNDEF, ekKEY_ESCAPE, ekKEY_1, ekKEY_2, ekKEY_3, ekKEY_4, ekKEY_5, ekKEY_6,
    /* 08 */ ekKEY_7, ekKEY_8, ekKEY_9, ekKEY_0, ekKEY_MINUS, ekKEY_PLUS, ekKEY_BACK, ekKEY_TAB,
    /* 10 */ ekKEY_Q, ekKEY_W, ekKEY_E, ekKEY_R, ekKEY_T, ekKEY_Y, ekKEY_U, ekKEY_I,
    /* 18 */ ekKEY_O, ekKEY_P, ekKEY_LCURLY, ekKEY_RCURLY, ekKEY_RETURN, ekKEY_LCTRL, ekKEY_A, ekKEY_S,
    /* 20 */ ekKEY_D, ekKEY_F, ekKEY_G, ekKEY_H, ekKEY_J, ekKEY_K, ekKEY_L, ekKEY_SEMICOLON,
    /* 28 */ ekKEY_QUEST, ekKEY_GRAVE, ekKEY_LSHIFT, ekKEY_BSLASH, ekKEY_Z, ekKEY_X, ekKEY_C, ekKEY_V,
    /* 30 */ ekKEY_B, ekKEY_N, ekKEY_M, ekKEY_COMMA, ekKEY_PERIOD, ekKEY_QUEST, ekKEY_RSHIFT, ekKEY_NUMMULT,
    /* 38 */ ekKEY_LALT, ekKEY_SPACE, ekKEY_CAPS, ekKEY_F1, ekKEY_F2, ekKEY_F3, ekKEY_F4, ekKEY_F5,
    /* 40 */ ekKEY_F6, ekKEY_F7, ekKEY_F8, ekKEY_F9, ekKEY_F10, ekKEY_NUMLOCK, ekKEY_UNDEF, ekKEY_HOME,
    /* 48 */ ekKEY_UP, ekKEY_PAGEUP, ekKEY_NUMMINUS, ekKEY_LEFT, ekKEY_NUM5, ekKEY_RIGHT, ekKEY_NUMADD, ekKEY_END,
    /* 50 */ ekKEY_DOWN, ekKEY_PAGEDOWN, ekKEY_INSERT, ekKEY_SUPR, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_GTLT, ekKEY_F11,
    /* 58 */ ekKEY_F12, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_UNDEF, ekKEY_UNDEF};

vkey_t _osgui_vkey(const int16_t key)
{
    uint32_t scan = ((uint16_t)key >> 8) & 0xFF;
    uint32_t c = (uint16_t)key & 0xFF;
    /* Bare-metal edition: a PC keyboard's End is the ST's Undo (bios/rpi64_usbad.c) */
    if (scan == 0x61)
        return ekKEY_END;
    /* the ST's own codes for keys with Control (gem/server/keyb.c, as TOS has them): the key itself, Control in the
     * modifiers -- Ctrl+Left 73h, Ctrl+Right 74h, Ctrl+End 75h, Ctrl+PgDn 76h, Ctrl+Home 77h, Ctrl+PgUp 84h */
    switch (scan)
    {
    case 0x73: return ekKEY_LEFT;
    case 0x74: return ekKEY_RIGHT;
    case 0x75: return ekKEY_END;
    case 0x76: return ekKEY_PAGEDOWN;
    case 0x77: return ekKEY_HOME;
    case 0x84: return ekKEY_PAGEUP;
    default: break;
    }
    if (scan < 0x60 && i_SCAN[scan] != ekKEY_UNDEF)
        return i_SCAN[scan];
    if (c >= 'a' && c <= 'z')
        c -= 32;
    if (c >= 'A' && c <= 'Z')
    {
        char_t s[2] = {(char_t)c, 0};
        return _osgui_vkey_from_text(s);
    }
    if (c >= '0' && c <= '9')
        return (vkey_t)(c == '0' ? ekKEY_0 : i_SCAN[c - '0' + 1]);
    if (c == 13)
        return ekKEY_RETURN;
    if (c == 27)
        return ekKEY_ESCAPE;
    if (c == 9)
        return ekKEY_TAB;
    if (c == 8)
        return ekKEY_BACK;
    if (c == 32)
        return ekKEY_SPACE;
    return ENUM_MAX(vkey_t);
}

/*---------------------------------------------------------------------------*/

uint32_t _osgui_modifiers(const int16_t kstate)
{
    uint32_t m = ekMKEY_NONE;
    if (kstate & 3)
        m |= ekMKEY_SHIFT;
    if (kstate & 4)
        m |= ekMKEY_CONTROL;
    if (kstate & 8)
        m |= ekMKEY_ALT;
    return m;
}

/*---------------------------------------------------------------------------*/

void _osgui_set_idle(FPtr_osgui_idle func, void *data)
{
    i_IDLE = func;
    i_IDLE_DATA = data;
}

/*---------------------------------------------------------------------------*/

short _osgui_ap_id(void)
{
    return i_AP;
}

/*---------------------------------------------------------------------------*/

void _osgui_set_lang(FPtr_osgui_lang func, void *data)
{
    i_LANG = func;
    i_LANG_DATA = data;
}

/*---------------------------------------------------------------------------*/

static OSWindow *i_target(const int16_t x, const int16_t y)
{
    short h = wind_find(x, y);
    OSWindow *window = h > 0 ? _oswindow_from_handle(h) : NULL;
    OSWindow *modal = _oswindow_modal();
    if (modal != NULL && window != modal)
        return NULL;
    return window;
}

/*---------------------------------------------------------------------------*/

#define i_DCLICK_MS 450

/* the clicks so far, as a double click counts them: the presses a short time and a few pixels apart */
static short i_clicks(const EVNT *ev)
{
    static long long last_ms = -100000;
    static int16_t last_x = -100, last_y = -100;
    static short count = 0;
    struct timespec ts;
    long long now;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    now = (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
    if (!(ev->mbutton & 1))
        return ev->mclicks > 0 ? ev->mclicks : 1;
    if (now - last_ms <= i_DCLICK_MS && ev->mx - last_x < 5 && last_x - ev->mx < 5 && ev->my - last_y < 5 && last_y - ev->my < 5)
        count += 1;
    else
        count = 1;
    last_ms = now;
    last_x = ev->mx;
    last_y = ev->my;
    return count;
}

/*---------------------------------------------------------------------------*/

/* osweb.c: NETSURF.SLB's timers and fetches, and the web views it asked to draw again */
void _osweb_run(void);

void _osgui_dispatch(const uint32_t ms)
{
    EVNT ev;
    short which;
    memset(&ev, 0, sizeof(ev));
    which = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ev.msg, (unsigned long)ms,
                       &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
    ev.mwhich = which;
    /* one click at a time: the AES would hold a click back, waiting for a second, and give two close
     * ones as one event; a double click is counted here (D84) */
    if (which & MU_BUTTON)
        ev.mclicks = i_clicks(&ev);

    if (which & MU_MESAG)
    {
        OSWindow *window = _oswindow_from_handle(ev.msg[3]);
        if (ev.msg[0] == MN_SELECTED)
            _osmenu_selected(NULL, ev.msg[3], ev.msg[4]);
        else if (ev.msg[0] == AP_LANG)
        {
            /* Bare-metal edition: the language chosen again in Settings (the AES has set LANG) */
            if (i_LANG != NULL)
                i_LANG(i_LANG_DATA);
            _oswindow_redraw_all();
        }
        else if (ev.msg[0] == AP_THEME)
        {
            /* GemX: the theme chosen again -- libaes has read it (its look, on the process's pens); every window
             * drawn again in it.  With NAPPGUI_TRACE, for a gate (tests/qemu/gem0m.py) */
            if (getenv("NAPPGUI_TRACE") != NULL)
            {
                printf("NAPPGUI: theme %s\n", look()->name);
                fflush(stdout);
            }
            _oswindow_redraw_all();
        }
        else if (window != NULL)
            _oswindow_message(window, ev.msg);
    }

    if (which & MU_KEYBD)
    {
        OSWindow *window = _oswindow_modal();
        if (window == NULL)
            window = _oswindow_top();
        if (window != NULL)
            _oswindow_key(window, &ev);
    }

    if (which & MU_BUTTON)
    {
        OSWindow *window = i_target(ev.mx, ev.my);
        if (window != NULL && (ev.mbutton & 1))
            _oswindow_press(window, &ev);
    }

    /* the mouse's moves: no event for them, so each round */
    {
        short mx, my, mb, ks;
        graf_mkstate(&mx, &my, &mb, &ks);
        if (mx != i_MOUSE_X || my != i_MOUSE_Y)
        {
            OSWindow *window = i_target(mx, my);
            i_MOUSE_X = mx;
            i_MOUSE_Y = my;
            if (window != NULL)
                _oswindow_mouse(window, mx, my);
        }
    }

    _osglobals_run_idle();
    _osweb_run();                       /* Bare-metal edition: the web views' engine, NETSURF.SLB (osweb.c) */
    if (i_IDLE != NULL)
        i_IDLE(i_IDLE_DATA);
}

/*---------------------------------------------------------------------------*/

void _osgui_track(FPtr_osgui_drag func, void *data)
{
    short mx, my, mb, ks, lx = -1, ly = -1;
    wind_update(BEG_MCTRL);
    for (;;)
    {
        graf_mkstate(&mx, &my, &mb, &ks);
        if ((mb & 1) == 0)
            break;
        if (mx != lx || my != ly)
        {
            lx = mx;
            ly = my;
            if (func(data, mx, my) == FALSE)
                break;
        }
        evnt_timer(10);
    }
    wind_update(END_MCTRL);
    i_MOUSE_X = -1;
}

/*---------------------------------------------------------------------------*/

void _osgui_quit_loop(void)
{
    i_QUIT = TRUE;
}

/*---------------------------------------------------------------------------*/

bool_t _osgui_loop_quit(void)
{
    return i_QUIT;
}

/*---------------------------------------------------------------------------*/

void _osgui_reset_loop(void)
{
    i_QUIT = FALSE;
}
