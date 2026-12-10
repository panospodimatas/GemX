/* pim.h - libpim: GemX's calendar, contacts and reminders, for Calendar, Contacts and Reminders (X11d; D23)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One SQLite file under the person's home (X25a, D50): ~/.local/share/gemx/pim/pim.db ($XDG_DATA_HOME in place
 * of ~/.local/share when it is set), a row an item, each item's own text as CalDAV and CardDAV keep them (one
 * resource an item):
 *   calendar   UID.ics     a VCALENDAR with one VEVENT (and its VTIMEZONEs)
 *   contacts   UID.vcf     one vCard (4.0 as libpim writes them)
 *   reminders  UID.ics     a VCALENDAR with one VTODO
 * Several programs use it at once (WAL); pim_version says when another has changed it.  Until X25a the items
 * were files, one an item, in the folders calendar/, contacts/ and reminders/ beside it: the first start reads
 * them in and leaves them, a backup.  Events go through libical (RFC 5545): times in
 * their zones (the system's, /System/share/zoneinfo; the file's own VTIMEZONEs first), all-day dates, RRULE
 * repetition; what libpim does not edit (alarms, attendees, EXDATE ...) is kept, an event saved again being
 * its item's component changed.  vCards (RFC 6350; 3.0 and 2.1 read too, quoted-printable included) are
 * libpim's own reader and writer: the fields below, every other line kept as it came.
 *
 * Times are time_t (UTC instants); an all-day event's start and end are the local midnights of its first day
 * and of the day after its last.  The person's zone is the machine's (/etc/localtime, admind's TIMEZONE).
 */
#ifndef GEMX_PIM_H
#define GEMX_PIM_H
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif
#pragma GCC visibility push(default)            /* (libpim is built -fvisibility=hidden: this is its API) */

/* ---- pim.db, names ---- */

#define PIM_CALENDAR "calendar"
#define PIM_CONTACTS "contacts"

/* the folder KIND's items were files in before pim.db (X25a: read in at the first start, then left as they
 * were, a backup; not made); static storage */
const char *pim_dir(const char *kind);
/* a number that changes when another program has changed pim.db (a sync, another app; PRAGMA data_version):
 * kept by an app, its items read again when it differs; -1 when pim.db cannot be opened */
long long pim_version(void);
/* a backup of pim.db (X25d): VACUUM INTO backup/pim-DATE.db beside it, the newest seven kept; made by itself once
 * a day when a program first opens pim.db.  0 made, 1 not due (one made in the last day; FORCE: made anyway),
 * -1 an error */
int pim_backup(int force);
/* 1 when this program found pim.db damaged and set it aside: *ASIDE its new name, *FROM the backup put in its
 * place ("" none: a new pim.db) */
int pim_repaired(const char **aside, const char **from);
/* a new UID, a random UUID (RFC 4122 version 4) */
void pim_new_uid(char *buf, size_t n);
/* the machine's zone's name ("Europe/Athens"; "UTC" when none is set) */
const char *pim_zone(void);

/* ---- events ---- */

typedef struct {
    char uid[160];
    char summary[256];
    char location[256];
    char *description;          /* malloc'd or NULL */
    time_t start, end;
    int allday;
    char rrule[256];            /* "" or RRULE's value: FREQ=WEEKLY;COUNT=4 */
    char tzid[64];              /* the zone its times are written in ("" UTC or floating) */
    void *ical;                 /* libpim's: the file's VCALENDAR (libical's), kept for what libpim does not edit */
} PimEvent;

typedef struct {
    PimEvent *v;
    size_t n, cap;
} PimEvents;

typedef struct {
    const PimEvent *ev;
    time_t start, end;          /* this occurrence's */
} PimOccurrence;

/* every event of the calendar, appended to LIST: their number, or -1 */
int pim_events_load(PimEvents *list);
void pim_events_free(PimEvents *list);
/* a lone event's own (its description, its libical component) freed: an event saved outside a list */
void pim_event_clear(PimEvent *e);
/* E written to its file (a new UID when E's is empty; TZID the person's zone when E's is empty): 0, or -1 */
int pim_event_save(PimEvent *e);
int pim_event_delete(const char *uid);
/* the occurrences of LIST's events that meet [FROM, TO), by start (*OUT malloc'd): their number */
size_t pim_occurrences(const PimEvents *list, time_t from, time_t to, PimOccurrence **out);
/* a .ics's events, each saved as an item (an existing UID's replaced): their number, or -1 */
int pim_ics_import(const char *path);
/* the whole calendar as one .ics: the number of events, or -1 */
int pim_ics_export(const char *path);

/* ---- reminders: to-dos (VTODO, RFC 5545), a file each under .../pim/reminders (X11e) ---- */

#define PIM_REMINDERS "reminders"

typedef struct {
    char uid[160];
    char summary[256];
    char *description;          /* malloc'd or NULL */
    int has_due, due_allday;
    time_t due;                 /* when it is due (the day's local midnight when all-day) */
    int done;
    time_t completed;           /* when it was done (0 not known) */
    int priority;               /* RFC 5545's: 0 none, 1 the highest ... 9 the lowest */
    void *ical;                 /* libpim's: the file's VCALENDAR, kept for what libpim does not edit */
} PimTodo;

typedef struct {
    PimTodo *v;
    size_t n, cap;
} PimTodos;

int pim_todos_load(PimTodos *list);
void pim_todos_free(PimTodos *list);
void pim_todo_clear(PimTodo *t);
/* the open ones first, by when they are due (none last), priority, title; then the done ones, latest first */
void pim_todos_sort(PimTodos *list);
/* T written to its file (a new UID when T's is empty): 0, or -1 */
int pim_todo_save(PimTodo *t);
int pim_todo_delete(const char *uid);

