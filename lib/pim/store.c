/* store.c - pim.db: libpim's items in one SQLite file (X25a, D50)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ~/.local/share/gemx/pim/pim.db ($XDG_DATA_HOME/gemx/pim when set), libpim's own: one row an item, its own
 * text as CalDAV and CardDAV keep it (a VCALENDAR, a vCard), under the name its resource has on a server
 * (UID.ics, UID.vcf; a sync's conflict NAME.conflict beside it).  WAL: several programs read while one writes
 * (Calendar, Contacts, Reminders, pimsync); each sees another's changes by PRAGMA data_version (pim_version).
 *
 *   item       kind ("calendar", "contacts", "reminders"), name, text, changed (when written, UTC seconds)
 *   sync       kind, collection: the account's calendar or address book, found by the last sync
 *   sync_item  kind, href, etag, name ("-": the other kind's, remembered not fetched), hash (the text's FNV-1a
 *              when last in step)
 *
 * The first start of a person who had the folders (X11d to X24: calendar/, contacts/, reminders/, a file an
 * item, .sync each) reads them in, their sync state too; the folders stay as they were, a backup, until the
 * person removes them.  user_version 1.
 *
 * user_version 2 (X25b): doc and search, the search's (search.c); an item indexed as it is written, a version 1
 * pim.db's every item indexed when this libpim first opens it.
 *
 * user_version 3 (X25c): link, two items (or notes) linked, by kind and UID, the pair in either order; an item's
 * links gone with it (search.c).
 *
 * X25d: the first open of pim.db in a program looks at it (PRAGMA quick_check); a damaged one is set aside
 * (pim.db.damaged-STAMP, its WAL with it) and the newest backup put in its place, or a new pim.db made when there
 * is none (a sync brings back what the server has).  Then, once a day, a backup: VACUUM INTO backup/pim-DATE.db,
 * the newest seven kept.
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define SCHEMA_VERSION 3

/* each thread its own connection, closed when the thread ends: one connection's transactions are not a
 * thread's own (pimui syncs on a thread while the app saves on its main one); WAL keeps them apart */
static __thread sqlite3 *db;
static __thread char db_path[PATH_MAX];
static __thread int open_err;              /* (why the last open failed: SQLITE_NOTADB, SQLITE_CORRUPT ...) */
static pthread_key_t conn_key;
static pthread_once_t conn_once = PTHREAD_ONCE_INIT;

static void conn_end(void *p)
{
    sqlite3_close_v2(p);
}

static void conn_init(void)
{
    pthread_key_create(&conn_key, conn_end);
}

static void conn_drop(void)
{
    pthread_once(&conn_once, conn_init);
    pthread_setspecific(conn_key, NULL);
    sqlite3_close(db);
    db = NULL;
}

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

const char *pim_base(void)
{
    static __thread char base[PATH_MAX];
    const char *xdg = getenv("XDG_DATA_HOME"), *home = getenv("HOME");

    if (xdg && xdg[0] == '/')
        snprintf(base, sizeof(base), "%s/gemx/pim", xdg);
    else
        snprintf(base, sizeof(base), "%s/.local/share/gemx/pim", home && home[0] == '/' ? home : "/tmp");
    return base;
}

static int exec(const char *sql)
{
    char *err = NULL;
    if (sqlite3_exec(db, sql, NULL, NULL, &err) != SQLITE_OK) {
        fprintf(stderr, "libpim: %s: %s\n", db_path, err ? err : "?");
        sqlite3_free(err);
        return -1;
    }
    return 0;
}

