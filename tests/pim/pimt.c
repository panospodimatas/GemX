/* pimt.c - libpim's test program for gate pim0 (X11d1): each libpim call from the command line
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   pimt zone                                  the machine's zone (pim_zone)
 *   pimt import-ics FILE | export-ics FILE     "imported N" / "exported N"
 *   pimt events FROM TO                        the occurrences in [FROM, TO) (YYYY-MM-DD, local), one a line:
 *                                              "YYYY-MM-DD HH:MM-HH:MM SUMMARY" or "YYYY-MM-DD all-day SUMMARY"
 *   pimt add-event SUMMARY START END [RRULE]   START, END "YYYY-MM-DD HH:MM" (or dates: all-day, END its last day)
 *   pimt rename-event UID SUMMARY              the event read, its summary changed, written again
 *   pimt delete-event UID
 *   pimt uid SUMMARY                           the UID of the event so named
 *   pimt import-vcf FILE | export-vcf FILE
 *   pimt contacts                              FN|given|family|org|title|emails|tels|addresses|bday|note, sorted
 *   pimt add-contact GIVEN FAMILY EMAIL TEL
 *   pimt todos                                 the reminders, sorted: "[ ] SUMMARY|DUE|PRIORITY" ("[x]" done)
 *   pimt add-todo SUMMARY [DUE [PRIORITY]]     DUE "YYYY-MM-DD" (all-day) or "YYYY-MM-DD HH:MM"; prints its UID
 *   pimt done-todo UID | undo-todo UID
 *   pimt watch SECONDS                         X25a: pim.db's version kept, another program's change waited for:
 *                                              "changed: N contacts" (then the contacts read again), or "unchanged"
 *   pimt search TEXT                           X25b: the hits, the best first: "KIND|TITLE|DETAIL|UID", one a line
 *   pimt link|unlink KIND UID KIND2 UID2       X25c: two items linked, unlinked (1 when it cannot)
 *   pimt links KIND UID                        X25c: the items linked with it, "KIND|TITLE|DETAIL|UID"
 *   pimt backup [force]                        X25d: pim.db's backup made ("made", "not due"; 1 when not made)
 */
#include "pim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static time_t when(const char *s, int *date)
{
    struct tm tm = { 0 };
    int y, mo, d, h = 0, mi = 0, n = sscanf(s, "%d-%d-%d %d:%d", &y, &mo, &d, &h, &mi);
    if (n < 3) {
        fprintf(stderr, "pimt: %s: no date\n", s);
        exit(2);
    }
    *date = n < 5;
    tm.tm_year = y - 1900;
    tm.tm_mon = mo - 1;
    tm.tm_mday = d;
    tm.tm_hour = h;
    tm.tm_min = mi;
    tm.tm_isdst = -1;
    return mktime(&tm);
}

static void hm(time_t t, char *out, size_t n, const char *fmt)
{
    struct tm tm;
    localtime_r(&t, &tm);
    strftime(out, n, fmt, &tm);
}

static void field_list(const PimField *f, int n)
{
    for (int k = 0; k < n; k++)
        printf("%s%s=%s", k ? "," : "", f[k].type, f[k].value);
}

