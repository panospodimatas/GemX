/*
 * NAppGUI's osgui on OpenTOS (G13, design.md D57, D64): the AES's objects
 * and NAPPAES.SLB's widgets as NAppGUI's controls.
 * OpenTOS port, MIT (as NAppGUI's).
 *
 * File: osgui_opentos.ixx
 *
 * A control is a record of its own (OSControl, first in each kind's): its
 * frame in its parent's coordinates, its parent (a panel, or the window
 * for a window's panel), visible and enabled, and the AES objects it is
 * drawn with -- a small tree of its own, its root placed on the screen
 * each time it is drawn or worked -- and its kind's behaviour (OSCtrlVt):
 * how it draws, what a press of the mouse button over it does, what a key
 * does while it has the focus.  A window is an AES window whose panels
 * hold the controls; osgui_opentos.c's loop takes evnt_multi's events to
 * the window and the control they are for.  Text is the AES's (D53):
 * measured with the VDI in the AES's font.
 */

#ifndef __OSGUI_OPENTOS_IXX__
#define __OSGUI_OPENTOS_IXX__

#include "../osgui.ixx"
#include <aes.h>
#include <vdi.h>
#include <nappaes.h>

#if !defined(__OPENTOS__) && !defined(__GEMX__)
#error This file is only for OpenTOS and Gem-X
#endif

typedef struct _osctrl_vt_t OSCtrlVt;

/* how the mouse is over a view: osview's OnEnter, OnMoved, OnExit */
typedef enum _osmouse_t
{
    ekOSMOUSE_ENTER,
    ekOSMOUSE_MOVE,
    ekOSMOUSE_EXIT
} osmouse_t;

struct _osctrl_vt_t
{
    /* drawn at its place on the screen, clipped to clip (the window's
     * rectangles, its parents'), the screen held */
    void (*draw)(OSControl *control, const GRECT *clip);
    /* the left button pressed over it, at ev->mx, ev->my (the screen's) ->
     * TRUE taken; the button may be followed (graf_mkstate) until let go */
    bool_t (*press)(OSControl *control, const EVNT *ev);
    /* a key while it has the focus -> TRUE taken */
    bool_t (*key)(OSControl *control, const EVNT *ev);
    /* the focus had (TRUE) or lost */
    void (*focus)(OSControl *control, const bool_t focused);
    /* the mouse over it, no button held (views) */
    void (*mouse)(OSControl *control, const int16_t x, const int16_t y, const osmouse_t how);
    /* the wheel over it: delta < 0 up */
    bool_t (*wheel)(OSControl *control, const int16_t x, const int16_t y, const int16_t delta);
    /* its place on the screen or its size changed (its objects moved) */
    void (*placed)(OSControl *control);
};

struct _oscontrol_t
{
    gui_type_t type;
    const OSCtrlVt *vt;
    OSControl *parent;
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    bool_t visible;
    bool_t enabled;
    bool_t can_focus;
    OBJECT *tree;
};

/* the controls' objects, the window's work area, the screen */
#define OSG_MAX_OBJS 8

#endif
