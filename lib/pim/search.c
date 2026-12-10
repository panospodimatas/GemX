/* search.c - one search over every item and Notes' files: pim.db's full-text index (X25b, D50)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Two tables in pim.db (user_version 2):
 *   doc     kind, name (the item's, or a note's file's), uid, title, detail, at, allday -- what a hit shows --
 *           and a note's file's mtime and size (stamp, size: indexed again when they change)
 *   search  FTS5, contentless (content='', contentless_delete=1): title and body, folded; its rowid doc's id
 * An item is indexed when it is written (store.c's pim_item_put, in its savepoint), its row and doc's gone when
 * it is deleted; a sync's NAME.conflict is not indexed.  Notes' files are looked at when a search begins.
 *
 * Folding: FTS5's unicode61 tokenizer folds case (Greek's too) and Latin's accents, not Greek's; libpim folds
 * Greek before it, the same for the index and the search: the tonos and dialytika off (ά ΐ -> α ι), capitals
 * small, the final ς a σ, combining marks (U+0300-U+036F) dropped.
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <dirent.h>
#include <limits.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#define NOTE_MAX (4u << 20)                 /* (a note's text indexed up to 4 MB) */

/* ---- text ---- */

typedef struct {
    char *s;
    size_t n, cap;
} Buf;

static void add(Buf *b, const char *s)
{
    size_t l = s ? strlen(s) : 0;
    if (!l)
        return;
    if (b->n + l + 2 > b->cap) {
        size_t nc = (b->n + l + 2) * 2;
        char *ns = realloc(b->s, nc);
        if (!ns)
            return;
        b->s = ns;
        b->cap = nc;
    }
    if (b->n)
        b->s[b->n++] = '\n';
    memcpy(b->s + b->n, s, l);
    b->n += l;
    b->s[b->n] = 0;
}

static unsigned greek(unsigned c)
{
    switch (c) {
    case 0x386: case 0x3AC: return 0x3B1;                           /* Ά ά -> α */
    case 0x388: case 0x3AD: return 0x3B5;                           /* Έ έ -> ε */
    case 0x389: case 0x3AE: return 0x3B7;                           /* Ή ή -> η */
    case 0x38A: case 0x3AF: case 0x390: case 0x3AA: case 0x3CA: return 0x3B9;   /* Ί ί ΐ Ϊ ϊ -> ι */
    case 0x38C: case 0x3CC: return 0x3BF;                           /* Ό ό -> ο */
    case 0x38E: case 0x3CD: case 0x3B0: case 0x3AB: case 0x3CB: return 0x3C5;   /* Ύ ύ ΰ Ϋ ϋ -> υ */
    case 0x38F: case 0x3CE: return 0x3C9;                           /* Ώ ώ -> ω */
    case 0x3C2: return 0x3C3;                                       /* ς -> σ */
    }
    if (c >= 0x391 && c <= 0x3A9 && c != 0x3A2)                     /* Α-Ω -> α-ω */
        return c + 0x20;
    return c;
}

/* S folded (malloc'd): UTF-8 in, UTF-8 out, never longer */
static char *fold(const char *s)
{
    size_t n = s ? strlen(s) : 0, o = 0;
    char *out = malloc(n + 1);
    const unsigned char *p = (const unsigned char *)(s ? s : "");
    if (!out)
        return NULL;
    while (*p) {
        unsigned c = *p;
        size_t len = 1;
        if (c >= 0xC0 && c < 0xE0 && (p[1] & 0xC0) == 0x80) {
            c = (c & 0x1F) << 6 | (p[1] & 0x3F);
            len = 2;
        }
        if (len == 2 && c >= 0x300 && c <= 0x36F) {                 /* (a combining mark) */
            p += 2;
            continue;
        }
        if (len == 2 && c >= 0x370 && c <= 0x3FF) {
            c = greek(c);
            out[o++] = (char)(0xC0 | c >> 6);
            out[o++] = (char)(0x80 | (c & 0x3F));
            p += 2;
            continue;
        }
        out[o++] = (char)*p++;              /* (the rest byte by byte, as it came) */
    }
    out[o] = 0;
    return out;
}

static int ends(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcmp(s + a - b, tail);
}

static void copy(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src ? src : "");
}

/* ---- doc and search ---- */