static int user_version(void)
{
    sqlite3_stmt *st;
    int v = -1;
    if (sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
        v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}

/* ---- the folders before pim.db, read in once ---- */

static void import_folder(const char *kind, const char *ext)
{
    char dir[PATH_MAX];
    DIR *d;
    struct dirent *e;
    sqlite3_stmt *st;
    size_t el = strlen(ext);

    snprintf(dir, sizeof(dir), "%s/%s", pim_base(), kind);
    if (!(d = opendir(dir)))
        return;
    if (sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO item(kind, name, text, changed) VALUES(?, ?, ?, ?)", -1, &st,
                           NULL) != SQLITE_OK) {
        closedir(d);
        return;
    }
    int n = 0;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        const char *c = strstr(e->d_name, ".conflict");
        size_t base = c && !c[9] ? (size_t)(c - e->d_name) : l;     /* (NAME.ext.conflict: a sync's, kept too) */
        if (e->d_name[0] == '.' || base <= el || strncmp(e->d_name + base - el, ext, el))
            continue;
        char path[PATH_MAX];
        struct stat sb;
        size_t len = 0;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        if (stat(path, &sb) != 0 || !S_ISREG(sb.st_mode))
            continue;
        char *text = pim_read_file(path, &len);
        if (!text)
            continue;
        sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
        sqlite3_bind_text(st, 2, e->d_name, -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(st, 3, text, (int)len, SQLITE_TRANSIENT);
        sqlite3_bind_int64(st, 4, (sqlite3_int64)sb.st_mtime);
        if (sqlite3_step(st) == SQLITE_DONE)
            n++;
        sqlite3_reset(st);
        free(text);
    }
    closedir(d);
    sqlite3_finalize(st);

    /* its sync state: "collection\tURL", then "href\tetag\tfile\thash" a line */
    char path[PATH_MAX], line[4096];
    snprintf(path, sizeof(path), "%s/.sync", dir);
    FILE *f = fopen(path, "re");
    if (f) {
        sqlite3_stmt *si = NULL, *sc = NULL;
        sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO sync_item(kind, href, etag, name, hash) VALUES(?, ?, ?, ?, ?)",
                           -1, &si, NULL);
        sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO sync(kind, collection) VALUES(?, ?)", -1, &sc, NULL);
        while (si && sc && fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "collection\t", 11)) {
                sqlite3_bind_text(sc, 1, kind, -1, SQLITE_STATIC);
                sqlite3_bind_text(sc, 2, line + 11, -1, SQLITE_TRANSIENT);
                sqlite3_step(sc);
                sqlite3_reset(sc);
                continue;
            }
            char *f1 = strchr(line, '\t'), *f2 = f1 ? strchr(f1 + 1, '\t') : NULL, *f3 = f2 ? strchr(f2 + 1, '\t') : NULL;
            if (!f3)
                continue;
            *f1 = *f2 = *f3 = 0;
            sqlite3_bind_text(si, 1, kind, -1, SQLITE_STATIC);
            sqlite3_bind_text(si, 2, line, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(si, 3, f1 + 1, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(si, 4, f2 + 1, -1, SQLITE_TRANSIENT);
            sqlite3_bind_text(si, 5, f3 + 1, -1, SQLITE_TRANSIENT);
            sqlite3_step(si);
            sqlite3_reset(si);
        }
        sqlite3_finalize(si);
        sqlite3_finalize(sc);
        fclose(f);
    }
    if (n)
        fprintf(stderr, "libpim: %s: %d files read into %s (the folder kept)\n", dir, n, db_path);
}

/* ---- the database ---- */

