/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): menu items.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osmenuitem.c
 *
 * A menu item is a record of its own -- not a control: its text, key,
 * check mark, enabled and visible, the menu it is in and the submenu it
 * opens -- which osmenu.c makes AES objects of (a G_TITLE in the menu
 * bar, a G_STRING in a drop-down or a pop-up, a separator a disabled
 * line of dashes).  A change is told to its menu, which changes the menu
 * bar's tree if it is shown (menu_ienable, menu_icheck, or the tree made
 * again).  A choice is told as NAppGUI's OnClick, an EvMenu, as Windows'
 * WM_COMMAND is.  Images are kept by NAppGUI, not shown (GEM's menus
 * have text only).
 */

#include "osgui_gemx.inl"
#include "osmenu_gemx.inl"
#include "oscontrol_gemx.inl"
#include "../osmenuitem.h"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>

struct _osmenuitem_t
{
    uint32_t flags;
    char_t *text;
    vkey_t key;
    uint32_t modifiers;
    bool_t enabled;
    bool_t visible;
    gui_state_t state;
    OSMenu *menu;
    OSMenu *sub_menu;
    Listener *OnClick;
};

/* what osmenu.c is told of a change: what to do to a shown menu bar */
#define i_CHANGE_ENABLED 1
#define i_CHANGE_STATE 2
#define i_CHANGE_LAYOUT 3

/* osmenu.c's, for its items (osmenuitem.c <-> osmenu.c) */
void _osmenu_item_changed(OSMenu *menu, OSMenuItem *item, const uint32_t what);

void _osmenu_attach_to_item(OSMenu *menu, OSMenuItem *item);

void _osmenu_detach_from_item(OSMenu *menu, OSMenuItem *item);

/* this file's, for osmenu.c */
bool_t _osmenuitem_is_separator(const OSMenuItem *item);

const char_t *_osmenuitem_get_text(const OSMenuItem *item);

bool_t _osmenuitem_get_enabled(const OSMenuItem *item);

bool_t _osmenuitem_get_visible(const OSMenuItem *item);

gui_state_t _osmenuitem_get_state(const OSMenuItem *item);

void _osmenuitem_get_key(const OSMenuItem *item, vkey_t *key, uint32_t *modifiers);

OSMenu *_osmenuitem_get_submenu(const OSMenuItem *item);

OSMenu *_osmenuitem_get_menu(const OSMenuItem *item);

void _osmenuitem_set_menu(OSMenuItem *item, OSMenu *menu);

void _osmenuitem_click(OSMenuItem *item);

/*---------------------------------------------------------------------------*/

static void i_changed(OSMenuItem *item, const uint32_t what)
{
    cassert_no_null(item);
    if (item->menu != NULL)
        _osmenu_item_changed(item->menu, item, what);
}

/*---------------------------------------------------------------------------*/

OSMenuItem *osmenuitem_create(const uint32_t flags)
{
    OSMenuItem *item = heap_new0(OSMenuItem);
    cassert((menu_flag_t)flags == ekMENU_ITEM || (menu_flag_t)flags == ekMENU_SEPARATOR);
    item->flags = flags;
    item->text = _oscontrol_dup_str("");
    item->key = ENUM_MAX(vkey_t);
    item->modifiers = 0;
    item->enabled = TRUE;
    item->visible = TRUE;
    item->state = ekGUI_OFF;
    item->menu = NULL;
    item->sub_menu = NULL;
    return item;
}

/*---------------------------------------------------------------------------*/

void osmenuitem_destroy(OSMenuItem **item)
{
    cassert_no_null(item);
    cassert_no_null(*item);
    cassert((*item)->menu == NULL);
    cassert((*item)->sub_menu == NULL);
    listener_destroy(&(*item)->OnClick);
    _oscontrol_free_str(&(*item)->text);
    heap_delete(item, OSMenuItem);
}

/*---------------------------------------------------------------------------*/

void osmenuitem_OnClick(OSMenuItem *item, Listener *listener)
{
    cassert_no_null(item);
    listener_update(&item->OnClick, listener);
}

/*---------------------------------------------------------------------------*/

void osmenuitem_enabled(OSMenuItem *item, const bool_t enabled)
{
    cassert_no_null(item);
    if (item->enabled != enabled)
    {
        item->enabled = enabled;
        i_changed(item, i_CHANGE_ENABLED);
    }
}

/*---------------------------------------------------------------------------*/

