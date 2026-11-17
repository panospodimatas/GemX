/* pimui.h - the account dialog and the sync of Calendar and Contacts (X11d4): libpim's CalDAV/CardDAV sync in
 * a NAppGUI program, on a thread of its own
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program makes one PimUI for its kind (PIM_CALENDAR, PIM_CONTACTS) and calls pimui_update at each round: a
 * sync runs at the start and every quarter of an hour while there is an account, and when the person asks
 * (pimui_sync: File > Sync now); its result is written in the status (pimui_status), and when it ended
 * pimui_update says so -- the program's folder may have changed (the program reads it again when it did).
 * A sync the person asked for says why it did not go through in a message.  Its words are its own pack
 * (res/res_pimui, po/), in the person's language.
 */
#ifndef GEMX_PIMUI_H
#define GEMX_PIMUI_H
#include <nappgui.h>

typedef struct _pimui_t PimUI;

/* TAG: the program's trace prefix ("CALENDAR"), its lines written when TRACE */
PimUI *pimui_create(const char *kind, bool_t trace, const char *tag);
void pimui_destroy(PimUI **ui);
/* File > Account...: the server, the name, the password; Save, Remove, Cancel */
void pimui_account(PimUI *ui, Window *parent);
/* File > Sync now */
void pimui_sync(PimUI *ui, Window *parent);
/* each round: TRUE when a sync ended */
bool_t pimui_update(PimUI *ui, Window *parent, real64_t ctime);
/* "Synced 12:30: 2 got, 1 sent", "Syncing...", "" with no account */
const char *pimui_status(const PimUI *ui);

#endif
