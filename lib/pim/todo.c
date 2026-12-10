/* todo.c - libpim's reminders: to-dos (VTODO) through libical, a file each (X11e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Read: SUMMARY, DESCRIPTION, DUE (a date: all-day; a time in its zone), STATUS:COMPLETED or COMPLETED (done,
 * and when), PRIORITY.  Written as its file's VTODO changed (what libpim does not edit kept: alarms,
 * categories, RRULE ...), DTSTAMP, LAST-MODIFIED and SEQUENCE kept up; a new one is a VCALENDAR of its own.
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <libical/ical.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define PRODID "-//GemX//libpim 1.0//EN"

static icalcomponent *main_todo(icalcomponent *cal)
{
    if (icalcomponent_isa(cal) == ICAL_VTODO_COMPONENT)
        return cal;
    return icalcomponent_get_first_component(cal, ICAL_VTODO_COMPONENT);
}

static time_t local_date(struct icaltimetype t)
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

static time_t when_of(icalcomponent *cal, icalproperty *p)
{
    struct icaltimetype t = icalproperty_get_datetime_with_component(p, cal);
    const icaltimezone *z = icaltime_get_timezone(t);
    if (t.is_date || (!z && !icaltime_is_utc(t)))
        return local_date(t);
    return icaltime_as_timet_with_zone(t, z ? z : icaltimezone_get_utc_timezone());
}

static void todo_from(PimTodo *t, icalcomponent *cal, icalcomponent *td)
{
    icalproperty *p;
    memset(t, 0, sizeof(*t));
    t->ical = cal;
    snprintf(t->uid, sizeof(t->uid), "%s", icalcomponent_get_uid(td) ? icalcomponent_get_uid(td) : "");
    snprintf(t->summary, sizeof(t->summary), "%s", icalcomponent_get_summary(td) ? icalcomponent_get_summary(td) : "");
    const char *d = icalcomponent_get_description(td);
    t->description = d && *d ? strdup(d) : NULL;
    if ((p = icalcomponent_get_first_property(td, ICAL_DUE_PROPERTY))) {
        struct icaltimetype due = icalproperty_get_due(p);
        t->has_due = 1;
        t->due_allday = due.is_date;
        t->due = when_of(cal, p);
    }
    if ((p = icalcomponent_get_first_property(td, ICAL_COMPLETED_PROPERTY))) {
        t->done = 1;
        t->completed = icaltime_as_timet_with_zone(icalproperty_get_completed(p), icaltimezone_get_utc_timezone());
    }
    if ((p = icalcomponent_get_first_property(td, ICAL_STATUS_PROPERTY)) &&
        icalproperty_get_status(p) == ICAL_STATUS_COMPLETED)
        t->done = 1;
    if ((p = icalcomponent_get_first_property(td, ICAL_PRIORITY_PROPERTY)))
        t->priority = icalproperty_get_priority(p);
}

int pim_todo_parse(const char *text, PimTodo *t)
{
    icalcomponent *cal = icalparser_parse_string(text);
    icalcomponent *td = cal ? main_todo(cal) : NULL;
    if (!td) {
        if (cal)
            icalcomponent_free(cal);
        return -1;
    }
    todo_from(t, cal, td);
    return 0;
}

static void todo_row(const char *name, const char *text, size_t len, void *data)
{
    void **d = data;
    PimTodos *list = d[0];
    PimTodo t;
    (void)name, (void)len;
    if (pim_todo_parse(text, &t) != 0)
        return;
    if (list->n >= list->cap) {
        size_t nc = list->cap ? list->cap * 2 : 32;
        PimTodo *nv = realloc(list->v, nc * sizeof(PimTodo));
        if (!nv) {
            pim_todo_clear(&t);
            return;
        }
        list->v = nv;
        list->cap = nc;
    }
    list->v[list->n++] = t;
    (*(int *)d[1])++;
}

int pim_todos_load(PimTodos *list)
{
    int count = 0;
    void *d[2] = { list, &count };
    return pim_items_each(PIM_REMINDERS, ".ics", todo_row, d) < 0 ? -1 : count;
}

void pim_todo_clear(PimTodo *t)
{
    free(t->description);
    if (t->ical)
        icalcomponent_free(t->ical);
    t->description = NULL;
    t->ical = NULL;
}

void pim_todos_free(PimTodos *list)
{
    for (size_t k = 0; k < list->n; k++)
        pim_todo_clear(&list->v[k]);
    free(list->v);
    memset(list, 0, sizeof(*list));
}

static int todo_cmp(const void *a, const void *b)
{
    const PimTodo *x = a, *y = b;
    if (x->done != y->done)
        return x->done ? 1 : -1;
    if (x->done)
        return x->completed == y->completed ? strcasecmp(x->summary, y->summary) : (x->completed > y->completed ? -1 : 1);
    if (x->has_due != y->has_due)
        return x->has_due ? -1 : 1;
    if (x->has_due && x->due != y->due)
        return x->due < y->due ? -1 : 1;
    int px = x->priority ? x->priority : 10, py = y->priority ? y->priority : 10;
    if (px != py)
        return px < py ? -1 : 1;
    return strcasecmp(x->summary, y->summary);
}

void pim_todos_sort(PimTodos *list)
{
    qsort(list->v, list->n, sizeof(PimTodo), todo_cmp);
}

static void drop(icalcomponent *c, icalproperty_kind kind)
{
    icalproperty *p;
    while ((p = icalcomponent_get_first_property(c, kind))) {
        icalcomponent_remove_property(c, p);
        icalproperty_free(p);
    }
}

static void text_prop(icalcomponent *c, icalproperty_kind kind, const char *text)
{
    drop(c, kind);
    if (text && *text) {
        icalproperty *p = icalproperty_new(kind);
        icalproperty_set_value(p, icalvalue_new_text(text));
        icalcomponent_add_property(c, p);
    }
}

int pim_todo_save(PimTodo *t)
{
    icalcomponent *cal = t->ical, *td;
    icaltimezone *utc = icaltimezone_get_utc_timezone();
    struct icaltimetype now = icaltime_current_time_with_zone(utc);
    char name[220];

    if (!t->uid[0])
        pim_new_uid(t->uid, sizeof(t->uid));
    if (!cal) {
        cal = icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
        icalcomponent_add_property(cal, icalproperty_new_version("2.0"));
        icalcomponent_add_property(cal, icalproperty_new_prodid(PRODID));
        td = icalcomponent_new(ICAL_VTODO_COMPONENT);
        icalcomponent_add_property(td, icalproperty_new_uid(t->uid));
        icalcomponent_add_property(td, icalproperty_new_created(now));
        icalcomponent_add_component(cal, td);
        t->ical = cal;
    } else {
        td = main_todo(cal);
        if (!td)
            return -1;
        icalproperty *seq = icalcomponent_get_first_property(td, ICAL_SEQUENCE_PROPERTY);
        if (seq)
            icalproperty_set_sequence(seq, icalproperty_get_sequence(seq) + 1);
        else
            icalcomponent_add_property(td, icalproperty_new_sequence(1));
    }
    drop(td, ICAL_DTSTAMP_PROPERTY);
    icalcomponent_add_property(td, icalproperty_new_dtstamp(now));
    drop(td, ICAL_LASTMODIFIED_PROPERTY);
    icalcomponent_add_property(td, icalproperty_new_lastmodified(now));
    text_prop(td, ICAL_SUMMARY_PROPERTY, t->summary);
    text_prop(td, ICAL_DESCRIPTION_PROPERTY, t->description);
    drop(td, ICAL_DUE_PROPERTY);
    if (t->has_due) {
        struct icaltimetype d;
        if (t->due_allday) {
            struct tm tm;
            localtime_r(&t->due, &tm);
            d = icaltime_null_date();
            d.year = tm.tm_year + 1900;
            d.month = tm.tm_mon + 1;
            d.day = tm.tm_mday;
            d.is_date = 1;
        } else {
            d = icaltime_from_timet_with_zone(t->due, 0, utc);     /* (a due time as UTC: no zone to carry) */
        }
        icalproperty *p = icalproperty_new(ICAL_DUE_PROPERTY);
        icalproperty_set_value(p, t->due_allday ? icalvalue_new_date(d) : icalvalue_new_datetime(d));
        icalcomponent_add_property(td, p);
    }
    drop(td, ICAL_STATUS_PROPERTY);
    drop(td, ICAL_COMPLETED_PROPERTY);
    drop(td, ICAL_PERCENTCOMPLETE_PROPERTY);
    if (t->done) {
        if (!t->completed)
            t->completed = time(NULL);
        icalcomponent_add_property(td, icalproperty_new_status(ICAL_STATUS_COMPLETED));
        icalcomponent_add_property(td, icalproperty_new_completed(icaltime_from_timet_with_zone(t->completed, 0, utc)));
        icalcomponent_add_property(td, icalproperty_new_percentcomplete(100));
    } else {
        t->completed = 0;
        icalcomponent_add_property(td, icalproperty_new_status(ICAL_STATUS_NEEDSACTION));
    }
    drop(td, ICAL_PRIORITY_PROPERTY);
    if (t->priority > 0 && t->priority <= 9)
        icalcomponent_add_property(td, icalproperty_new_priority(t->priority));
    char *text = icalcomponent_as_ical_string_r(cal);
    if (!text)
        return -1;
    pim_name_of(t->uid, ".ics", name, sizeof(name));
    int r = pim_item_put(PIM_REMINDERS, name, text, strlen(text));
    free(text);
    return r;
}

int pim_todo_delete(const char *uid)
{
    char name[220];
    pim_name_of(uid, ".ics", name, sizeof(name));
    return pim_item_delete(PIM_REMINDERS, name);
}
