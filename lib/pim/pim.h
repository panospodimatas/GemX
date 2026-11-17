/* pim.h - libpim: Gem-X's calendar, contacts and reminders, for Calendar, Contacts and Reminders (X11d; D23)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Plain files under the person's home, one an item, as CalDAV and CardDAV keep them (one resource an item):
 *   ~/.local/share/gemx/pim/calendar/UID.ics     a VCALENDAR with one VEVENT (and its VTIMEZONEs)
 *   ~/.local/share/gemx/pim/contacts/UID.vcf     one vCard (4.0 as libpim writes them)
 * ($XDG_DATA_HOME in place of ~/.local/share when it is set).  Events go through libical (RFC 5545): times in
 * their zones (the system's, /System/share/zoneinfo; the file's own VTIMEZONEs first), all-day dates, RRULE
 * repetition; what libpim does not edit (alarms, attendees, EXDATE ...) is kept, an event saved again being
 * its file's component changed.  vCards (RFC 6350; 3.0 and 2.1 read too, quoted-printable included) are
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

/* ---- folders, names ---- */

#define PIM_CALENDAR "calendar"
#define PIM_CONTACTS "contacts"

/* the folder of KIND (PIM_CALENDAR ...), made (0700) when missing; static storage */
const char *pim_dir(const char *kind);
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

/* every event of the calendar folder, appended to LIST: their number, or -1 */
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

#pragma GCC visibility pop
#ifdef __cplusplus
}
#endif
#endif