int main(int argc, char **argv)
{
    const char *cmd = argc > 1 ? argv[1] : "";
    if (!strcmp(cmd, "zone")) {
        printf("%s\n", pim_zone());
    } else if (!strcmp(cmd, "import-ics") && argc == 3) {
        printf("imported %d\n", pim_ics_import(argv[2]));
    } else if (!strcmp(cmd, "export-ics") && argc == 3) {
        printf("exported %d\n", pim_ics_export(argv[2]));
    } else if (!strcmp(cmd, "events") && argc == 4) {
        PimEvents list = { 0 };
        PimOccurrence *o;
        int dd;
        pim_events_load(&list);
        size_t n = pim_occurrences(&list, when(argv[2], &dd), when(argv[3], &dd), &o);
        for (size_t k = 0; k < n; k++) {
            char d[16], a[8], b[8];
            hm(o[k].start, d, sizeof(d), "%Y-%m-%d");
            if (o[k].ev->allday) {
                printf("%s all-day %s\n", d, o[k].ev->summary);
            } else {
                hm(o[k].start, a, sizeof(a), "%H:%M");
                hm(o[k].end, b, sizeof(b), "%H:%M");
                printf("%s %s-%s %s\n", d, a, b, o[k].ev->summary);
            }
        }
        free(o);
        pim_events_free(&list);
    } else if (!strcmp(cmd, "add-event") && argc >= 5) {
        PimEvent e = { 0 };
        int d1, d2;
        snprintf(e.summary, sizeof(e.summary), "%s", argv[2]);
        e.start = when(argv[3], &d1);
        e.end = when(argv[4], &d2);
        e.allday = d1;
        if (e.allday)
            e.end += 86400;                 /* (END named its last day) */
        if (argc > 5)
            snprintf(e.rrule, sizeof(e.rrule), "%s", argv[5]);
        if (pim_event_save(&e) != 0)
            return 1;
        printf("%s\n", e.uid);
    } else if ((!strcmp(cmd, "rename-event") && argc == 4) || (!strcmp(cmd, "uid") && argc == 3)) {
        PimEvents list = { 0 };
        int r = 1;
        pim_events_load(&list);
        for (size_t k = 0; k < list.n; k++) {
            PimEvent *e = &list.v[k];
            if (!strcmp(cmd, "uid") ? !strcmp(e->summary, argv[2]) : !strcmp(e->uid, argv[2])) {
                if (!strcmp(cmd, "uid")) {
                    printf("%s\n", e->uid);
                    r = 0;
                } else {
                    snprintf(e->summary, sizeof(e->summary), "%s", argv[3]);
                    r = pim_event_save(e) != 0;
                }
                break;
            }
        }
        pim_events_free(&list);
        return r;
    } else if (!strcmp(cmd, "delete-event") && argc == 3) {
        return pim_event_delete(argv[2]) != 0;
    } else if (!strcmp(cmd, "todos")) {
        PimTodos list = { 0 };
        pim_todos_load(&list);
        pim_todos_sort(&list);
        for (size_t k = 0; k < list.n; k++) {
            PimTodo *t = &list.v[k];
            char due[32] = "";
            if (t->has_due)
                hm(t->due, due, sizeof(due), t->due_allday ? "%Y-%m-%d" : "%Y-%m-%d %H:%M");
            printf("[%c] %s|%s|%d\n", t->done ? 'x' : ' ', t->summary, due, t->priority);
        }
        pim_todos_free(&list);
    } else if (!strcmp(cmd, "add-todo") && argc >= 3) {
        PimTodo t;
        int date;
        memset(&t, 0, sizeof(t));
        snprintf(t.summary, sizeof(t.summary), "%s", argv[2]);
        if (argc > 3) {
            t.due = when(argv[3], &date);
            t.has_due = 1;
            t.due_allday = date;
        }
        if (argc > 4)
            t.priority = atoi(argv[4]);
        if (pim_todo_save(&t) != 0)
            return 1;
        printf("%s\n", t.uid);
        pim_todo_clear(&t);
    } else if ((!strcmp(cmd, "done-todo") || !strcmp(cmd, "undo-todo")) && argc == 3) {
        PimTodos list = { 0 };
        int r = 1;
        pim_todos_load(&list);
        for (size_t k = 0; k < list.n; k++)
            if (!strcmp(list.v[k].uid, argv[2])) {
                list.v[k].done = !strcmp(cmd, "done-todo");
                r = pim_todo_save(&list.v[k]) != 0;
            }
        pim_todos_free(&list);
        return r;
    } else if (!strcmp(cmd, "import-vcf") && argc == 3) {
        printf("imported %d\n", pim_vcf_import(argv[2]));
    } else if (!strcmp(cmd, "export-vcf") && argc == 3) {
        printf("exported %d\n", pim_vcf_export(argv[2]));
    } else if (!strcmp(cmd, "contacts")) {
        PimContacts list = { 0 };
        pim_contacts_load(&list);
        pim_contacts_sort(&list);
        for (size_t k = 0; k < list.n; k++) {
            PimContact *c = &list.v[k];
            printf("%s|%s|%s|%s|%s|", c->fn, c->given, c->family, c->org, c->title);
            field_list(c->email, c->nemail);
            printf("|");
            field_list(c->tel, c->ntel);
            printf("|");
            for (int a = 0; a < c->nadr; a++) {
                printf("%s%s=", a ? "," : "", c->adr[a].type);
                for (const char *s = c->adr[a].value; *s; s++)
                    putchar(*s == '\n' ? '/' : *s);
            }
            printf("|%s|", c->bday);
            for (const char *s = c->note ? c->note : ""; *s; s++)
                putchar(*s == '\n' ? '/' : *s);
            printf("\n");
        }
        pim_contacts_free(&list);
    } else if (!strcmp(cmd, "add-contact") && argc == 6) {
        PimContact c = { 0 };
        snprintf(c.given, sizeof(c.given), "%s", argv[2]);
        snprintf(c.family, sizeof(c.family), "%s", argv[3]);
        snprintf(c.email[0].value, sizeof(c.email[0].value), "%s", argv[4]);
        snprintf(c.tel[0].value, sizeof(c.tel[0].value), "%s", argv[5]);
        snprintf(c.tel[0].type, sizeof(c.tel[0].type), "cell");
        c.nemail = c.ntel = 1;
        if (pim_contact_save(&c) != 0)
            return 1;
        printf("%s\n", c.uid);
    } else if (!strcmp(cmd, "watch") && argc == 3) {
        long long v = pim_version();
        int secs = atoi(argv[2]);
        printf("version %lld\n", v);
        fflush(stdout);
        for (int k = 0; v >= 0 && k < secs * 10; k++) {
            struct timespec ts = { 0, 100000000 };
            nanosleep(&ts, NULL);
            if (pim_version() != v) {
                PimContacts list = { 0 };
                int n = pim_contacts_load(&list);
                pim_contacts_free(&list);
                printf("changed: %d contacts\n", n);
                return 0;
            }
        }
        printf("unchanged\n");
        return 1;
    } else if (!strcmp(cmd, "search") && argc == 3) {
        PimHit *hits;
        int n = pim_search(argv[2], 50, &hits);
        if (n < 0)
            return 1;
        for (int k = 0; k < n; k++)
            printf("%s|%s|%s|%s\n", hits[k].kind, hits[k].title, hits[k].detail, hits[k].uid);
        free(hits);
    } else if ((!strcmp(cmd, "link") || !strcmp(cmd, "unlink")) && argc == 6) {
        return (cmd[0] == 'l' ? pim_link : pim_unlink)(argv[2], argv[3], argv[4], argv[5]) == 0 ? 0 : 1;
    } else if (!strcmp(cmd, "backup")) {
        int r = pim_backup(argc > 2 && !strcmp(argv[2], "force"));
        printf("%s\n", r == 0 ? "made" : r == 1 ? "not due" : "failed");
        return r == 0 ? 0 : 1;
    } else if (!strcmp(cmd, "links") && argc == 4) {
        PimHit *hits;
        int n = pim_links(argv[2], argv[3], &hits);
        if (n < 0)
            return 1;
        for (int k = 0; k < n; k++)
            printf("%s|%s|%s|%s\n", hits[k].kind, hits[k].title, hits[k].detail, hits[k].uid);
        free(hits);
    } else {
        fprintf(stderr, "usage: pimt zone|import-ics|export-ics|events|add-event|rename-event|delete-event|uid|"
                        "import-vcf|export-vcf|contacts|add-contact|todos|add-todo|done-todo|undo-todo|watch|search|link|unlink|links|backup ...\n");
        return 2;
    }
    return 0;
}
