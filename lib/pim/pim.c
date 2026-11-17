/* pim.c - libpim's folders, names and files; events through libical (X11d1)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <libical/ical.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

#define PRODID "-//Gem-X//libpim 1.0//EN"

/* ---- folders, names, files ---- */

static int mkdirs(const char *path)
{
    char p[PATH_MAX];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/') {
            *s = 0;
            if (mkdir(p, 0700) != 0 && errno != EEXIST)
                return -1;
            *s = '/';
        }
    return mkdir(p, 0700) == 0 || errno == EEXIST ? 0 : -1;
}

const char *pim_dir(const char *kind)
{
    static char dirs[4][PATH_MAX];
    static int used;
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");
    char want[PATH_MAX];

    if (xdg && xdg[0] == '/')
        snprintf(want, sizeof(want), "%s/gemx/pim/%s", xdg, kind);
    else
        snprintf(want, sizeof(want), "%s/.local/share/gemx/pim/%s", home && home[0] == '/' ? home : "/tmp", kind);
    for (int k = 0; k < used; k++)
        if (!strcmp(dirs[k], want))
            return dirs[k];
    mkdirs(want);
    int k = used < 4 ? used++ : 3;
    snprintf(dirs[k], sizeof(dirs[k]), "%s", want);
    return dirs[k];
}

void pim_new_uid(char *buf, size_t n)
{
    unsigned char b[16];
    if (getrandom(b, sizeof(b), 0) != (ssize_t)sizeof(b))
        for (size_t k = 0; k < sizeof(b); k++)
            b[k] = (unsigned char)(rand() ^ (time(NULL) >> (k % 8)));
    b[6] = (b[6] & 0x0F) | 0x40;
    b[8] = (b[8] & 0x3F) | 0x80;
    snprintf(buf, n, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2], b[3],
             b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
}

const char *pim_zone(void)
{
    static char zone[96];
    char link[PATH_MAX];
    const char *tz = getenv("TZ");
    ssize_t n;

    if (tz && *tz) {                        /* TZ=Europe/Athens (a zone's name; a POSIX rule is not one) */
        snprintf(zone, sizeof(zone), "%s", tz[0] == ':' ? tz + 1 : tz);
        if (strchr(zone, '/') || !strcmp(zone, "UTC"))
            return zone;
    }
    n = readlink("/etc/localtime", link, sizeof(link) - 1);
    if (n > 0) {
        link[n] = 0;
        /* /etc/localtime -> /var/db/gem/localtime -> /System/share/zoneinfo/NAME */
        if (!strstr(link, "zoneinfo/")) {
            char next[PATH_MAX];
            ssize_t m = readlink(link, next, sizeof(next) - 1);
            if (m > 0) {
                next[m] = 0;
                snprintf(link, sizeof(link), "%s", next);
            }
        }
        char *z = strstr(link, "zoneinfo/");
        if (z) {
            snprintf(zone, sizeof(zone), "%s", z + 9);
            return zone;
        }
    }
    return "UTC";
}

/* a UID as a file's name: letters, digits, . _ - @ kept, the rest _ */
void pim_file_of(const char *kind, const char *uid, const char *ext, char *path, size_t n)
{
    char name[200];
    size_t k = 0;
    for (const char *s = uid; *s && k < sizeof(name) - 1; s++)
        name[k++] = ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
                     strchr("._-@", *s)) ? *s : '_';
    name[k] = 0;
    if (!k || name[0] == '.')
        name[0] = '_';
    snprintf(path, n, "%s/%s%s", pim_dir(kind), name, ext);
}