static sqlite3 *open_db(const char *want)
{
    open_err = 0;
    if (db)                                 /* (another XDG_DATA_HOME: pimt's "elsewhere") */
        conn_drop();
    snprintf(db_path, sizeof(db_path), "%s", want);
    mkdirs(pim_base());
    if (sqlite3_open_v2(db_path, &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL) != SQLITE_OK) {
        fprintf(stderr, "libpim: %s: %s\n", db_path, db ? sqlite3_errmsg(db) : "cannot open");
        open_err = db ? sqlite3_errcode(db) : SQLITE_CANTOPEN;
        conn_drop();
        return NULL;
    }
    pthread_once(&conn_once, conn_init);
    pthread_setspecific(conn_key, db);      /* (closed when this thread ends) */
    chmod(db_path, 0600);
    sqlite3_busy_timeout(db, 10000);
    /* (FULL: a commit is on the disk when it returns, as each file was fsync'd before) */
    if (exec("PRAGMA journal_mode = WAL; PRAGMA synchronous = FULL; PRAGMA foreign_keys = ON") != 0)
        goto fail;
    if (user_version() == SCHEMA_VERSION)
        return db;
    /* made once, by the first program to get here (another waits on the lock, then finds it made) */
    if (exec("BEGIN IMMEDIATE") != 0)
        goto fail;
    int was = user_version();
    if (was == 0) {
        if (exec("CREATE TABLE IF NOT EXISTS item(id INTEGER PRIMARY KEY, kind TEXT NOT NULL, name TEXT NOT NULL, "
                 "text TEXT NOT NULL, changed INTEGER NOT NULL, UNIQUE(kind, name));"
                 "CREATE TABLE IF NOT EXISTS sync(kind TEXT PRIMARY KEY, collection TEXT NOT NULL);"
                 "CREATE TABLE IF NOT EXISTS sync_item(kind TEXT NOT NULL, href TEXT NOT NULL, etag TEXT NOT NULL, "
                 "name TEXT NOT NULL, hash TEXT NOT NULL, PRIMARY KEY(kind, href))") != 0) {
            exec("ROLLBACK");
            goto fail;
        }
        import_folder(PIM_CALENDAR, ".ics");
        import_folder(PIM_CONTACTS, ".vcf");
        import_folder(PIM_REMINDERS, ".ics");
    }
    if (was >= 0 && was < 2) {                /* (2, X25b: the search's index, every item in it) */
        if (exec("CREATE TABLE IF NOT EXISTS doc(id INTEGER PRIMARY KEY, kind TEXT NOT NULL, name TEXT NOT NULL, "
                 "uid TEXT NOT NULL, title TEXT NOT NULL, detail TEXT NOT NULL, at INTEGER NOT NULL, "
                 "allday INTEGER NOT NULL, stamp INTEGER NOT NULL, size INTEGER NOT NULL, UNIQUE(kind, name));"
                 "CREATE VIRTUAL TABLE IF NOT EXISTS search USING fts5(title, body, content='', "
                 "contentless_delete=1, tokenize='unicode61 remove_diacritics 2')") != 0) {
            exec("ROLLBACK");
            goto fail;
        }
        pim_index_all();
        exec("PRAGMA user_version = 2");
    }
    if (was >= 0 && was < 3) {                /* (3, X25c: the links) */
        if (exec("CREATE TABLE IF NOT EXISTS link(a_kind TEXT NOT NULL, a_uid TEXT NOT NULL, b_kind TEXT NOT NULL, "
                 "b_uid TEXT NOT NULL, made INTEGER NOT NULL, PRIMARY KEY(a_kind, a_uid, b_kind, b_uid)) WITHOUT ROWID;"
                 "CREATE INDEX IF NOT EXISTS link_b ON link(b_kind, b_uid);"
                 "CREATE INDEX IF NOT EXISTS doc_uid ON doc(kind, uid)") != 0) {
            exec("ROLLBACK");
            goto fail;
        }
        exec("PRAGMA user_version = 3");
    }
    if (user_version() != SCHEMA_VERSION) {
        fprintf(stderr, "libpim: %s: version %d, this libpim knows %d\n", db_path, user_version(), SCHEMA_VERSION);
        exec("ROLLBACK");
        goto fail;
    }
    if (exec("COMMIT") != 0)
        goto fail;
    return db;
fail:
    open_err = sqlite3_errcode(db);
    conn_drop();
    return NULL;
}

/* ---- damaged: set aside, the backup in its place (X25d) ---- */

static pthread_mutex_t first_mu = PTHREAD_MUTEX_INITIALIZER;
static char first_seen[PATH_MAX];           /* the pim.db this program has looked at */
static char repaired_aside[PATH_MAX + 64], repaired_from[PATH_MAX + 32];
static int repaired;

static int healthy(void)
{
    sqlite3_stmt *st;
    int ok = 0;
    if (sqlite3_prepare_v2(db, "PRAGMA quick_check(1)", -1, &st, NULL) == SQLITE_OK) {
        ok = sqlite3_step(st) == SQLITE_ROW && sqlite3_column_text(st, 0) &&
             !strcmp((const char *)sqlite3_column_text(st, 0), "ok");
        sqlite3_finalize(st);
    }
    return ok;
}