static int doc_put(const char *kind, const char *name, const char *uid, const char *title, const char *detail,
                   time_t at, int allday, long long stamp, long long size, const char *body)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    long long id = -1;
    int ok = 0;
    if (!db || sqlite3_prepare_v2(db, "INSERT INTO doc(kind, name, uid, title, detail, at, allday, stamp, size) "
                                  "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(kind, name) DO UPDATE SET "
                                  "uid = excluded.uid, title = excluded.title, detail = excluded.detail, at = excluded.at, "
                                  "allday = excluded.allday, stamp = excluded.stamp, size = excluded.size RETURNING id",
                                  -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, uid, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 4, title, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 5, detail, -1, SQLITE_STATIC);
    sqlite3_bind_int64(st, 6, (sqlite3_int64)at);
    sqlite3_bind_int(st, 7, allday);
    sqlite3_bind_int64(st, 8, stamp);
    sqlite3_bind_int64(st, 9, size);
    if (sqlite3_step(st) == SQLITE_ROW)
        id = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    if (id < 0)
        return -1;
    char *ft = fold(title), *fb = fold(body);
    if (sqlite3_prepare_v2(db, "DELETE FROM search WHERE rowid = ?", -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    if (ft && fb && sqlite3_prepare_v2(db, "INSERT INTO search(rowid, title, body) VALUES(?, ?, ?)", -1, &st, NULL) ==
        SQLITE_OK) {
        sqlite3_bind_int64(st, 1, id);
        sqlite3_bind_text(st, 2, ft, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 3, fb, -1, SQLITE_STATIC);
        ok = sqlite3_step(st) == SQLITE_DONE;
        sqlite3_finalize(st);
    }
    free(ft);
    free(fb);
    return ok ? 0 : -1;
}

void pim_unindex(const char *kind, const char *name)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    long long id = -1;
    char *uid = NULL;
    if (!db || sqlite3_prepare_v2(db, "DELETE FROM doc WHERE kind = ? AND name = ? RETURNING id, uid", -1, &st,
                                  NULL) != SQLITE_OK)
        return;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) {
        id = sqlite3_column_int64(st, 0);
        uid = strdup((const char *)sqlite3_column_text(st, 1));
    }
    sqlite3_finalize(st);
    if (id >= 0 && sqlite3_prepare_v2(db, "DELETE FROM search WHERE rowid = ?", -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_int64(st, 1, id);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    /* its links, unless another of its kind has its UID still */
    if (uid && sqlite3_prepare_v2(db, "DELETE FROM link WHERE ((a_kind = ?1 AND a_uid = ?2) OR (b_kind = ?1 AND "
                                  "b_uid = ?2)) AND NOT EXISTS (SELECT 1 FROM doc WHERE kind = ?1 AND uid = ?2)",
                                  -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 2, uid, -1, SQLITE_STATIC);
        sqlite3_step(st);
        sqlite3_finalize(st);
    }
    free(uid);
}

int pim_index_item(const char *kind, const char *name, const char *text)
{
    Buf body = { 0 };
    char uid[160] = "", title[256] = "", detail[256] = "";
    time_t at = 0;
    int allday = 0, r;

    if (ends(name, ".conflict"))
        return 0;
    if (!strcmp(kind, PIM_CALENDAR)) {
        PimEvent e;
        if (pim_event_parse(text, &e) == 0) {
            copy(uid, sizeof(uid), e.uid);
            copy(title, sizeof(title), e.summary);
            copy(detail, sizeof(detail), e.location);
            at = e.start;
            allday = e.allday;
            add(&body, e.location);
            add(&body, e.description);
            pim_event_clear(&e);
        }
    } else if (!strcmp(kind, PIM_REMINDERS)) {
        PimTodo t;
        if (pim_todo_parse(text, &t) == 0) {
            copy(uid, sizeof(uid), t.uid);
            copy(title, sizeof(title), t.summary);
            at = t.has_due ? t.due : 0;
            allday = t.has_due && t.due_allday;
            add(&body, t.description);
            pim_todo_clear(&t);
        }
    } else if (!strcmp(kind, PIM_CONTACTS)) {
        PimContacts l = { 0 };
        if (pim_vcard_parse(text, &l) > 0) {
            const PimContact *c = &l.v[0];
            copy(uid, sizeof(uid), c->uid);
            if (c->fn[0])
                copy(title, sizeof(title), c->fn);
            else if (c->given[0] || c->family[0])
                snprintf(title, sizeof(title), "%s%s%s", c->given, c->given[0] && c->family[0] ? " " : "", c->family);
            else
                copy(title, sizeof(title), c->org);
            copy(detail, sizeof(detail), c->org[0] ? c->org : c->nemail ? c->email[0].value : c->ntel ? c->tel[0].value : "");
            add(&body, c->given);
            add(&body, c->family);
            add(&body, c->org);
            add(&body, c->title);
            for (int k = 0; k < c->nemail; k++)
                add(&body, c->email[k].value);
            for (int k = 0; k < c->ntel; k++)
                add(&body, c->tel[k].value);
            for (int k = 0; k < c->nadr; k++)
                add(&body, c->adr[k].value);
            add(&body, c->note);
        }
        pim_contacts_free(&l);
    } else {
        return -1;
    }
    if (!uid[0]) {                          /* (an item with no UID: its name's, as libpim reads it) */
        const char *dot = strrchr(name, '.');
        snprintf(uid, sizeof(uid), "%.*s", (int)(dot ? (size_t)(dot - name) : strlen(name)), name);
    }
    r = doc_put(kind, name, uid, title, detail, at, allday, 0, 0, body.s ? body.s : "");
    free(body.s);
    return r;
}

static void index_row(const char *name, const char *text, size_t len, void *data)
{
    (void)len;
    pim_index_item(data, name, text);
}

void pim_index_all(void)
{
    static const char *kinds[] = { PIM_CALENDAR, PIM_CONTACTS, PIM_REMINDERS };
    for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
        pim_items_each(kinds[k], "", index_row, (void *)kinds[k]);
}

/* ---- Notes' files ---- */

const char *pim_notes_dir(void)
{
    static __thread char dir[PATH_MAX];
    const char *home = getenv("HOME");
    snprintf(dir, sizeof(dir), "%s/Documents/Notes", home && home[0] == '/' ? home : "/tmp");
    return dir;
}

/* a line of S (the first not blank from *P on), its Markdown marks at its start off: into OUT; *P after it */
static void line_of(const char **p, char *out, size_t n)
{
    const char *s = *p;
    out[0] = 0;
    while (*s) {
        const char *e = strchr(s, '\n');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        const char *b = s;
        while (b < s + l && strchr("#>-*+ \t\r", *b))
            b++;
        size_t m = (size_t)(s + l - b);
        while (m && (b[m - 1] == '\r' || b[m - 1] == ' ' || b[m - 1] == '\t'))
            m--;
        s = e ? e + 1 : s + l;
        if (m) {
            snprintf(out, n, "%.*s", (int)(m < n - 1 ? m : n - 1), b);
            break;
        }
    }
    *p = s;
}

/* the index in step with Notes' folder: each .md file new or changed since indexed again, a gone one's out */
static void notes_refresh(void)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    const char *dir = pim_notes_dir();
    DIR *d;
    struct dirent *e;
    char path[PATH_MAX];

    if (!db || sqlite3_exec(db, "SAVEPOINT notes", NULL, NULL, NULL) != SQLITE_OK)
        return;
    if ((d = opendir(dir))) {
        while ((e = readdir(d))) {
            struct stat sb;
            if (e->d_name[0] == '.' || !ends(e->d_name, ".md"))
                continue;
            snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
            if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode))
                continue;
            int same = 0;
            if (sqlite3_prepare_v2(db, "SELECT stamp, size FROM doc WHERE kind = 'notes' AND name = ?", -1, &st, NULL) ==
                SQLITE_OK) {
                sqlite3_bind_text(st, 1, e->d_name, -1, SQLITE_STATIC);
                same = sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int64(st, 0) == (sqlite3_int64)sb.st_mtime &&
                       sqlite3_column_int64(st, 1) == (sqlite3_int64)sb.st_size;
                sqlite3_finalize(st);
            }
            if (same)
                continue;
            size_t len = 0;
            char *text = sb.st_size <= (off_t)NOTE_MAX ? pim_read_file(path, &len) : NULL;
            char title[256], detail[256];
            const char *p = text ? text : "";
            /* (Notes shows a note by its file's name) */
            snprintf(title, sizeof(title), "%.*s", (int)(strlen(e->d_name) - 3), e->d_name);
            line_of(&p, detail, sizeof(detail));
            if (!strcasecmp(detail, title))         /* (a heading of its name: the line after it) */
                line_of(&p, detail, sizeof(detail));
            doc_put(PIM_NOTES, e->d_name, e->d_name, title, detail, 0, 0, (long long)sb.st_mtime,
                    (long long)sb.st_size, text ? text : "");
            free(text);
        }
        closedir(d);
    }
    /* the ones whose file is gone */
    char **gone = NULL;
    size_t ng = 0;
    if (sqlite3_prepare_v2(db, "SELECT name FROM doc WHERE kind = 'notes'", -1, &st, NULL) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            struct stat sb;
            const char *name = (const char *)sqlite3_column_text(st, 0);
            snprintf(path, sizeof(path), "%s/%s", dir, name);
            if (stat(path, &sb) == 0)
                continue;
            char **ng2 = realloc(gone, (ng + 1) * sizeof(char *));
            if (!ng2)
                break;
            gone = ng2;
            if ((gone[ng] = strdup(name)))
                ng++;
        }
        sqlite3_finalize(st);
    }
    for (size_t k = 0; k < ng; k++) {
        pim_unindex(PIM_NOTES, gone[k]);
        free(gone[k]);
    }
    free(gone);
    sqlite3_exec(db, "RELEASE notes", NULL, NULL, NULL);
}

