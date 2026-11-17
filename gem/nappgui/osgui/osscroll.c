/*
 * NAppGUI's osgui on OpenTOS (G13, design.md D64): scroll bars.
 * OpenTOS port, MIT (as NAppGUI's).
 *
 * File: osscroll.c
 *
 * A scroll bar is no AES object of its own: a record of its place in its
 * control (a scrolled panel or view), where NAppGUI's portable OSScrolls
 * puts it, and of its position, its range and its page, drawn in GEM's
 * way -- a box with an arrow at each end, the track between them grey,
 * the knob white, as long in the track as the page is in the range --
 * and worked by the left button: an arrow steps (and steps again while
 * it is held), the track pages towards the mouse, the knob is dragged.
 * What it does goes to the control's OSScrolls (_osscrolls_event), which
 * moves the control's content and asks it to be drawn again.
 */

#include "osscroll_opentos.inl"
#include "oscontrol_opentos.inl"
#include "osgui_opentos.inl"
#include "osglobals_opentos.inl"
#include "ospanel_opentos.inl"
#include "oswindow_opentos.inl"
#include "../osscroll.inl"
#include "../osscrolls.inl"
#include "../oscontrol.inl"
#include <draw2d/color.h>
#include <core/heap.h>
#include <sewer/cassert.h>

struct _osscroll_t
{
    OSControl *control;
    gui_orient_t orient;
    uint32_t pos;
    uint32_t max;
    uint32_t page;
    uint32_t trackpos;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    bool_t visible;
    int32_t pressed;
    OSWindow *window;               /* its window, when the bar is the window's slider (D84) */
};

typedef struct _knobdrag_t KnobDrag;

struct _knobdrag_t
{
    OSScroll *scroll;
    OSScrolls *scrolls;
    int32_t offset;
    int32_t track_start;
    int32_t track_len;
    int32_t knob_len;
};

/* a bar's thickness and its knob's least length, in pixels */
static const int32_t i_BAR_SIZE = 16;
static const int32_t i_MIN_KNOB = 12;

/* the bar's parts */
#define PART_NONE 0
#define PART_DEC 1
#define PART_INC 2
#define PART_PAGE_DEC 3
#define PART_PAGE_INC 4
#define PART_KNOB 5

/* auto-repeat of an arrow or the track held: first, then each, in ms */
#define REPEAT_FIRST 300
#define REPEAT_NEXT 50

/*---------------------------------------------------------------------------*/

static OSScroll *i_create(OSControl *control, const gui_orient_t orient)
{
    OSScroll *scroll = heap_new0(OSScroll);
    cassert_no_null(control);
    scroll->control = control;
    scroll->orient = orient;
    scroll->visible = FALSE;
    scroll->pressed = PART_NONE;
    return scroll;
}

/*---------------------------------------------------------------------------*/

OSScroll *_osscroll_horizontal(OSControl *control)
{
    return i_create(control, ekGUI_HORIZONTAL);
}

/*---------------------------------------------------------------------------*/

OSScroll *_osscroll_vertical(OSControl *control)
{
    return i_create(control, ekGUI_VERTICAL);
}

/*---------------------------------------------------------------------------*/

void _osscroll_destroy(OSScroll **scroll, OSControl *control)
{
    cassert_no_null(scroll);
    cassert_no_null(*scroll);
    cassert((*scroll)->control == control);
    unref(control);
    heap_delete(scroll, OSScroll);
}

/*---------------------------------------------------------------------------*/

uint32_t _osscroll_pos(const OSScroll *scroll)
{
    cassert_no_null(scroll);
    return scroll->pos;
}

/*---------------------------------------------------------------------------*/

uint32_t _osscroll_trackpos(const OSScroll *scroll)
{
    cassert_no_null(scroll);
    return scroll->trackpos;
}

/*---------------------------------------------------------------------------*/

/* OSScrolls asks it of a bar that may not be (ospanel_scroller_size) */
uint32_t _osscroll_bar_width(const OSScroll *scroll)
{
    return scroll != NULL && scroll->window != NULL ? 0 : (uint32_t)i_BAR_SIZE;
}

/*---------------------------------------------------------------------------*/