/* the newest backup's path into OUT (their names sort by their dates): 1, 0 none */
static int newest_backup(char *out, size_t n)
{
    char dir[PATH_MAX], best[256] = "";
    DIR *d;
    struct dirent *e;
    snprintf(dir, sizeof(dir), "%s/backup", pim_base());
    if (!(d = opendir(dir)))
        return 0;
    while ((e = readdir(d)))
        if (!strncmp(e->d_name, "pim-", 4) && strlen(e->d_name) > 7 &&
            !strcmp(e->d_name + strlen(e->d_name) - 3, ".db") && strcmp(e->d_name, best) > 0)
            snprintf(best, sizeof(best), "%s", e->d_name);
    closedir(d);
    if (!best[0])
        return 0;
    snprintf(out, n, "%s/%s", dir, best);
    return 1;
}

static int sync_fd(int fd)
{
    int r = fsync(fd);
    return close(fd) == 0 && r == 0 ? 0 : -1;
}

static int copy_file(const char *from, const char *to)
{
    char buf[65536];
    ssize_t k;
    int in = open(from, O_RDONLY | O_CLOEXEC), out, r = 0;
    if (in < 0)
        return -1;
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (out < 0) {
        close(in);
        return -1;
    }
    while ((k = read(in, buf, sizeof(buf))) > 0)
        if (write(out, buf, (size_t)k) != k) {
            r = -1;
            break;
        }
    if (k < 0)
        r = -1;
    close(in);
    return sync_fd(out) == 0 ? r : -1;
}

/* PATH set aside, its WAL with it; the newest backup (USE_BACKUP) in its place */
static void repair(const char *path, int use_backup)
{
    char stamp[32], aside[PATH_MAX + 64], from[PATH_MAX] = "", tmp[PATH_MAX + 16], a[PATH_MAX + 80], b[PATH_MAX + 16];
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
    snprintf(aside, sizeof(aside), "%s.damaged-%s", path, stamp);
    for (int k = 2; access(aside, F_OK) == 0 && k < 100; k++)   /* (two in a second: neither lost) */
        snprintf(aside, sizeof(aside), "%s.damaged-%s-%d", path, stamp, k);
    if (rename(path, aside) != 0) {
        fprintf(stderr, "libpim: %s is damaged and cannot be set aside: %s\n", path, strerror(errno));
        return;
    }
    snprintf(a, sizeof(a), "%s-wal", aside);
    snprintf(b, sizeof(b), "%s-wal", path);
    rename(b, a);
    snprintf(b, sizeof(b), "%s-shm", path);
    unlink(b);
    if (use_backup && newest_backup(from, sizeof(from))) {
        snprintf(tmp, sizeof(tmp), "%s.restore", path);
        if (copy_file(from, tmp) != 0 || rename(tmp, path) != 0) {
            unlink(tmp);
            from[0] = 0;
        }
    } else {
        from[0] = 0;
    }
    if (from[0])
        fprintf(stderr, "libpim: %s was damaged: kept as %s; the backup %s put in its place\n", path, aside, from);
    else
        fprintf(stderr, "libpim: %s was damaged: kept as %s; a new one made (no backup)\n", path, aside);
    if (!repaired) {                        /* (the first: what the program tells) */
        snprintf(repaired_aside, sizeof(repaired_aside), "%s", aside);
        snprintf(repaired_from, sizeof(repaired_from), "%s", from);
        repaired = 1;
    }
}

sqlite3 *pim_db(void)
{
    char want[PATH_MAX];
    sqlite3 *d;

    snprintf(want, sizeof(want), "%s/pim.db", pim_base());
    if (db && !strcmp(want, db_path))
        return db;
    pthread_mutex_lock(&first_mu);
    if (!strcmp(first_seen, want)) {        /* (looked at already: another thread's connection) */
        pthread_mutex_unlock(&first_mu);
        return open_db(want);
    }
    d = open_db(want);
    /* damaged: set aside and the backup in its place; that one damaged too, a new pim.db */
    for (int round = 0; round < 2; round++) {
        int bad = d ? !healthy() : (open_err & 0xff) == SQLITE_NOTADB || (open_err & 0xff) == SQLITE_CORRUPT;
        if (!bad)
            break;
        if (d)
            conn_drop();
        repair(want, round == 0);
        d = open_db(want);
    }
    snprintf(first_seen, sizeof(first_seen), "%s", want);
    pthread_mutex_unlock(&first_mu);
    if (d)
        pim_backup(0);                      /* (once a day) */
    return d;
}