void osmenuitem_visible(OSMenuItem *item, const bool_t visible)
{
    cassert_no_null(item);
    if (item->visible != visible)
    {
        item->visible = visible;
        i_changed(item, i_CHANGE_LAYOUT);
    }
}

/*---------------------------------------------------------------------------*/

void osmenuitem_text(OSMenuItem *item, const char_t *text)
{
    cassert_no_null(item);
    _oscontrol_free_str(&item->text);
    item->text = _oscontrol_dup_str(text);
    i_changed(item, i_CHANGE_LAYOUT);
}

/*---------------------------------------------------------------------------*/

void osmenuitem_image(OSMenuItem *item, const Image *image)
{
    /* GEM's menus: text only */
    unref(item);
    unref(image);
}

/*---------------------------------------------------------------------------*/

void osmenuitem_key(OSMenuItem *item, const vkey_t key, const uint32_t modifiers)
{
    cassert_no_null(item);
    if (item->key != key || item->modifiers != modifiers)
    {
        item->key = key;
        item->modifiers = modifiers;
        /* the key is written after the text */
        i_changed(item, i_CHANGE_LAYOUT);
    }
}

/*---------------------------------------------------------------------------*/

void osmenuitem_state(OSMenuItem *item, const gui_state_t state)
{
    cassert_no_null(item);
    cassert(state == ekGUI_OFF || state == ekGUI_ON || state == ekGUI_MIXED);
    if (item->state != state)
    {
        item->state = state;
        i_changed(item, i_CHANGE_STATE);
    }
}

/*---------------------------------------------------------------------------*/

void osmenuitem_submenu(OSMenuItem *item, OSMenu *menu)
{
    cassert_no_null(item);
    cassert(item->sub_menu == NULL);
    item->sub_menu = menu;
    _osmenu_attach_to_item(menu, item);
    i_changed(item, i_CHANGE_LAYOUT);
}

/*---------------------------------------------------------------------------*/

void osmenuitem_unset_submenu(OSMenuItem *item, OSMenu *menu)
{
    cassert_no_null(item);
    cassert_unref(item->sub_menu == menu, menu);
    _osmenu_detach_from_item(item->sub_menu, item);
    item->sub_menu = NULL;
    i_changed(item, i_CHANGE_LAYOUT);
}

/*---------------------------------------------------------------------------*/

bool_t _osmenuitem_is_separator(const OSMenuItem *item)
{
    cassert_no_null(item);
    return (bool_t)((menu_flag_t)item->flags == ekMENU_SEPARATOR);
}

/*---------------------------------------------------------------------------*/

const char_t *_osmenuitem_get_text(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->text;
}

/*---------------------------------------------------------------------------*/

bool_t _osmenuitem_get_enabled(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->enabled;
}

/*---------------------------------------------------------------------------*/

bool_t _osmenuitem_get_visible(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->visible;
}

/*---------------------------------------------------------------------------*/

gui_state_t _osmenuitem_get_state(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->state;
}

/*---------------------------------------------------------------------------*/

void _osmenuitem_get_key(const OSMenuItem *item, vkey_t *key, uint32_t *modifiers)
{
    cassert_no_null(item);
    cassert_no_null(key);
    cassert_no_null(modifiers);
    *key = item->key;
    *modifiers = item->modifiers;
}

/*---------------------------------------------------------------------------*/

OSMenu *_osmenuitem_get_submenu(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->sub_menu;
}

/*---------------------------------------------------------------------------*/

OSMenu *_osmenuitem_get_menu(const OSMenuItem *item)
{
    cassert_no_null(item);
    return item->menu;
}

/*---------------------------------------------------------------------------*/

void _osmenuitem_set_menu(OSMenuItem *item, OSMenu *menu)
{
    cassert_no_null(item);
    cassert(item->menu == NULL || menu == NULL);
    item->menu = menu;
}

/*---------------------------------------------------------------------------*/

void _osmenuitem_click(OSMenuItem *item)
{
    cassert_no_null(item);
    if (item->OnClick != NULL && item->enabled == TRUE && (menu_flag_t)item->flags == ekMENU_ITEM)
    {
        EvMenu params;
        params.index = UINT32_MAX;
        params.state = item->state;
        params.text = NULL;
        listener_event(item->OnClick, ekGUI_EVENT_MENU, item, &params, NULL, OSMenuItem, EvMenu, void);
    }
}