char *pim_read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rbe");
    char *buf = NULL;
    size_t n = 0, cap = 0;
    if (!f)
        return NULL;
    for (;;) {
        if (cap - n < 4096) {
            char *b = realloc(buf, cap ? cap * 2 : 8192);
            if (!b) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = b;
            cap = cap ? cap * 2 : 8192;
        }
        size_t r = fread(buf + n, 1, cap - n - 1, f);
        n += r;
        if (r == 0)
            break;
        if (n > (64u << 20))                /* (a calendar of more than 64 MB is no one's) */
            break;
    }
    fclose(f);
    buf[n] = 0;
    if (len)
        *len = n;
    return buf;
}

int pim_write_file(const char *path, const char *data, size_t len)
{
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0)
        return -1;
    size_t off = 0;
    while (off < len) {
        ssize_t w = write(fd, data + off, len - off);
        if (w <= 0) {
            close(fd);
            unlink(tmp);
            return -1;
        }
        off += (size_t)w;
    }
    if (fsync(fd) != 0 || close(fd) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* the files of KIND's folder ending in EXT, sorted: their paths (malloc'd, NULL-ended) */
char **pim_files(const char *kind, const char *ext)
{
    const char *dir = pim_dir(kind);
    DIR *d = opendir(dir);
    char **v = NULL;
    size_t n = 0, cap = 0, el = strlen(ext);
    struct dirent *e;
    if (!d)
        return calloc(1, sizeof(char *));
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (e->d_name[0] == '.' || l <= el || strcmp(e->d_name + l - el, ext))
            continue;
        if (n + 2 > cap) {
            char **nv = realloc(v, (cap = cap ? cap * 2 : 64) * sizeof(char *));
            if (!nv)
                break;
            v = nv;
        }
        if (asprintf(&v[n], "%s/%s", dir, e->d_name) >= 0)
            n++;
    }
    closedir(d);
    if (!v)
        return calloc(1, sizeof(char *));
    v[n] = NULL;
    qsort(v, n, sizeof(char *), (int (*)(const void *, const void *))strcmp_ptr);
    return v;
}

int strcmp_ptr(const char **a, const char **b)
{
    return strcmp(*a, *b);
}

void pim_files_free(char **v)
{
    if (v)
        for (char **p = v; *p; p++)
            free(*p);
    free(v);
}

/* ---- events ---- */

static icaltimezone *zone_of(const char *name)
{
    if (!name || !*name || !strcmp(name, "UTC") || !strcmp(name, "Etc/UTC"))
        return icaltimezone_get_utc_timezone();
    icaltimezone *z = icaltimezone_get_builtin_timezone(name);
    return z ? z : icaltimezone_get_utc_timezone();
}

static icaltimezone *local_zone(void)
{
    return zone_of(pim_zone());
}

/* a date or a floating time as the person's: its fields read as local time */
static time_t local_of(struct icaltimetype t)
{
    struct tm tm = { 0 };
    tm.tm_year = t.year - 1900;
    tm.tm_mon = t.month - 1;
    tm.tm_mday = t.day;
    if (!t.is_date) {
        tm.tm_hour = t.hour;
        tm.tm_min = t.minute;
        tm.tm_sec = t.second;
    }
    tm.tm_isdst = -1;
    return mktime(&tm);
}

static time_t instant_of(struct icaltimetype t)
{
    const icaltimezone *z = icaltime_get_timezone(t);
    if (t.is_date || (!z && !icaltime_is_utc(t)))
        return local_of(t);
    return icaltime_as_timet_with_zone(t, z ? z : icaltimezone_get_utc_timezone());
}

static void copy_text(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src ? src : "");
}

/* the first VEVENT of CAL that is no recurrence's override */
static icalcomponent *main_event(icalcomponent *cal)
{
    icalcomponent *first = NULL;
    if (icalcomponent_isa(cal) == ICAL_VEVENT_COMPONENT)
        return cal;
    for (icalcomponent *c = icalcomponent_get_first_component(cal, ICAL_VEVENT_COMPONENT); c;
         c = icalcomponent_get_next_component(cal, ICAL_VEVENT_COMPONENT)) {
        if (!first)
            first = c;
        if (!icalcomponent_get_first_property(c, ICAL_RECURRENCEID_PROPERTY))
            return c;
    }
    return first;
}