/* ---- the search ---- */

/* TEXT as FTS5's query: each word quoted, a prefix ("pap"*), every one wanted; "" when it has none */
static char *query_of(const char *text)
{
    char *f = fold(text);
    Buf q = { 0 };
    if (!f)
        return NULL;
    for (char *s = f; *s;) {
        while (*s && !((unsigned char)*s >= 0x80 || (*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'z') ||
                       (*s >= 'A' && *s <= 'Z')))
            s++;
        char *b = s;
        while (*s && ((unsigned char)*s >= 0x80 || (*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'z') ||
                      (*s >= 'A' && *s <= 'Z')))
            s++;
        if (s > b) {
            char w[300];
            snprintf(w, sizeof(w), "\"%.*s\"*", (int)(s - b < 290 ? s - b : 290), b);
            add(&q, w);                     /* (joined by a newline, a space below: FTS5's AND) */
        }
    }
    free(f);
    for (size_t k = 0; k < q.n; k++)
        if (q.s[k] == '\n')
            q.s[k] = ' ';
    return q.s ? q.s : strdup("");
}

int pim_search(const char *text, int max, PimHit **out)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    PimHit *v = NULL;
    int n = 0;

    *out = NULL;
    if (!db)
        return -1;
    notes_refresh();
    char *q = query_of(text);
    if (!q)
        return -1;
    if (!q[0] || max <= 0) {
        free(q);
        return 0;
    }
    if (sqlite3_prepare_v2(db, "SELECT d.kind, d.uid, d.title, d.detail, d.at, d.allday FROM search "
                           "JOIN doc d ON d.id = search.rowid WHERE search MATCH ? "
                           "ORDER BY bm25(search, 4.0, 1.0), d.title LIMIT ?", -1, &st, NULL) != SQLITE_OK) {
        free(q);
        return -1;
    }
    sqlite3_bind_text(st, 1, q, -1, SQLITE_STATIC);
    sqlite3_bind_int(st, 2, max);
    if (!(v = calloc((size_t)max, sizeof(PimHit)))) {
        sqlite3_finalize(st);
        free(q);
        return -1;
    }
    while (n < max && sqlite3_step(st) == SQLITE_ROW) {
        PimHit *h = &v[n++];
        copy(h->kind, sizeof(h->kind), (const char *)sqlite3_column_text(st, 0));
        copy(h->uid, sizeof(h->uid), (const char *)sqlite3_column_text(st, 1));
        copy(h->title, sizeof(h->title), (const char *)sqlite3_column_text(st, 2));
        copy(h->detail, sizeof(h->detail), (const char *)sqlite3_column_text(st, 3));
        h->at = (time_t)sqlite3_column_int64(st, 4);
        h->allday = sqlite3_column_int(st, 5);
    }
    sqlite3_finalize(st);
    free(q);
    if (!n) {
        free(v);
        v = NULL;
    }
    *out = v;
    return n;
}