uint32_t _osscroll_bar_height(const OSScroll *scroll)
{
    return scroll != NULL && scroll->window != NULL ? 0 : (uint32_t)i_BAR_SIZE;
}

/*---------------------------------------------------------------------------*/

static void i_slider(const OSScroll *scroll, const bool_t needed)
{
    if (scroll->window != NULL)
        _oswindow_slider_set(scroll->window, scroll->orient, scroll->pos, scroll->max, scroll->page, needed);
}

/*---------------------------------------------------------------------------*/

void _osscroll_set_pos(OSScroll *scroll, const uint32_t pos)
{
    cassert_no_null(scroll);
    scroll->pos = pos;
    scroll->trackpos = pos;
    i_slider(scroll, scroll->visible);
}

/*---------------------------------------------------------------------------*/

void _osscroll_visible(OSScroll *scroll, const bool_t visible)
{
    cassert_no_null(scroll);
    scroll->visible = visible;
    i_slider(scroll, visible);
}

/*---------------------------------------------------------------------------*/

void _osscroll_config(OSScroll *scroll, const uint32_t pos, const uint32_t max, const uint32_t page)
{
    cassert_no_null(scroll);
    scroll->pos = pos;
    scroll->trackpos = pos;
    scroll->max = max;
    scroll->page = page;
    i_slider(scroll, TRUE);
}

/*---------------------------------------------------------------------------*/

void _osscroll_frame(OSScroll *scroll, const uint32_t x, const uint32_t y, const uint32_t width, const uint32_t height)
{
    cassert_no_null(scroll);
    scroll->x = (int32_t)x;
    scroll->y = (int32_t)y;
    scroll->width = (int32_t)width;
    scroll->height = (int32_t)height;
}

/*---------------------------------------------------------------------------*/