static void event_from(PimEvent *e, icalcomponent *cal, icalcomponent *ev)
{
    struct icaltimetype s = icalcomponent_get_dtstart(ev), en = icalcomponent_get_dtend(ev);
    icalproperty *p = icalcomponent_get_first_property(ev, ICAL_DTSTART_PROPERTY);
    icalparameter *tz = p ? icalproperty_get_first_parameter(p, ICAL_TZID_PARAMETER) : NULL;

    memset(e, 0, sizeof(*e));
    e->ical = cal;
    copy_text(e->uid, sizeof(e->uid), icalcomponent_get_uid(ev));
    copy_text(e->summary, sizeof(e->summary), icalcomponent_get_summary(ev));
    copy_text(e->location, sizeof(e->location), icalcomponent_get_location(ev));
    const char *d = icalcomponent_get_description(ev);
    e->description = d && *d ? strdup(d) : NULL;
    copy_text(e->tzid, sizeof(e->tzid), tz ? icalparameter_get_tzid(tz) : (icaltime_is_utc(s) ? "UTC" : ""));
    e->allday = s.is_date;
    e->start = instant_of(s);
    if (icaltime_is_null_time(en))
        e->end = e->allday ? e->start + 86400 : e->start;
    else
        e->end = instant_of(en);
    if (e->end < e->start)
        e->end = e->start;
    icalproperty *rr = icalcomponent_get_first_property(ev, ICAL_RRULE_PROPERTY);
    if (rr) {
        struct icalrecurrencetype r = icalproperty_get_rrule(rr);
        char *str = icalrecurrencetype_as_string_r(&r);
        copy_text(e->rrule, sizeof(e->rrule), str);
        free(str);
    }
}

static int grow(void **v, size_t *cap, size_t n, size_t size)
{
    if (n < *cap)
        return 0;
    size_t nc = *cap ? *cap * 2 : 32;
    void *nv = realloc(*v, nc * size);
    if (!nv)
        return -1;
    *v = nv;
    *cap = nc;
    return 0;
}

int pim_events_load(PimEvents *list)
{
    char **files = pim_files(PIM_CALENDAR, ".ics");
    int count = 0;
    for (char **f = files; *f; f++) {
        char *text = pim_read_file(*f, NULL);
        if (!text)
            continue;
        icalcomponent *cal = icalparser_parse_string(text);
        free(text);
        icalcomponent *ev = cal ? main_event(cal) : NULL;
        if (!ev || grow((void **)&list->v, &list->cap, list->n, sizeof(PimEvent))) {
            if (cal)
                icalcomponent_free(cal);
            continue;
        }
        event_from(&list->v[list->n++], cal, ev);
        count++;
    }
    pim_files_free(files);
    return count;
}

void pim_event_clear(PimEvent *e)
{
    free(e->description);
    if (e->ical)
        icalcomponent_free(e->ical);
    e->description = NULL;
    e->ical = NULL;
}

void pim_events_free(PimEvents *list)
{
    for (size_t k = 0; k < list->n; k++)
        pim_event_clear(&list->v[k]);
    free(list->v);
    memset(list, 0, sizeof(*list));
}

static void set_text(icalcomponent *ev, icalproperty_kind kind, const char *text)
{
    icalproperty *p;
    while ((p = icalcomponent_get_first_property(ev, kind))) {
        icalcomponent_remove_property(ev, p);
        icalproperty_free(p);
    }
    if (text && *text) {
        p = icalproperty_new(kind);
        icalproperty_set_value(p, icalvalue_new_text(text));
        icalcomponent_add_property(ev, p);
    }
}

static void remove_all(icalcomponent *ev, icalproperty_kind kind)
{
    icalproperty *p;
    while ((p = icalcomponent_get_first_property(ev, kind))) {
        icalcomponent_remove_property(ev, p);
        icalproperty_free(p);
    }
}