int pim_repaired(const char **aside, const char **from)
{
    if (!repaired)
        return 0;
    if (aside)
        *aside = repaired_aside;
    if (from)
        *from = repaired_from;
    return 1;
}

/* ---- the backup (X25d) ---- */

#define BACKUPS 7

static int by_name_down(const void *a, const void *b)
{
    return strcmp(*(char *const *)b, *(char *const *)a);
}

int pim_backup(int force)
{
    char dir[PATH_MAX], newest[PATH_MAX], name[32], path[PATH_MAX + 40], tmp[PATH_MAX + 64];
    struct stat sb;
    sqlite3_stmt *st;
    time_t now = time(NULL);
    struct tm tm;
    int r, fd;

    if (!pim_db())
        return -1;
    snprintf(dir, sizeof(dir), "%s/backup", pim_base());
    if (mkdirs(dir) != 0)
        return -1;
    if (!force && newest_backup(newest, sizeof(newest)) && stat(newest, &sb) == 0 && now - sb.st_mtime < 24 * 3600 &&
        sb.st_mtime <= now)
        return 1;                           /* (not due: one made in the last day) */
    localtime_r(&now, &tm);
    strftime(name, sizeof(name), "pim-%Y-%m-%d.db", &tm);
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    snprintf(tmp, sizeof(tmp), "%s/.pim-%ld.tmp", dir, (long)getpid());
    unlink(tmp);
    if (sqlite3_prepare_v2(db, "VACUUM INTO ?", -1, &st, NULL) != SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, tmp, -1, SQLITE_STATIC);
    r = sqlite3_step(st) == SQLITE_DONE ? 0 : -1;
    sqlite3_finalize(st);
    if (r != 0) {
        fprintf(stderr, "libpim: %s: %s\n", tmp, sqlite3_errmsg(db));
        unlink(tmp);
        return -1;
    }
    chmod(tmp, 0600);
    if ((fd = open(tmp, O_RDONLY | O_CLOEXEC)) < 0 || sync_fd(fd) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    if ((fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0)
        sync_fd(fd);
    /* the newest seven kept */
    DIR *d = opendir(dir);
    char *names[256];
    int n = 0;
    struct dirent *e;
    while (d && (e = readdir(d)) && n < 256)
        if (!strncmp(e->d_name, "pim-", 4) && strlen(e->d_name) > 7 &&
            !strcmp(e->d_name + strlen(e->d_name) - 3, ".db"))
            names[n++] = strdup(e->d_name);
    if (d)
        closedir(d);
    qsort(names, (size_t)n, sizeof(names[0]), by_name_down);
    for (int k = 0; k < n; k++) {
        if (k >= BACKUPS && names[k]) {
            snprintf(path, sizeof(path), "%s/%s", dir, names[k]);
            unlink(path);
        }
        free(names[k]);
    }
    return 0;
}

long long pim_version(void)
{
    sqlite3_stmt *st;
    long long v = -1;
    if (!pim_db())
        return -1;
    if (sqlite3_prepare_v2(db, "PRAGMA data_version", -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
        v = sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    return v;
}

int pim_tx(int begin)
{
    if (!pim_db())
        return -1;
    return exec(begin > 0 ? "BEGIN IMMEDIATE" : begin == 0 ? "COMMIT" : "ROLLBACK");
}

/* ---- items ---- */

void pim_name_of(const char *uid, const char *ext, char *name, size_t n)
{
    size_t k = 0;
    if (n < 2)
        return;
    for (const char *s = uid; *s && k < n - 1 && k < 199; s++)
        name[k++] = ((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
                     strchr("._-@", *s)) ? *s : '_';
    name[k] = 0;
    if (!k || name[0] == '.')
        name[0] = '_', name[k ? k : 1] = 0;
    snprintf(name + strlen(name), n - strlen(name), "%s", ext);
}

char *pim_item_get(const char *kind, const char *name, size_t *len)
{
    sqlite3_stmt *st;
    char *out = NULL;
    if (!pim_db() || sqlite3_prepare_v2(db, "SELECT text FROM item WHERE kind = ? AND name = ?", -1, &st, NULL) != SQLITE_OK)
        return NULL;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *t = sqlite3_column_text(st, 0);
        int n = sqlite3_column_bytes(st, 0);
        if ((out = malloc((size_t)n + 1))) {
            memcpy(out, t ? (const char *)t : "", (size_t)n);
            out[n] = 0;
            if (len)
                *len = (size_t)n;
        }
    }
    sqlite3_finalize(st);
    return out;
}

int pim_item_put(const char *kind, const char *name, const char *text, size_t len)
{
    sqlite3_stmt *st;
    int r = -1;
    if (!pim_db() || exec("SAVEPOINT put") != 0)
        return -1;
    if (sqlite3_prepare_v2(db, "INSERT INTO item(kind, name, text, changed) VALUES(?, ?, ?, ?) "
                           "ON CONFLICT(kind, name) DO UPDATE SET text = excluded.text, "
                           "changed = excluded.changed", -1, &st, NULL) != SQLITE_OK) {
        exec("ROLLBACK TO put; RELEASE put");
        return -1;
    }
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 3, text, (int)len, SQLITE_STATIC);
    sqlite3_bind_int64(st, 4, (sqlite3_int64)time(NULL));
    if (sqlite3_step(st) == SQLITE_DONE)
        r = 0;
    else
        fprintf(stderr, "libpim: %s %s: %s\n", kind, name, sqlite3_errmsg(db));
    sqlite3_finalize(st);
    /* (the text NUL-ended for the parsers: TEXT may not be) */
    char *s = r == 0 ? strndup(text, len) : NULL;
    if (r == 0 && (!s || pim_index_item(kind, name, s) != 0))
        fprintf(stderr, "libpim: %s %s: not indexed for the search\n", kind, name);
    free(s);
    exec(r == 0 ? "RELEASE put" : "ROLLBACK TO put; RELEASE put");
    return r;
}

int pim_item_delete(const char *kind, const char *name)
{
    sqlite3_stmt *st;
    int r = -1;
    if (!pim_db() || exec("SAVEPOINT del") != 0)       /* (the item and its index rows together) */
        return -1;
    if (sqlite3_prepare_v2(db, "DELETE FROM item WHERE kind = ? AND name = ?", -1, &st, NULL) != SQLITE_OK) {
        exec("ROLLBACK TO del; RELEASE del");
        return -1;
    }
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    sqlite3_bind_text(st, 2, name, -1, SQLITE_STATIC);
    if (sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(db) > 0)
        r = 0;
    sqlite3_finalize(st);
    if (r == 0)
        pim_unindex(kind, name);
    exec("RELEASE del");
    return r;
}

int pim_items_each(const char *kind, const char *ext, void (*fn)(const char *name, const char *text, size_t len,
                   void *data), void *data)
{
    sqlite3_stmt *st;
    int n = 0;
    size_t el = strlen(ext);
    if (!pim_db() || sqlite3_prepare_v2(db, "SELECT name, text FROM item WHERE kind = ? ORDER BY name", -1, &st, NULL) !=
        SQLITE_OK)
        return -1;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    while (sqlite3_step(st) == SQLITE_ROW) {
        const char *name = (const char *)sqlite3_column_text(st, 0);
        size_t l = name ? strlen(name) : 0;
        if (!name || l <= el || strcmp(name + l - el, ext))
            continue;                       /* (a conflict NAME.ext.conflict: not an item) */
        const char *text = (const char *)sqlite3_column_text(st, 1);
        fn(name, text ? text : "", (size_t)sqlite3_column_bytes(st, 1), data);
        n++;
    }
    sqlite3_finalize(st);
    return n;
}

static void add_name(const char *name, const char *text, size_t len, void *data)
{
    struct { char **v; size_t n, cap; } *l = data;
    (void)text, (void)len;
    if (l->n + 2 > l->cap) {
        char **nv = realloc(l->v, (l->cap = l->cap ? l->cap * 2 : 64) * sizeof(char *));
        if (!nv)
            return;
        l->v = nv;
    }
    if ((l->v[l->n] = strdup(name)))
        l->n++;
}

char **pim_items(const char *kind, const char *ext)
{
    struct { char **v; size_t n, cap; } l = { 0 };
    pim_items_each(kind, ext, add_name, &l);
    if (!l.v)
        return calloc(1, sizeof(char *));
    l.v[l.n] = NULL;
    return l.v;
}
