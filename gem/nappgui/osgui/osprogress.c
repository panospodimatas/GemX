/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): progress bars.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osprogress.c
 *
 * NappAES's progress bar (ot_progress_*) on the only object of the control's
 * tree, made a G_BOX and then the widget: drawn by objc_draw where the
 * control is, its position 0..1 or, below 0, none (a busy bar: a block
 * that moves a step each time it is drawn).  The busy bars are drawn
 * again every few hundredths of a second from the loop's idle round
 * (osglobals_OnIdle), as GTK's pulse timer.  It takes no presses, no
 * keys, no focus.
 */

#include "osgui_gemx.inl"
#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "../osprogress.h"
#include "../osprogress.inl"
#include "../osglobals.h"
#include "../osgui.inl"
#include <core/arrpt.h>
#include <core/event.h>
#include <core/heap.h>
#include <osbs/btime.h>
#include <sewer/cassert.h>

struct _osprogress_t
{
    OSControl control;
    uint32_t flags;
    bool_t busy;
};

DeclPt(OSProgress);

/* the busy bars, drawn again from the idle round every i_PULSE_US */
static ArrPt(OSProgress) *i_BUSY = NULL;
static bool_t i_PUMP = FALSE;
static uint64_t i_LAST = 0;
static const uint64_t i_PULSE_US = 60000;

/*---------------------------------------------------------------------------*/

static void i_OnPulse(void *unused, Event *e)
{
    unref(unused);
    unref(e);
    i_PUMP = FALSE;
    if (i_BUSY != NULL && arrpt_size(i_BUSY, OSProgress) > 0)
    {
        uint64_t now = btime_now();
        if (now - i_LAST >= i_PULSE_US)
        {
            i_LAST = now;
            arrpt_foreach(progress, i_BUSY, OSProgress)
                _oscontrol_redraw(&progress->control);
            arrpt_end()
        }

        /* the next round's */
        i_PUMP = TRUE;
        osglobals_OnIdle(NULL, listener_imp(NULL, i_OnPulse));
    }
}

/*---------------------------------------------------------------------------*/

static void i_busy(OSProgress *progress, const bool_t busy)
{
    cassert_no_null(progress);
    if (progress->busy != busy)
    {
        progress->busy = busy;
        if (busy == TRUE)
        {
            if (i_BUSY == NULL)
                i_BUSY = arrpt_create(OSProgress);
            arrpt_append(i_BUSY, progress, OSProgress);
            if (i_PUMP == FALSE)
            {
                i_PUMP = TRUE;
                osglobals_OnIdle(NULL, listener_imp(NULL, i_OnPulse));
            }
        }
        else
        {
            uint32_t pos = arrpt_find(i_BUSY, progress, OSProgress);
            cassert(pos != UINT32_MAX);
            arrpt_delete(i_BUSY, pos, NULL, OSProgress);
            /* a listener still waiting finds none and asks for no more */
            if (arrpt_size(i_BUSY, OSProgress) == 0)
                arrpt_destroy(&i_BUSY, NULL, OSProgress);
        }
    }
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {_oscontrol_draw_tree, NULL, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSProgress *osprogress_create(const uint32_t flags)
{
    OSProgress *progress = heap_new0(OSProgress);
    _oscontrol_init(&progress->control, ekGUI_TYPE_PROGRESS, &i_VT, 1);
    progress->flags = flags;
    progress->busy = FALSE;
    progress->control.tree[0].ob_type = G_BOX;
    progress->control.tree[0].ob_spec.index = 0x00001100L;
    nae_progress_create(progress->control.tree, 0, progress_get_type(flags) == ekPROGRESS_VERT ? NAE_VERTICAL : 0);
    return progress;
}

/*---------------------------------------------------------------------------*/

void osprogress_destroy(OSProgress **progress)
{
    cassert_no_null(progress);
    cassert_no_null(*progress);
    i_busy(*progress, FALSE);
    nae_destroy((*progress)->control.tree, 0);
    _oscontrol_destroy(&(*progress)->control);
    heap_delete(progress, OSProgress);
}

/*---------------------------------------------------------------------------*/

void osprogress_position(OSProgress *progress, const real32_t position)
{
    cassert_no_null(progress);
    if (position < 0)
    {
        nae_progress_position(progress->control.tree, 0, -1.f);
        i_busy(progress, TRUE);
    }
    else
    {
        nae_progress_position(progress->control.tree, 0, (float)position);
        i_busy(progress, FALSE);
    }
    _oscontrol_redraw(&progress->control);
}

/*---------------------------------------------------------------------------*/

real32_t osprogress_thickness(const OSProgress *progress, const gui_size_t size)
{
    cassert_no_null(progress);
    switch (size)
    {
    case ekGUI_SIZE_REGULAR:
    case ekGUI_SIZE_SMALL:
        return (real32_t)nae_progress_thickness(1);
    case ekGUI_SIZE_MINI:
        return (real32_t)nae_progress_thickness(0);
    default:
        cassert_default(size);
    }
    return (real32_t)nae_progress_thickness(1);
}

/*---------------------------------------------------------------------------*/

void osprogress_attach(OSProgress *progress, OSPanel *panel)
{
    cassert_no_null(progress);
    _oscontrol_attach(&progress->control, panel);
}

/*---------------------------------------------------------------------------*/

void osprogress_detach(OSProgress *progress, OSPanel *panel)
{
    cassert_no_null(progress);
    _oscontrol_detach(&progress->control, panel);
}

/*---------------------------------------------------------------------------*/

void osprogress_visible(OSProgress *progress, const bool_t visible)
{
    cassert_no_null(progress);
    _oscontrol_set_visible(&progress->control, visible);
}

/*---------------------------------------------------------------------------*/

void osprogress_enabled(OSProgress *progress, const bool_t enabled)
{
    cassert_no_null(progress);
    _oscontrol_set_enabled(&progress->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osprogress_size(const OSProgress *progress, real32_t *width, real32_t *height)
{
    cassert_no_null(progress);
    _oscontrol_get_size(&progress->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osprogress_origin(const OSProgress *progress, real32_t *x, real32_t *y)
{
    cassert_no_null(progress);
    _oscontrol_get_origin(&progress->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osprogress_frame(OSProgress *progress, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(progress);
    _oscontrol_set_frame(&progress->control, x, y, width, height);
}
