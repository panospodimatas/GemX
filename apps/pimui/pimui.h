/* pimui.h - the account dialog and the sync of Calendar, Contacts and Reminders (X11d4; on AESXCL since X22):
 * libpim's CalDAV/CardDAV sync in an AESXCL program, on a thread of its own, and the questions the three ask
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program makes one PimUI for its kind (PIM_CALENDAR, PIM_CONTACTS, PIM_REMINDERS) and calls pimui_update at
 * each round (its timer): a sync runs at the start and every quarter of an hour while there is an account, and
 * when the person asks (pimui_sync: File > Sync now); its result is written in the status (pimui_status), and
 * when it ended pimui_update says so -- the program's folder may have changed (the program reads it again when
 * it did).  A sync the person asked for says why it did not go through in a message.  Its words are its own pack
 * (res/res_pimui, po/; in the bundle lang/pimui when it is there, else its English), in the person's language.
 *
 * The questions (pimui_ask) are AESXCL forms shown modal; pimui_busy says one is up, so that a program's timer
 * leaves its own work (a reload, a dialog) for when it has gone.
 */
#ifndef GEMX_PIMUI_H
#define GEMX_PIMUI_H
#include <aesxcl.h>
#include "pim.h"

typedef struct _pimui_t PimUI;

/* TAG: the program's trace prefix ("CALENDAR"), its lines written when TRACE */
PimUI *pimui_create(const char *kind, int trace, const char *tag);
void pimui_destroy(PimUI **ui);
/* File > Account...: the server, the name, the password; Save, Remove, Cancel */
void pimui_account(PimUI *ui);
/* File > Sync now */
void pimui_sync(PimUI *ui);
/* each round (CTIME: pimui_now's): 1 when a sync ended */
int pimui_update(PimUI *ui, double ctime);
/* "Synced 12:30: 2 got, 1 sent", "Syncing...", "" with no account */
const char *pimui_status(const PimUI *ui);
/* pimui's words added to the program's (pimui_create does it; a program without a PimUI calls it) */
void pimui_words(void);
/* seconds, monotonic */
double pimui_now(void);

/* a question: TEXT (wrapped) over the buttons NAMES (words already in the language; the first the default, the
 * last Escape's when there are more than one), in a modal form titled TITLE: the button chosen, -1 none */
int pimui_ask(const char *title, const char *text, int n, const char *const *names);
/* a modal form shown (ax_show_modal) and counted: its ModalResult */
int pimui_modal(AxControl *form);
/* 1 while a modal form of pimui_modal's is up */
int pimui_busy(void);
/* a label's caption as plain text (an '&' an '&', not a shortcut) */
void pimui_label_text(AxControl *label, const char *text);
/* a word-wrapped label of WIDTH at X, Y in PARENT: its height */
int pimui_text_label(AxControl *parent, const char *name, int x, int y, int width, const char *text);

/* ---- Find everywhere (X25b): libpim's one search, the same window in each program and the Desktop's Find ----
 *
 * A modal form: a field (TEXT at the start, what it holds at the end) and the hits of every kind as it is typed
 * (pim_search: contacts, events, reminders, Notes' notes), the best first, Down and Up choosing among them; Open
 * (Return, a double click) or Close (Escape).  TAG: the program's trace prefix, its lines written ("find ...",
 * "hit N KIND TITLE|DETAIL|UID", "chosen KIND UID"), NULL none.  1 and *OUT when a hit was chosen. */
int pimui_find(const char *tag, char *text, size_t n, PimHit *out);
/* a hit opened in its own program (Calendar, Contacts, Reminders, Notes), started with "--show UID" (shel_write;
 * the bundle beside this program's, else /Applications's): 0, or -1 (said in a message) */
int pimui_open_hit(const PimHit *h);
/* the Links window (X25c) of KIND's UID (TITLE its name): the items linked with it (pim_links), Link... (Insert:
 * the Find window, what is chosen linked), Unlink (Delete), Open (Return, a double click), Close (Escape).  TAG as
 * pimui_find's ("links of KIND UID: N", "link N KIND TITLE|DETAIL|UID", "linked KIND UID", "unlinked KIND UID",
 * "chosen KIND UID").  1 and *OUT when one was chosen to open. */
int pimui_links(const char *tag, const char *kind, const char *uid, const char *title, PimHit *out);
/* H shown: by SHOW(uid) when it is of KIND (the program's own), else opened in its own program */
void pimui_go(const PimHit *h, const char *kind, void (*show)(const char *uid));
/* "--show UID" among a program's arguments: the UID, NULL none */
const char *pimui_show_arg(int argc, char **argv);
/* "Event", "Contact", "Reminder", "Note" in the person's language */
const char *pimui_kind_word(const char *kind);

#endif