/* ---- the links (X25c) ---- */

/* the pair in its order: the smaller (kind, then UID) first, so a link is one row however it was made */
static int link_stmt(sqlite3 *db, const char *sql, const char *k1, const char *u1, const char *k2, const char *u2,
                     sqlite3_stmt **st)
{
    int c = strcmp(k1, k2);
    if (!c)
        c = strcmp(u1, u2);
    if (!c || sqlite3_prepare_v2(db, sql, -1, st, NULL) != SQLITE_OK)
        return -1;                          /* (an item with itself: no link) */
    sqlite3_bind_text(*st, 1, c < 0 ? k1 : k2, -1, SQLITE_STATIC);
    sqlite3_bind_text(*st, 2, c < 0 ? u1 : u2, -1, SQLITE_STATIC);
    sqlite3_bind_text(*st, 3, c < 0 ? k2 : k1, -1, SQLITE_STATIC);
    sqlite3_bind_text(*st, 4, c < 0 ? u2 : u1, -1, SQLITE_STATIC);
    return 0;
}

static int known(sqlite3 *db, const char *kind, const char *uid)
{
    sqlite3_stmt *st;
    int r = 0;
    if (sqlite3_prepare_v2(db, "SELECT 1 FROM doc WHERE kind = ? AND uid = ?", -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 2, uid, -1, SQLITE_STATIC);
        r = sqlite3_step(st) == SQLITE_ROW;
        sqlite3_finalize(st);
    }
    return r;
}