void _osscroll_control_scroll(OSControl *control, const int32_t incr_x, const int32_t incr_y)
{
    cassert_no_null(control);
    unref(incr_x);
    unref(incr_y);
    /* the panel's children moved with its scroll (their objects placed) */
    if (control->type == ekGUI_TYPE_PANEL)
        _ospanel_placed((OSPanel *)control);
    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

/* its rectangle on the screen */
static void i_rect(const OSScroll *scroll, GRECT *r)
{
    int16_t cx, cy;
    _oscontrol_screen(scroll->control, &cx, &cy);
    r->g_x = (short)(cx + scroll->x);
    r->g_y = (short)(cy + scroll->y);
    r->g_w = (short)scroll->width;
    r->g_h = (short)scroll->height;
}

/*---------------------------------------------------------------------------*/

/* a rectangle of the bar, from along (its axis) and across */
static void i_part(const OSScroll *scroll, const GRECT *r, const int32_t start, const int32_t len, GRECT *part)
{
    if (scroll->orient == ekGUI_HORIZONTAL)
    {
        part->g_x = (short)(r->g_x + start);
        part->g_y = r->g_y;
        part->g_w = (short)len;
        part->g_h = r->g_h;
    }
    else
    {
        part->g_x = r->g_x;
        part->g_y = (short)(r->g_y + start);
        part->g_w = r->g_w;
        part->g_h = (short)len;
    }
}

/*---------------------------------------------------------------------------*/

/* the bar's arrows, its track and the knob in it (the screen's): NappAES's geometry */
static void i_parts(const OSScroll *scroll, GRECT *dec, GRECT *track, GRECT *knob, GRECT *inc)
{
    GRECT r;
    short parts[4][2];
    i_rect(scroll, &r);
    nae_scrollbar_parts(r.g_w, r.g_h, scroll->orient == ekGUI_VERTICAL ? 1 : 0, scroll->trackpos, scroll->max, scroll->page, parts);
    if (dec != NULL)
        i_part(scroll, &r, parts[0][0], parts[0][1], dec);
    if (track != NULL)
        i_part(scroll, &r, parts[1][0], parts[1][1], track);
    if (knob != NULL)
        i_part(scroll, &r, parts[2][0], parts[2][1], knob);
    if (inc != NULL)
        i_part(scroll, &r, parts[3][0], parts[3][1], inc);
}

/*---------------------------------------------------------------------------*/

/*---------------------------------------------------------------------------*/

bool_t _osscroll_shown(const OSScroll *scroll)
{
    cassert_no_null(scroll);
    if (scroll->window != NULL)
        return FALSE;                   /* the window's own slider shows it */
    return (bool_t)(scroll->visible == TRUE && scroll->width > 0 && scroll->height > 0);
}

/*---------------------------------------------------------------------------*/

void _osscroll_window(OSScroll *scroll, OSWindow *window)
{
    cassert_no_null(scroll);
    scroll->window = window;
}

/*---------------------------------------------------------------------------*/

void _osscroll_track(OSScroll *scroll, const uint32_t pos)
{
    cassert_no_null(scroll);
    scroll->trackpos = pos;
}

/*---------------------------------------------------------------------------*/

uint32_t _osscroll_max(const OSScroll *scroll)
{
    cassert_no_null(scroll);
    return scroll->max;
}

/*---------------------------------------------------------------------------*/

uint32_t _osscroll_page(const OSScroll *scroll)
{
    cassert_no_null(scroll);
    return scroll->page;
}

/*---------------------------------------------------------------------------*/

void _osscroll_draw(OSScroll *scroll, const GRECT *clip)
{
    GRECT r, c;
    short cl[4];
    cassert_no_null(scroll);
    cassert_no_null(clip);
    if (_osscroll_shown(scroll) == FALSE)
        return;
    i_rect(scroll, &r);
    if (_oscontrol_intersect(&r, clip, &c) == FALSE)
        return;
    cl[0] = c.g_x;
    cl[1] = c.g_y;
    cl[2] = (short)(c.g_x + c.g_w - 1);
    cl[3] = (short)(c.g_y + c.g_h - 1);
    /* NappAES draws it, in the theme's look (D84) */
    nae_scrollbar_draw(r.g_x, r.g_y, r.g_w, r.g_h, scroll->orient == ekGUI_VERTICAL ? 1 : 0, scroll->trackpos, scroll->max, scroll->page,
                       scroll->pressed == PART_DEC ? 1 : (scroll->pressed == PART_INC ? 2 : 0), cl);
}

/*---------------------------------------------------------------------------*/

bool_t _osscroll_hit(const OSScroll *scroll, const int16_t x, const int16_t y)
{
    GRECT r;
    cassert_no_null(scroll);
    if (_osscroll_shown(scroll) == FALSE)
        return FALSE;
    i_rect(scroll, &r);
    return _oscontrol_inside(&r, x, y);
}

/*---------------------------------------------------------------------------*/

/* the part of the bar at x, y */
static int32_t i_part_at(const OSScroll *scroll, const int16_t x, const int16_t y)
{
    GRECT dec, track, knob, inc;
    i_parts(scroll, &dec, &track, &knob, &inc);
    if (_oscontrol_inside(&dec, x, y) == TRUE)
        return PART_DEC;
    if (_oscontrol_inside(&inc, x, y) == TRUE)
        return PART_INC;
    if (_oscontrol_inside(&knob, x, y) == TRUE)
        return PART_KNOB;
    if (_oscontrol_inside(&track, x, y) == TRUE)
    {
        if (scroll->orient == ekGUI_HORIZONTAL)
            return x < knob.g_x ? PART_PAGE_DEC : PART_PAGE_INC;
        else
            return y < knob.g_y ? PART_PAGE_DEC : PART_PAGE_INC;
    }
    return PART_NONE;
}

/*---------------------------------------------------------------------------*/

/* the bar alone drawn again (an arrow pressed or let go) */
static void i_redraw_bar(OSScroll *scroll)
{
    OSWindow *window = _oscontrol_window(scroll->control);
    if (window != NULL && _oscontrol_shown(scroll->control) == TRUE)
    {
        GRECT r;
        i_rect(scroll, &r);
        _oswindow_redraw_rect(window, &r);
    }
}

/*---------------------------------------------------------------------------*/

/* the event while the part is pressed: at once, then again and again
 * while the button is held and the mouse is still over that part */
static void i_repeat(OSScroll *scroll, OSScrolls *scrolls, const int32_t part, const gui_scroll_t event)
{
    uint32_t wait = REPEAT_FIRST;
    bool_t arrow = (bool_t)(part == PART_DEC || part == PART_INC);
    if (arrow == TRUE)
    {
        scroll->pressed = part;
        i_redraw_bar(scroll);
    }

    _osscrolls_event(scrolls, scroll->orient, event, TRUE);
    wind_update(BEG_MCTRL);
    for (;;)
    {
        short mx, my, mb, ks;
        uint32_t waited = 0;
        bool_t held = TRUE;
        while (waited < wait)
        {
            graf_mkstate(&mx, &my, &mb, &ks);
            if ((mb & 1) == 0)
            {
                held = FALSE;
                break;
            }
            evnt_timer(10);
            waited += 10;
        }

        if (held == FALSE)
            break;

        graf_mkstate(&mx, &my, &mb, &ks);
        if ((mb & 1) == 0)
            break;

        if (i_part_at(scroll, mx, my) == part)
            _osscrolls_event(scrolls, scroll->orient, event, TRUE);
        wait = REPEAT_NEXT;
    }
    wind_update(END_MCTRL);

    if (arrow == TRUE)
    {
        scroll->pressed = PART_NONE;
        i_redraw_bar(scroll);
    }
}

/*---------------------------------------------------------------------------*/

static bool_t i_knob_drag(void *data, const int16_t x, const int16_t y)
{
    KnobDrag *drag = (KnobDrag *)data;
    OSScroll *scroll = drag->scroll;
    int32_t along = scroll->orient == ekGUI_HORIZONTAL ? x : y;
    int32_t free_len = drag->track_len - drag->knob_len;
    int32_t kstart = along - drag->offset - drag->track_start;
    uint32_t range = scroll->max > scroll->page ? scroll->max - scroll->page : 0;
    uint32_t tp = 0;
    if (kstart < 0)
        kstart = 0;
    if (kstart > free_len)
        kstart = free_len;
    if (free_len > 0)
        tp = (uint32_t)(((uint64_t)range * (uint32_t)kstart) / (uint32_t)free_len);
    if (tp != scroll->pos)
    {
        scroll->trackpos = tp;
        if (_osscrolls_event(drag->scrolls, scroll->orient, ekGUI_SCROLL_THUMB, TRUE) == FALSE)
            scroll->trackpos = scroll->pos;
    }
    return TRUE;
}

/*---------------------------------------------------------------------------*/

void _osscroll_press(OSScroll *scroll, OSScrolls *scrolls, const EVNT *ev)
{
    int32_t part;
    cassert_no_null(scroll);
    cassert_no_null(scrolls);
    cassert_no_null(ev);
    if (_osscroll_shown(scroll) == FALSE)
        return;

    part = i_part_at(scroll, ev->mx, ev->my);
    switch (part)
    {
    case PART_DEC:
        i_repeat(scroll, scrolls, part, ekGUI_SCROLL_STEP_LEFT);
        break;

    case PART_INC:
        i_repeat(scroll, scrolls, part, ekGUI_SCROLL_STEP_RIGHT);
        break;

    case PART_PAGE_DEC:
        i_repeat(scroll, scrolls, part, ekGUI_SCROLL_PAGE_LEFT);
        break;

    case PART_PAGE_INC:
        i_repeat(scroll, scrolls, part, ekGUI_SCROLL_PAGE_RIGHT);
        break;

    case PART_KNOB:
    {
        GRECT track, knob;
        KnobDrag drag;
        i_parts(scroll, NULL, &track, &knob, NULL);
        drag.scroll = scroll;
        drag.scrolls = scrolls;
        if (scroll->orient == ekGUI_HORIZONTAL)
        {
            drag.offset = ev->mx - knob.g_x;
            drag.track_start = track.g_x;
            drag.track_len = track.g_w;
            drag.knob_len = knob.g_w;
        }
        else
        {
            drag.offset = ev->my - knob.g_y;
            drag.track_start = track.g_y;
            drag.track_len = track.g_h;
            drag.knob_len = knob.g_h;
        }
        scroll->trackpos = scroll->pos;
        _osgui_track(i_knob_drag, &drag);
        scroll->trackpos = scroll->pos;
        break;
    }

    default:
        break;
    }
}