/* ---- contacts ---- */

#define PIM_MAX_FIELDS 8

typedef struct {
    char type[32];              /* "work", "home", "cell", "voice" ... lower case, comma-separated */
    char value[256];
} PimField;

typedef struct {
    char uid[160];
    char fn[256];               /* the formatted name */
    char given[128], family[128], org[256], title[128];
    PimField email[PIM_MAX_FIELDS];
    int nemail;
    PimField tel[PIM_MAX_FIELDS];
    int ntel;
    PimField adr[4];            /* value: street, city, region, postal code, country -- each line one */
    int nadr;
    char bday[16];              /* YYYY-MM-DD, or --MM-DD with no year; "" none */
    char *note;                 /* malloc'd or NULL */
    char *extra;                /* the card's other lines, unfolded, one a line; malloc'd or NULL */
} PimContact;

typedef struct {
    PimContact *v;
    size_t n, cap;
} PimContacts;

/* every vCard of TEXT appended to OUT: their number */
int pim_vcard_parse(const char *text, PimContacts *out);
/* C as a vCard 4.0 (folded at 75 octets, CRLF), malloc'd */
char *pim_vcard_write(const PimContact *c);
int pim_contacts_load(PimContacts *list);
void pim_contacts_free(PimContacts *list);
void pim_contact_clear(PimContact *c);
/* by family name, given name, organisation (UTF-8, case folded for ASCII) */
void pim_contacts_sort(PimContacts *list);
/* C written to its file (a new UID when C's is empty; FN made from the names when empty): 0, or -1 */
int pim_contact_save(PimContact *c);
int pim_contact_delete(const char *uid);
/* a .vcf's cards, each saved as an item: their number, or -1 */
int pim_vcf_import(const char *path);
/* every contact in one .vcf: their number, or -1 */
int pim_vcf_export(const char *path);

/* ---- one search over everything (X25b) ----
 *
 * Every event, reminder and card, and Notes' Markdown files (~/Documents/Notes, the person's: indexed, not
 * kept), in one full-text index in pim.db (FTS5): a word of the title, the place, the notes, a name, an address
 * or a number.  Every word of the search must be there, the start of a word enough ("pap" finds "Papadopoulos");
 * case and accents do not matter, Greek's included ("παπαδοπουλος" finds "Παπαδόπουλος"; a final ς is σ). */

#define PIM_NOTES "notes"

typedef struct {
    char kind[16];              /* PIM_CALENDAR, PIM_REMINDERS, PIM_CONTACTS or PIM_NOTES */
    char uid[160];              /* the item's UID; a note's file's name ("Shopping.md") */
    char title[256];            /* an event's or reminder's title, a card's name, a note's file's (no .md) */
    char detail[256];           /* an event's place; a card's organisation, e-mail or number; a note's first line */
    time_t at;                  /* an event's start, a reminder's due time; 0 none */
    int allday;                 /* AT a day (local midnight), not a time */
} PimHit;

/* the folder Notes keeps its files in: ~/Documents/Notes; static storage */
const char *pim_notes_dir(void);
/* what matches TEXT, the best first (a title's match before the rest's), at most MAX: their number (*OUT
 * malloc'd, NULL when none), or -1; Notes' folder looked at first (a note changed since indexed again) */
int pim_search(const char *text, int max, PimHit **out);

/* the links (X25c): two items, or an item and a note (by its file's name), linked both ways; 0, -1 (one of them
 * unknown, or the item itself).  pim_links: the items linked with KIND's UID, the oldest link first, as hits
 * (free them); -1 an error.  An item's links go when it is deleted, a note's when its file is gone. */
int pim_link(const char *kind, const char *uid, const char *kind2, const char *uid2);
int pim_unlink(const char *kind, const char *uid, const char *kind2, const char *uid2);
int pim_links(const char *kind, const char *uid, PimHit **out);

/* ---- sync: CalDAV (RFC 4791) and CardDAV (RFC 6352) over libcurl (X11d4) ----
 *
 * An account a kind, ~/.config/gemx/pim/KIND.inf (0600, $XDG_CONFIG_HOME's when set): url, user, password --
 * the server's address (https://caldav.icloud.com, a .well-known one, a principal's or a collection's itself:
 * the calendar or address book found from it, RFC 6764 and the home sets) and an app-specific password.  A sync
 * is both ways, by the server's ETags and the items' contents (pim.db's sync_item remembers both): what
 * changed on one side goes to the other, what was deleted on one is deleted on the other; changed on both, the
 * server's wins (the person's kept beside it, an item NAME.ics.conflict or NAME.vcf.conflict that the apps do not
 * show, counted as a conflict).
 * Writes are If-Match/If-None-Match: one refused (412, changed meanwhile) is taken up by the next sync. */

typedef struct {
    char url[512];
    char user[128];
    char password[256];
} PimAccount;

typedef struct {
    int got, sent, deleted_here, deleted_there, conflicts;
    char collection[512];           /* the calendar's or address book's address */
    char error[256];                /* "" when it went through */
} PimSyncResult;

/* KIND's account: 0, or -1 when there is none */
int pim_account_load(const char *kind, PimAccount *a);
int pim_account_save(const char *kind, const PimAccount *a);
int pim_account_delete(const char *kind);
/* KIND's items synced with its account's collection: 0, or -1 (R->error says why) */
int pim_sync(const char *kind, PimSyncResult *r);

#pragma GCC visibility pop
#ifdef __cplusplus
}
#endif
#endif