static struct icaltimetype date_of(time_t t)
{
    struct tm tm;
    struct icaltimetype d = icaltime_null_date();
    localtime_r(&t, &tm);
    d.year = tm.tm_year + 1900;
    d.month = tm.tm_mon + 1;
    d.day = tm.tm_mday;
    d.is_date = 1;
    return d;
}

/* TZID's zone: CAL's own VTIMEZONE of that name first (Outlook's "Eastern Standard Time"), then the system's */
static icaltimezone *zone_in(icalcomponent *cal, const char *tzid)
{
    icaltimezone *z = cal && tzid && *tzid ? icalcomponent_get_timezone(cal, tzid) : NULL;
    return z ? z : zone_of(tzid);
}

static icalproperty *time_prop(icalcomponent *cal, icalproperty_kind kind, time_t t, int allday, const char *tzid)
{
    icalproperty *p;
    if (allday) {
        p = icalproperty_new(kind);
        icalproperty_set_value(p, icalvalue_new_date(date_of(t)));
        return p;
    }
    icaltimezone *z = zone_in(cal, tzid);
    struct icaltimetype tt = icaltime_from_timet_with_zone(t, 0, z);
    p = icalproperty_new(kind);
    if (z == icaltimezone_get_utc_timezone()) {
        icalproperty_set_value(p, icalvalue_new_datetime(tt));
    } else {
        tt.zone = NULL;                     /* written as local time with its TZID */
        icalproperty_set_value(p, icalvalue_new_datetime(tt));
        icalproperty_add_parameter(p, icalparameter_new_tzid(tzid));
    }
    return p;
}

/* CAL's VTIMEZONE for TZID (the system's), unless it has one */
static void add_vtimezone(icalcomponent *cal, const char *tzid)
{
    if (!tzid || !*tzid || !strcmp(tzid, "UTC"))
        return;
    for (icalcomponent *c = icalcomponent_get_first_component(cal, ICAL_VTIMEZONE_COMPONENT); c;
         c = icalcomponent_get_next_component(cal, ICAL_VTIMEZONE_COMPONENT)) {
        icalproperty *p = icalcomponent_get_first_property(c, ICAL_TZID_PROPERTY);
        if (p && !strcmp(icalproperty_get_tzid(p), tzid))
            return;
    }
    icaltimezone *z = icaltimezone_get_builtin_timezone(tzid);
    icalcomponent *vtz = z ? icaltimezone_get_component(z) : NULL;
    if (vtz) {
        icalcomponent *copy = icalcomponent_new_clone(vtz);
        /* (libical's system zones name themselves /citadel.org/.../NAME: the TZID the event uses) */
        icalproperty *p = icalcomponent_get_first_property(copy, ICAL_TZID_PROPERTY);
        if (p)
            icalproperty_set_tzid(p, tzid);
        icalcomponent_add_component(cal, copy);
    }
}

static icalcomponent *new_calendar(void)
{
    icalcomponent *cal = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
    icalcomponent_add_property(cal, icalproperty_new_version("2.0"));
    icalcomponent_add_property(cal, icalproperty_new_prodid(PRODID));
    return cal;
}

static int write_calendar(const char *kind, const char *uid, icalcomponent *cal)
{
    char path[PATH_MAX];
    char *text = icalcomponent_as_ical_string_r(cal);
    if (!text)
        return -1;
    pim_file_of(kind, uid, ".ics", path, sizeof(path));
    int r = pim_write_file(path, text, strlen(text));
    free(text);
    return r;
}