int pim_link(const char *kind, const char *uid, const char *kind2, const char *uid2)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    int r;
    if (!db)
        return -1;
    if (!strcmp(kind, PIM_NOTES) || !strcmp(kind2, PIM_NOTES))
        notes_refresh();                    /* (a note just written: in doc before it is linked) */
    if (!known(db, kind, uid) || !known(db, kind2, uid2) ||
        link_stmt(db, "INSERT OR IGNORE INTO link(a_kind, a_uid, b_kind, b_uid, made) VALUES (?, ?, ?, ?, ?)",
                  kind, uid, kind2, uid2, &st) != 0)
        return -1;
    sqlite3_bind_int64(st, 5, (sqlite3_int64)time(NULL));
    r = sqlite3_step(st) == SQLITE_DONE ? 0 : -1;
    sqlite3_finalize(st);
    return r;
}

int pim_unlink(const char *kind, const char *uid, const char *kind2, const char *uid2)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    int r;
    if (!db || link_stmt(db, "DELETE FROM link WHERE a_kind = ? AND a_uid = ? AND b_kind = ? AND b_uid = ?",
                         kind, uid, kind2, uid2, &st) != 0)
        return -1;
    r = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(db) > 0 ? 0 : -1;
    sqlite3_finalize(st);
    return r;
}

int pim_links(const char *kind, const char *uid, PimHit **out)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    PimHit *v = NULL;
    int n = 0, cap = 0;

    *out = NULL;
    if (!db)
        return -1;
    notes_refresh();                        /* (a note removed: its links gone) */
    if (sqlite3_prepare_v2(db, "SELECT d.kind, d.uid, d.title, d.detail, d.at, d.allday FROM "
                           "(SELECT b_kind AS k, b_uid AS u, made FROM link WHERE a_kind = ?1 AND a_uid = ?2 "
                           "UNION ALL SELECT a_kind, a_uid, made FROM link WHERE b_kind = ?1 AND b_uid = ?2) l "
                           "JOIN doc d ON d.kind = l.k AND d.uid = l.u GROUP BY d.kind, d.uid "
                           "ORDER BY min(l.made), d.title", -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, uid, -1, SQLITE_STATIC);
    while (sqlite3_step(st) == SQLITE_ROW) {
        if (n == cap) {
            PimHit *w = realloc(v, (size_t)(cap = cap ? cap * 2 : 8) * sizeof(PimHit));
            if (!w) {
                free(v);
                sqlite3_finalize(st);
                return -1;
            }
            v = w;
        }
        PimHit *h = &v[n++];
        memset(h, 0, sizeof(*h));
        copy(h->kind, sizeof(h->kind), (const char *)sqlite3_column_text(st, 0));
        copy(h->uid, sizeof(h->uid), (const char *)sqlite3_column_text(st, 1));
        copy(h->title, sizeof(h->title), (const char *)sqlite3_column_text(st, 2));
        copy(h->detail, sizeof(h->detail), (const char *)sqlite3_column_text(st, 3));
        h->at = (time_t)sqlite3_column_int64(st, 4);
        h->allday = sqlite3_column_int(st, 5);
    }
    sqlite3_finalize(st);
    *out = v;
    return n;
}
