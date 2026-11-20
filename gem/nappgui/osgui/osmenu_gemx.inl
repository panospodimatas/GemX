/*
 * NAppGUI's osgui on GEM (G13): menus, as the window uses them.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osmenu_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

/* MN_SELECTED for the menu bar's tree: its title and item (menu NULL: the
 * bar shown) */
void _osmenu_selected(OSMenu *menu, const short title, const short item);

/* a key the menu's items have as their shortcut: that item clicked -> TRUE */
bool_t _osmenu_shortcut(OSMenu *menu, const vkey_t key, const uint32_t modifiers);

/* Bare-metal edition: the menu bar's changes held (TRUE) -- every item relabelled at
 * once -- then the bar made again once (FALSE) */
void _osmenu_hold(const bool_t hold);

__END_C