int pim_event_save(PimEvent *e)
{
    icalcomponent *cal = e->ical, *ev;
    struct icaltimetype now = icaltime_current_time_with_zone(icaltimezone_get_utc_timezone());

    if (!e->uid[0])
        pim_new_uid(e->uid, sizeof(e->uid));
    if (!e->tzid[0] && !e->allday)
        snprintf(e->tzid, sizeof(e->tzid), "%s", pim_zone());
    if (e->end < e->start)
        e->end = e->start;
    if (!cal) {
        cal = new_calendar();
        ev = icalcomponent_new(ICAL_VEVENT_COMPONENT);
        icalcomponent_add_property(ev, icalproperty_new_uid(e->uid));
        icalcomponent_add_property(ev, icalproperty_new_created(now));
        icalcomponent_add_component(cal, ev);
        e->ical = cal;
    } else {
        ev = main_event(cal);
        if (!ev)
            return -1;
        icalproperty *seq = icalcomponent_get_first_property(ev, ICAL_SEQUENCE_PROPERTY);
        if (seq)
            icalproperty_set_sequence(seq, icalproperty_get_sequence(seq) + 1);
        else
            icalcomponent_add_property(ev, icalproperty_new_sequence(1));
    }
    remove_all(ev, ICAL_DTSTAMP_PROPERTY);
    icalcomponent_add_property(ev, icalproperty_new_dtstamp(now));
    remove_all(ev, ICAL_LASTMODIFIED_PROPERTY);
    icalcomponent_add_property(ev, icalproperty_new_lastmodified(now));
    set_text(ev, ICAL_SUMMARY_PROPERTY, e->summary);
    set_text(ev, ICAL_LOCATION_PROPERTY, e->location);
    set_text(ev, ICAL_DESCRIPTION_PROPERTY, e->description);
    remove_all(ev, ICAL_DTSTART_PROPERTY);
    remove_all(ev, ICAL_DTEND_PROPERTY);
    remove_all(ev, ICAL_DURATION_PROPERTY);
    icalcomponent_add_property(ev, time_prop(cal, ICAL_DTSTART_PROPERTY, e->start, e->allday, e->tzid));
    if (e->allday) {
        time_t last = e->end > e->start ? e->end - 1 : e->start;  /* the day after the last day */
        struct icaltimetype d = date_of(last);
        icaltime_adjust(&d, 1, 0, 0, 0);
        icalproperty *p = icalproperty_new(ICAL_DTEND_PROPERTY);
        icalproperty_set_value(p, icalvalue_new_date(d));
        icalcomponent_add_property(ev, p);
    } else {
        icalcomponent_add_property(ev, time_prop(cal, ICAL_DTEND_PROPERTY, e->end, 0, e->tzid));
        add_vtimezone(cal, e->tzid);
    }
    remove_all(ev, ICAL_RRULE_PROPERTY);
    if (e->rrule[0]) {
        struct icalrecurrencetype r = icalrecurrencetype_from_string(e->rrule);
        if (r.freq == ICAL_NO_RECURRENCE)
            return -1;
        icalcomponent_add_property(ev, icalproperty_new_rrule(r));
    }
    return write_calendar(PIM_CALENDAR, e->uid, cal);
}

int pim_event_delete(const char *uid)
{
    char path[PATH_MAX];
    pim_file_of(PIM_CALENDAR, uid, ".ics", path, sizeof(path));
    return unlink(path) == 0 ? 0 : -1;
}

typedef struct {
    const PimEvent *ev;
    PimOccurrence *v;
    size_t n, cap;
    time_t from, to;
    int shift;                          /* the times are dates or floating: read as local */
} Occ;

static void occ_cb(icalcomponent *comp, struct icaltime_span *span, void *data)
{
    Occ *o = data;
    time_t s = span->start, e = span->end;
    (void)comp;
    if (o->shift) {
        /* libical gives a date's or a floating time's span as if UTC: its fields, the person's time */
        struct tm tm;
        gmtime_r(&s, &tm);
        tm.tm_isdst = -1;
        time_t ls = mktime(&tm);
        gmtime_r(&e, &tm);
        tm.tm_isdst = -1;
        e = mktime(&tm);
        s = ls;
    }
    if (e <= s)
        e = o->ev->allday ? s + 86400 : s;
    if (s >= o->to || (e <= o->from && !(e == s && s >= o->from)))
        return;
    if (grow((void **)&o->v, &o->cap, o->n, sizeof(PimOccurrence)))
        return;
    o->v[o->n].ev = o->ev;
    o->v[o->n].start = s;
    o->v[o->n].end = e;
    o->n++;
}

static int occ_cmp(const void *a, const void *b)
{
    const PimOccurrence *x = a, *y = b;
    if (x->start != y->start)
        return x->start < y->start ? -1 : 1;
    if (x->ev->allday != y->ev->allday)
        return x->ev->allday ? -1 : 1;
    return strcmp(x->ev->summary, y->ev->summary);
}

size_t pim_occurrences(const PimEvents *list, time_t from, time_t to, PimOccurrence **out)
{
    Occ o = { 0 };
    icaltimezone *utc = icaltimezone_get_utc_timezone();
    /* a day's margin each side: dates and floating times are compared after their shift */
    struct icaltimetype qs = icaltime_from_timet_with_zone(from - 86400 * 2, 0, utc);
    struct icaltimetype qe = icaltime_from_timet_with_zone(to + 86400 * 2, 0, utc);
    o.from = from;
    o.to = to;
    for (size_t k = 0; k < list->n; k++) {
        const PimEvent *e = &list->v[k];
        icalcomponent *ev = e->ical ? main_event(e->ical) : NULL;
        if (!ev)
            continue;
        struct icaltimetype s = icalcomponent_get_dtstart(ev);
        o.ev = e;
        o.shift = s.is_date || (!icaltime_get_timezone(s) && !icaltime_is_utc(s));
        icalcomponent_foreach_recurrence(ev, qs, qe, occ_cb, &o);
    }
    qsort(o.v, o.n, sizeof(PimOccurrence), occ_cmp);
    *out = o.v;
    return o.n;
}

int pim_ics_import(const char *path)
{
    char *text = pim_read_file(path, NULL);
    int count = 0;
    if (!text)
        return -1;
    icalcomponent *src = icalparser_parse_string(text);
    free(text);
    if (!src)
        return -1;
    for (icalcomponent *ev = icalcomponent_get_first_component(src, ICAL_VEVENT_COMPONENT); ev;
         ev = icalcomponent_get_next_component(src, ICAL_VEVENT_COMPONENT)) {
        if (icalcomponent_get_first_property(ev, ICAL_RECURRENCEID_PROPERTY))
            continue;                       /* (an override: its series' file holds it, below) */
        char uid[160];
        const char *u = icalcomponent_get_uid(ev);
        if (u && *u)
            snprintf(uid, sizeof(uid), "%s", u);
        else
            pim_new_uid(uid, sizeof(uid));
        icalcomponent *cal = new_calendar();
        for (icalcomponent *tz = icalcomponent_get_first_component(src, ICAL_VTIMEZONE_COMPONENT); tz;
             tz = icalcomponent_get_next_component(src, ICAL_VTIMEZONE_COMPONENT))
            icalcomponent_add_component(cal, icalcomponent_new_clone(tz));
        icalcomponent *copy = icalcomponent_new_clone(ev);
        if (!u || !*u)
            icalcomponent_add_property(copy, icalproperty_new_uid(uid));
        icalcomponent_add_component(cal, copy);
        /* the series' overrides (same UID, RECURRENCE-ID) with it */
        for (icalcomponent *o = icalcomponent_get_first_component(src, ICAL_VEVENT_COMPONENT); o;
             o = icalcomponent_get_next_component(src, ICAL_VEVENT_COMPONENT))
            if (o != ev && icalcomponent_get_first_property(o, ICAL_RECURRENCEID_PROPERTY) && u &&
                icalcomponent_get_uid(o) && !strcmp(icalcomponent_get_uid(o), u))
                icalcomponent_add_component(cal, icalcomponent_new_clone(o));
        /* (the iteration above moved the source's cursor: found again) */
        for (icalcomponent *c = icalcomponent_get_first_component(src, ICAL_VEVENT_COMPONENT); c && c != ev;
             c = icalcomponent_get_next_component(src, ICAL_VEVENT_COMPONENT))
            ;
        if (write_calendar(PIM_CALENDAR, uid, cal) == 0)
            count++;
        icalcomponent_free(cal);
    }
    /* its to-dos, each a reminder (X11e) */
    for (icalcomponent *td = icalcomponent_get_first_component(src, ICAL_VTODO_COMPONENT); td;
         td = icalcomponent_get_next_component(src, ICAL_VTODO_COMPONENT)) {
        char uid[160];
        const char *u = icalcomponent_get_uid(td);
        if (u && *u)
            snprintf(uid, sizeof(uid), "%s", u);
        else
            pim_new_uid(uid, sizeof(uid));
        icalcomponent *cal = new_calendar();
        for (icalcomponent *tz = icalcomponent_get_first_component(src, ICAL_VTIMEZONE_COMPONENT); tz;
             tz = icalcomponent_get_next_component(src, ICAL_VTIMEZONE_COMPONENT))
            icalcomponent_add_component(cal, icalcomponent_new_clone(tz));
        icalcomponent *copy = icalcomponent_new_clone(td);
        if (!u || !*u)
            icalcomponent_add_property(copy, icalproperty_new_uid(uid));
        icalcomponent_add_component(cal, copy);
        for (icalcomponent *c = icalcomponent_get_first_component(src, ICAL_VTODO_COMPONENT); c && c != td;
             c = icalcomponent_get_next_component(src, ICAL_VTODO_COMPONENT))
            ;
        if (write_calendar(PIM_REMINDERS, uid, cal) == 0)
            count++;
        icalcomponent_free(cal);
    }
    icalcomponent_free(src);
    return count;
}

int pim_ics_export(const char *path)
{
    PimEvents list = { 0 };
    icalcomponent *out = new_calendar();
    int count = 0;
    pim_events_load(&list);
    for (size_t k = 0; k < list.n; k++) {
        icalcomponent *cal = list.v[k].ical;
        for (icalcomponent *tz = icalcomponent_get_first_component(cal, ICAL_VTIMEZONE_COMPONENT); tz;
             tz = icalcomponent_get_next_component(cal, ICAL_VTIMEZONE_COMPONENT)) {
            icalproperty *p = icalcomponent_get_first_property(tz, ICAL_TZID_PROPERTY);
            int have = 0;
            for (icalcomponent *t = icalcomponent_get_first_component(out, ICAL_VTIMEZONE_COMPONENT); t && p;
                 t = icalcomponent_get_next_component(out, ICAL_VTIMEZONE_COMPONENT)) {
                icalproperty *q = icalcomponent_get_first_property(t, ICAL_TZID_PROPERTY);
                if (q && !strcmp(icalproperty_get_tzid(q), icalproperty_get_tzid(p)))
                    have = 1;
            }
            if (!have)
                icalcomponent_add_component(out, icalcomponent_new_clone(tz));
        }
        for (icalcomponent *ev = icalcomponent_get_first_component(cal, ICAL_VEVENT_COMPONENT); ev;
             ev = icalcomponent_get_next_component(cal, ICAL_VEVENT_COMPONENT))
            icalcomponent_add_component(out, icalcomponent_new_clone(ev));
        count++;
    }
    pim_events_free(&list);
    char *text = icalcomponent_as_ical_string_r(out);
    icalcomponent_free(out);
    if (!text)
        return -1;
    int r = pim_write_file(path, text, strlen(text));
    free(text);
    return r == 0 ? count : -1;
}
