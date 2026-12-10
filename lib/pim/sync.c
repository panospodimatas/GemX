/* sync.c - libpim's CalDAV and CardDAV sync over libcurl, the answers read by libxml2 (X11d4)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * pim.h says what it does.  How:
 *   - the collection found once (RFC 6764 and RFC 4791/6352): the account's address, or its host's
 *     /.well-known/caldav (carddav) when it names no path; PROPFIND for its resourcetype, the principal
 *     (current-user-principal) and the home set (calendar-home-set, addressbook-home-set); the home's members,
 *     the first calendar that holds events (an address book); remembered in pim.db's sync (X25a; before it,
 *     the folder's .sync file);
 *   - each sync: PROPFIND Depth 1 for the members' ETags; pim.db's sync_item rows (href, ETag, the item's name,
 *     its text's FNV-1a hash when last in step) compared with them and with the items: GET, PUT (If-Match the
 *     ETag known, or If-None-Match * for a new one), DELETE (If-Match); ETags a PUT did not return read again
 *     at the end;
 *   - redirects followed here, the password sent on only to the same host or over https; no more than five;
 *   - one sync of a kind at a time (flock on .sync-KIND.lock beside pim.db); no transaction held over the
 *     network: each item its own commit, the state one at the end.
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <curl/curl.h>
#include <errno.h>
#include <fcntl.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <sqlite3.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#define URL_MAX 1024

/* ---- the account ---- */

static void config_path(const char *kind, char *path, size_t n, int make)
{
    const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    char dir[PATH_MAX];
    if (xdg && xdg[0] == '/')
        snprintf(dir, sizeof(dir), "%s/gemx/pim", xdg);
    else
        snprintf(dir, sizeof(dir), "%s/.config/gemx/pim", home && home[0] == '/' ? home : "/tmp");
    if (make) {
        char p[PATH_MAX];
        snprintf(p, sizeof(p), "%s", dir);
        for (char *s = p + 1; *s; s++)
            if (*s == '/') {
                *s = 0;
                mkdir(p, 0700);
                *s = '/';
            }
        mkdir(p, 0700);
    }
    snprintf(path, n, "%s/%s.inf", dir, kind);
}

int pim_account_load(const char *kind, PimAccount *a)
{
    char path[PATH_MAX], line[1024];
    FILE *f;
    memset(a, 0, sizeof(*a));
    config_path(kind, path, sizeof(path), 0);
    f = fopen(path, "re");
    if (!f)
        return -1;
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '='), *v, *e;
        if (line[0] == '#' || !eq)
            continue;
        *eq = 0;
        for (e = eq; e > line && (e[-1] == ' ' || e[-1] == '\t'); e--)
            e[-1] = 0;
        v = eq + 1;
        while (*v == ' ' || *v == '\t')
            v++;
        v[strcspn(v, "\r\n")] = 0;
        if (!strcmp(line, "url"))
            snprintf(a->url, sizeof(a->url), "%s", v);
        else if (!strcmp(line, "user"))
            snprintf(a->user, sizeof(a->user), "%s", v);
        else if (!strcmp(line, "password"))
            snprintf(a->password, sizeof(a->password), "%s", v);
    }
    fclose(f);
    return a->url[0] ? 0 : -1;
}

int pim_account_save(const char *kind, const PimAccount *a)
{
    char path[PATH_MAX], *text;
    config_path(kind, path, sizeof(path), 1);
    if (asprintf(&text, "# libpim's %s account (Calendar's, Contacts'): CalDAV/CardDAV\nurl = %s\nuser = %s\n"
                        "password = %s\n", kind, a->url, a->user, a->password) < 0)
        return -1;
    int r = pim_write_file(path, text, strlen(text));         /* (0600) */
    free(text);
    return r;
}

int pim_account_delete(const char *kind)
{
    char path[PATH_MAX];
    config_path(kind, path, sizeof(path), 0);
    return unlink(path) == 0 || errno == ENOENT ? 0 : -1;
}

/* ---- HTTP ---- */

typedef struct {
    char *body;
    size_t n;
    long status;
    char etag[256];
    char location[URL_MAX];
    char url[URL_MAX];                  /* where the answer came from (after redirects) */
} Resp;

static size_t on_body(char *p, size_t size, size_t nmemb, void *data)
{
    Resp *r = data;
    size_t n = size * nmemb;
    if (r->n + n > (64u << 20))
        return 0;
    char *b = realloc(r->body, r->n + n + 1);
    if (!b)
        return 0;
    r->body = b;
    memcpy(r->body + r->n, p, n);
    r->n += n;
    r->body[r->n] = 0;
    return n;
}

static void header_value(const char *line, size_t n, char *out, size_t outn)
{
    const char *c = memchr(line, ':', n);
    if (!c)
        return;
    c++;
    while (c < line + n && (*c == ' ' || *c == '\t'))
        c++;
    size_t l = (size_t)(line + n - c);
    while (l && (c[l - 1] == '\r' || c[l - 1] == '\n' || c[l - 1] == ' '))
        l--;
    snprintf(out, outn, "%.*s", (int)l, c);
}

static size_t on_header(char *p, size_t size, size_t nmemb, void *data)
{
    Resp *r = data;
    size_t n = size * nmemb;
    if (n > 5 && !strncasecmp(p, "ETag:", 5))
        header_value(p, n, r->etag, sizeof(r->etag));
    else if (n > 9 && !strncasecmp(p, "Location:", 9))
        header_value(p, n, r->location, sizeof(r->location));
    return n;
}

/* the scheme and host of URL (with its port), e.g. "https://example.com:8443" */
static void origin_of(const char *url, char *out, size_t n)
{
    const char *s = strstr(url, "://");
    const char *e = s ? strchr(s + 3, '/') : NULL;
    snprintf(out, n, "%.*s", (int)(e ? (size_t)(e - url) : strlen(url)), url);
}

/* HREF (absolute, a path, or relative) against BASE */
static void resolve(const char *base, const char *href, char *out, size_t n)
{
    if (!strncasecmp(href, "http://", 7) || !strncasecmp(href, "https://", 8)) {
        snprintf(out, n, "%s", href);
    } else if (href[0] == '/') {
        char o[URL_MAX];
        origin_of(base, o, sizeof(o));
        snprintf(out, n, "%s%s", o, href);
    } else {
        char b[URL_MAX];
        snprintf(b, sizeof(b), "%s", base);
        char *q = strchr(b, '?');
        if (q)
            *q = 0;
        char *sl = strrchr(b, '/');
        if (sl && sl > strstr(b, "://") + 2)
            sl[1] = 0;
        snprintf(out, n, "%s%s", b, href);
    }
}

/* one request, redirects followed (the password on only to the same origin, or to https): 0, or -1 with ERR */
static int http(const PimAccount *a, const char *method, const char *url, int depth, const char *ctype,
                const char *body, const char *if_match, int if_none, Resp *r, char *err, size_t errn)
{
    char cur[URL_MAX], first[URL_MAX];
    int creds = 1;
    snprintf(cur, sizeof(cur), "%s", url);
    origin_of(url, first, sizeof(first));
    for (int hop = 0; hop < 6; hop++) {
        CURL *c = curl_easy_init();
        struct curl_slist *h = NULL;
        char line[400];
        CURLcode rc;
        free(r->body);
        memset(r, 0, sizeof(*r));
        if (!c) {
            snprintf(err, errn, "no curl");
            return -1;
        }
        curl_easy_setopt(c, CURLOPT_URL, cur);
        curl_easy_setopt(c, CURLOPT_CUSTOMREQUEST, method);
        curl_easy_setopt(c, CURLOPT_USERAGENT, "GemX libpim/1.0");
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
        curl_easy_setopt(c, CURLOPT_TIMEOUT, 120L);
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body);
        curl_easy_setopt(c, CURLOPT_WRITEDATA, r);
        curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, on_header);
        curl_easy_setopt(c, CURLOPT_HEADERDATA, r);
        if (creds && a->user[0]) {
            curl_easy_setopt(c, CURLOPT_USERNAME, a->user);
            curl_easy_setopt(c, CURLOPT_PASSWORD, a->password);
            curl_easy_setopt(c, CURLOPT_HTTPAUTH, (long)CURLAUTH_BASIC);  /* (at once: no round trip to be asked) */
        }
        if (!strcmp(method, "HEAD"))
            curl_easy_setopt(c, CURLOPT_NOBODY, 1L);
        if (body) {
            curl_easy_setopt(c, CURLOPT_POSTFIELDS, body);
            curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
        }
        if (depth >= 0) {
            snprintf(line, sizeof(line), "Depth: %d", depth);
            h = curl_slist_append(h, line);
        }
        if (ctype) {
            snprintf(line, sizeof(line), "Content-Type: %s", ctype);
            h = curl_slist_append(h, line);
        }
        if (if_match && *if_match) {
            snprintf(line, sizeof(line), "If-Match: %s", if_match);
            h = curl_slist_append(h, line);
        }
        if (if_none)
            h = curl_slist_append(h, "If-None-Match: *");
        h = curl_slist_append(h, "Expect:");
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
        rc = curl_easy_perform(c);
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r->status);
        curl_slist_free_all(h);
        curl_easy_cleanup(c);
        snprintf(r->url, sizeof(r->url), "%s", cur);
        if (rc != CURLE_OK) {
            snprintf(err, errn, "%s: %s", cur, curl_easy_strerror(rc));
            return -1;
        }
        if (r->status >= 300 && r->status < 400 && r->status != 304 && r->location[0]) {
            char next[URL_MAX], o[URL_MAX];
            resolve(cur, r->location, next, sizeof(next));
            origin_of(next, o, sizeof(o));
            /* the password goes on to the same origin, or to another over https only */
            creds = !strcasecmp(o, first) || !strncasecmp(next, "https://", 8);
            snprintf(cur, sizeof(cur), "%s", next);
            continue;
        }
        return 0;
    }
    snprintf(err, errn, "%s: too many redirects", url);
    return -1;
}

/* ---- WebDAV's multistatus ---- */

typedef struct {
    char href[URL_MAX];             /* absolute */
    char etag[256];
    int collection, calendar, addressbook, events, todos, comps_known;
    char principal[URL_MAX], cal_home[URL_MAX], book_home[URL_MAX];
} DavItem;

typedef struct {
    DavItem *v;
    size_t n, cap;
} DavList;

static int is(const xmlNode *n, const char *name)
{
    return n->type == XML_ELEMENT_NODE && !strcmp((const char *)n->name, name);
}

static void text_of(const xmlNode *n, char *out, size_t size)
{
    xmlChar *t = xmlNodeGetContent(n);
    const char *s = t ? (const char *)t : "";
    while (*s == ' ' || *s == '\n' || *s == '\r' || *s == '\t')
        s++;
    snprintf(out, size, "%s", s);
    size_t l = strlen(out);
    while (l && (out[l - 1] == ' ' || out[l - 1] == '\n' || out[l - 1] == '\r' || out[l - 1] == '\t'))
        out[--l] = 0;
    xmlFree(t);
}

static void href_in(const xmlNode *n, const char *base, char *out, size_t size)
{
    for (const xmlNode *c = n->children; c; c = c->next)
        if (is(c, "href")) {
            char h[URL_MAX];
            text_of(c, h, sizeof(h));
            resolve(base, h, out, size);
            return;
        }
}

static void props(DavItem *it, const xmlNode *prop, const char *base)
{
    for (const xmlNode *p = prop->children; p; p = p->next) {
        if (is(p, "getetag")) {
            text_of(p, it->etag, sizeof(it->etag));
        } else if (is(p, "resourcetype")) {
            for (const xmlNode *t = p->children; t; t = t->next) {
                it->collection |= is(t, "collection");
                it->calendar |= is(t, "calendar");
                it->addressbook |= is(t, "addressbook");
            }
        } else if (is(p, "current-user-principal")) {
            href_in(p, base, it->principal, sizeof(it->principal));
        } else if (is(p, "calendar-home-set")) {
            href_in(p, base, it->cal_home, sizeof(it->cal_home));
        } else if (is(p, "addressbook-home-set")) {
            href_in(p, base, it->book_home, sizeof(it->book_home));
        } else if (is(p, "supported-calendar-component-set")) {
            it->comps_known = 1;
            for (const xmlNode *t = p->children; t; t = t->next)
                if (is(t, "comp")) {
                    xmlChar *nm = xmlGetProp(t, (const xmlChar *)"name");
                    if (nm && !strcasecmp((const char *)nm, "VEVENT"))
                        it->events = 1;
                    if (nm && !strcasecmp((const char *)nm, "VTODO"))
                        it->todos = 1;
                    xmlFree(nm);
                }
        }
    }
}

static int multistatus(const Resp *r, DavList *out, char *err, size_t errn)
{
    if (r->status != 207) {
        snprintf(err, errn, "%s: PROPFIND answered %ld", r->url, r->status);
        return -1;
    }
    xmlDoc *doc = xmlReadMemory(r->body ? r->body : "", (int)r->n, r->url, NULL,
                                XML_PARSE_NONET | XML_PARSE_NOBLANKS | XML_PARSE_NOERROR | XML_PARSE_NOWARNING);
    xmlNode *root = doc ? xmlDocGetRootElement(doc) : NULL;
    if (!root || !is(root, "multistatus")) {
        snprintf(err, errn, "%s: no multistatus", r->url);
        if (doc)
            xmlFreeDoc(doc);
        return -1;
    }
    for (xmlNode *resp = root->children; resp; resp = resp->next) {
        if (!is(resp, "response"))
            continue;
        DavItem it;
        memset(&it, 0, sizeof(it));
        href_in(resp, r->url, it.href, sizeof(it.href));
        for (xmlNode *ps = resp->children; ps; ps = ps->next) {
            if (!is(ps, "propstat"))
                continue;
            char status[128] = "";
            for (xmlNode *s = ps->children; s; s = s->next)
                if (is(s, "status"))
                    text_of(s, status, sizeof(status));
            if (!strstr(status, " 200"))
                continue;
            for (xmlNode *pr = ps->children; pr; pr = pr->next)
                if (is(pr, "prop"))
                    props(&it, pr, r->url);
        }
        if (!it.href[0])
            continue;
        if (out->n >= out->cap) {
            size_t nc = out->cap ? out->cap * 2 : 64;
            DavItem *nv = realloc(out->v, nc * sizeof(DavItem));
            if (!nv)
                break;
            out->v = nv;
            out->cap = nc;
        }
        out->v[out->n++] = it;
    }
    xmlFreeDoc(doc);
    return 0;
}

static int hexd(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* the path of URL, percent-decoded, for comparing two addresses written differently */
static void path_key(const char *url, char *out, size_t n)
{
    const char *s = strstr(url, "://");
    s = s ? strchr(s + 3, '/') : url;
    if (!s)
        s = "/";
    size_t k = 0;
    for (; *s && *s != '?' && k < n - 1; s++) {
        int h = s[0] == '%' && s[1] ? hexd(s[1]) : -1, l = h >= 0 && s[2] ? hexd(s[2]) : -1;
        if (h >= 0 && l >= 0) {
            out[k++] = (char)(h * 16 + l);
            s += 2;
        } else {
            out[k++] = *s;
        }
    }
    while (k > 1 && out[k - 1] == '/')
        k--;
    out[k] = 0;
}

static int same_url(const char *a, const char *b)
{
    char x[URL_MAX], y[URL_MAX];
    path_key(a, x, sizeof(x));
    path_key(b, y, sizeof(y));
    return !strcmp(x, y);
}

static int propfind(const PimAccount *a, const char *url, int depth, const char *body, DavList *out, char *url_out,
                    char *err, size_t errn)
{
    Resp r = { 0 };
    int rc = http(a, "PROPFIND", url, depth, "application/xml; charset=utf-8", body, NULL, 0, &r, err, errn);
    if (rc == 0 && (r.status == 401 || r.status == 403)) {
        snprintf(err, errn, "%s: the server refused the name or password (%ld)", url, r.status);
        rc = -1;
    } else if (rc == 0) {
        rc = multistatus(&r, out, err, errn);
        if (url_out)
            snprintf(url_out, URL_MAX, "%s", r.url);
    }
    free(r.body);
    return rc;
}

#define PF_HEAD "<?xml version=\"1.0\" encoding=\"utf-8\"?><d:propfind xmlns:d=\"DAV:\" " \
                "xmlns:c=\"urn:ietf:params:xml:ns:caldav\" xmlns:a=\"urn:ietf:params:xml:ns:carddav\"><d:prop>"
#define PF_TAIL "</d:prop></d:propfind>"

/* the collection of KIND from the account's address */
static int discover(const PimAccount *a, int cal, int todos, char *coll, char *err, size_t errn)
{
    const char *home_prop = cal ? "<c:calendar-home-set/>" : "<a:addressbook-home-set/>";
    char body[512], start[URL_MAX], at[URL_MAX], home[URL_MAX] = "";
    DavList l = { 0 };
    snprintf(body, sizeof(body), PF_HEAD "<d:resourcetype/><d:current-user-principal/>%s" PF_TAIL, home_prop);
    /* no path: the host's .well-known first (RFC 6764) */
    const char *p = strstr(a->url, "://");
    p = p ? strchr(p + 3, '/') : NULL;
    if (!p || !strcmp(p, "/"))
        snprintf(start, sizeof(start), "%.*s/.well-known/%s", (int)(p ? (size_t)(p - a->url) : strlen(a->url)),
                 a->url, cal ? "caldav" : "carddav");
    else
        snprintf(start, sizeof(start), "%s", a->url);
    if (propfind(a, start, 0, body, &l, at, err, errn) != 0) {
        if (strcmp(start, a->url) == 0 || strstr(err, "refused"))
            goto fail;
        l.n = 0;
        if (propfind(a, a->url, 0, body, &l, at, err, errn) != 0)
            goto fail;
    }
    for (size_t k = 0; k < l.n; k++) {
        DavItem *it = &l.v[k];
        if ((cal && it->calendar) || (!cal && it->addressbook)) {
            snprintf(coll, URL_MAX, "%s", it->href);
            goto done;
        }
        const char *h = cal ? it->cal_home : it->book_home;
        if (h[0])
            snprintf(home, sizeof(home), "%s", h);
        else if (it->principal[0] && !home[0]) {
            DavList pl = { 0 };
            char b2[256];
            snprintf(b2, sizeof(b2), PF_HEAD "%s" PF_TAIL, home_prop);
            if (propfind(a, it->principal, 0, b2, &pl, NULL, err, errn) == 0)
                for (size_t j = 0; j < pl.n; j++) {
                    const char *ph = cal ? pl.v[j].cal_home : pl.v[j].book_home;
                    if (ph[0])
                        snprintf(home, sizeof(home), "%s", ph);
                }
            free(pl.v);
        }
    }
    if (!home[0]) {
        snprintf(err, errn, "%s: no %s found there", a->url, cal ? "calendar" : "address book");
        goto fail;
    }
    l.n = 0;
    snprintf(body, sizeof(body), PF_HEAD "<d:resourcetype/><d:displayname/>%s" PF_TAIL,
             cal ? "<c:supported-calendar-component-set/>" : "");
    if (propfind(a, home, 1, body, &l, NULL, err, errn) != 0)
        goto fail;
    /* the calendar of events (of to-dos: one of them alone first, as iCloud's Reminders), the address book */
    for (int pass = 0; pass < 2; pass++)
        for (size_t k = 0; k < l.n; k++) {
            DavItem *it = &l.v[k];
            int fits = !cal ? it->addressbook
                       : todos ? it->calendar && (!it->comps_known || (it->todos && (pass || !it->events)))
                               : it->calendar && (!it->comps_known || it->events);
            if (fits) {
                snprintf(coll, URL_MAX, "%s", it->href);
                goto done;
            }
        }
    snprintf(err, errn, "%s: the home holds no %s", home,
             !cal ? "address book" : todos ? "calendar of to-dos" : "calendar of events");
fail:
    free(l.v);
    return -1;
done:
    free(l.v);
    if (coll[strlen(coll) - 1] != '/' && strlen(coll) < URL_MAX - 1)
        strcat(coll, "/");
    return 0;
}

/* ---- the sync's state (pim.db's sync and sync_item, X25a; before them the folder's .sync file) ---- */

typedef struct {
    char href[URL_MAX];
    char etag[256];
    char file[220];                 /* the item's name ("-": the other kind's, remembered not fetched) */
    uint64_t hash;                  /* its contents' when last in step */
    int seen;
} Entry;

typedef struct {
    char collection[URL_MAX];
    Entry *v;
    size_t n, cap;
} State;

static uint64_t fnv(const char *s, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (size_t k = 0; k < n; k++) {
        h ^= (unsigned char)s[k];
        h *= 1099511628211ULL;
    }
    return h;
}

static Entry *add_entry(State *s)
{
    if (s->n >= s->cap) {
        size_t nc = s->cap ? s->cap * 2 : 64;
        Entry *nv = realloc(s->v, nc * sizeof(Entry));
        if (!nv)
            return NULL;
        s->v = nv;
        s->cap = nc;
    }
    memset(&s->v[s->n], 0, sizeof(Entry));
    return &s->v[s->n++];
}

static void state_load(const char *kind, State *s)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *st;
    if (!db)
        return;
    if (sqlite3_prepare_v2(db, "SELECT collection FROM sync WHERE kind = ?", -1, &st, NULL) == SQLITE_OK) {
        sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
        if (sqlite3_step(st) == SQLITE_ROW)
            snprintf(s->collection, sizeof(s->collection), "%s", (const char *)sqlite3_column_text(st, 0));
        sqlite3_finalize(st);
    }
    if (sqlite3_prepare_v2(db, "SELECT href, etag, name, hash FROM sync_item WHERE kind = ? ORDER BY rowid", -1, &st,
                           NULL) != SQLITE_OK)
        return;
    sqlite3_bind_text(st, 1, kind, -1, SQLITE_STATIC);
    while (sqlite3_step(st) == SQLITE_ROW) {
        Entry *e = add_entry(s);
        if (!e)
            break;
        snprintf(e->href, sizeof(e->href), "%s", (const char *)sqlite3_column_text(st, 0));
        snprintf(e->etag, sizeof(e->etag), "%s", (const char *)sqlite3_column_text(st, 1));
        snprintf(e->file, sizeof(e->file), "%s", (const char *)sqlite3_column_text(st, 2));
        e->hash = strtoull((const char *)sqlite3_column_text(st, 3), NULL, 16);
    }
    sqlite3_finalize(st);
}

/* the whole state written again, one commit */
static int state_save(const char *kind, const State *s)
{
    sqlite3 *db = pim_db();
    sqlite3_stmt *del = NULL, *ins = NULL, *coll = NULL;
    int ok = db && pim_tx(1) == 0;
    if (!ok)
        return -1;
    ok = sqlite3_prepare_v2(db, "DELETE FROM sync_item WHERE kind = ?", -1, &del, NULL) == SQLITE_OK &&
         sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO sync_item(kind, href, etag, name, hash) VALUES(?, ?, ?, ?, ?)",
                            -1, &ins, NULL) == SQLITE_OK &&
         sqlite3_prepare_v2(db, "INSERT OR REPLACE INTO sync(kind, collection) VALUES(?, ?)", -1, &coll, NULL) == SQLITE_OK;
    if (ok) {
        sqlite3_bind_text(del, 1, kind, -1, SQLITE_STATIC);
        ok = sqlite3_step(del) == SQLITE_DONE;
        sqlite3_bind_text(coll, 1, kind, -1, SQLITE_STATIC);
        sqlite3_bind_text(coll, 2, s->collection, -1, SQLITE_STATIC);
        ok = ok && sqlite3_step(coll) == SQLITE_DONE;
    }
    for (size_t k = 0; ok && k < s->n; k++) {
        char hash[24];
        if (!s->v[k].href[0])
            continue;
        snprintf(hash, sizeof(hash), "%016llx", (unsigned long long)s->v[k].hash);
        sqlite3_bind_text(ins, 1, kind, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 2, s->v[k].href, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 3, s->v[k].etag, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 4, s->v[k].file, -1, SQLITE_STATIC);
        sqlite3_bind_text(ins, 5, hash, -1, SQLITE_TRANSIENT);
        ok = sqlite3_step(ins) == SQLITE_DONE;
        sqlite3_reset(ins);
    }
    sqlite3_finalize(del);
    sqlite3_finalize(ins);
    sqlite3_finalize(coll);
    return pim_tx(ok ? 0 : -1) == 0 && ok ? 0 : -1;
}

/* ---- items ---- */

/* the UID in an item's text (an unfolded UID line; a vCard's urn:uuid: taken off) */
static void uid_in(const char *text, char *out, size_t n)
{
    out[0] = 0;
    for (const char *p = text; p && *p; p = strchr(p, '\n')) {
        if (*p == '\n')
            p++;
        if (!strncasecmp(p, "UID", 3) && (p[3] == ':' || p[3] == ';')) {
            const char *v = strchr(p, ':');
            if (!v)
                return;
            v++;
            if (!strncasecmp(v, "urn:uuid:", 9))
                v += 9;
            size_t l = strcspn(v, "\r\n");
            snprintf(out, n, "%.*s", (int)l, v);
            return;
        }
    }
}

static char *read_in(const char *kind, const char *file, size_t *len)
{
    return pim_item_get(kind, file, len);
}

static int write_in(const char *kind, const char *file, const char *data, size_t len)
{
    return pim_item_put(kind, file, data, len);
}

/* the item an item fetched goes to: its UID's name (the href's when it has none) */
static void file_for(const char *kind, const char *text, const char *href, const char *ext, char *out, size_t n)
{
    char uid[200];
    uid_in(text, uid, sizeof(uid));
    if (!uid[0]) {
        const char *b = strrchr(href, '/');
        snprintf(uid, sizeof(uid), "%s", b && b[1] ? b + 1 : "item");
        char *dot = strrchr(uid, '.');
        if (dot)
            *dot = 0;
    }
    pim_name_of(uid, ext, out, n);
}

static void set_err(PimSyncResult *r, const char *fmt, ...)
{
    va_list ap;
    if (r->error[0])
        return;
    va_start(ap, fmt);
    vsnprintf(r->error, sizeof(r->error), fmt, ap);
    va_end(ap);
}

/* ---- the sync ---- */

int pim_sync(const char *kind, PimSyncResult *res)
{
    PimAccount a;
    State st = { 0 };
    DavList remote = { 0 };
    const int todos = !strcmp(kind, PIM_REMINDERS), cal = todos || !strcmp(kind, PIM_CALENDAR);
    const char *ext = cal ? ".ics" : ".vcf", *ctype = cal ? "text/calendar; charset=utf-8" : "text/vcard; charset=utf-8";
    /* an item of this kind's: a calendar's item holds its component (the other kind's are passed over: a
     * collection of events and to-dos both is Calendar's and Reminders') */
    const char *want = !cal ? "BEGIN:VCARD" : todos ? "BEGIN:VTODO" : "BEGIN:VEVENT";
    char err[256] = "", lock[PATH_MAX];
    Resp r = { 0 };
    int fd, rc = -1;

    memset(res, 0, sizeof(*res));
    if (pim_account_load(kind, &a) != 0 && !(todos && pim_account_load(PIM_CALENDAR, &a) == 0)) {
        set_err(res, "no %s account", kind);
        return -1;
    }
    if (!pim_db()) {
        set_err(res, "%s/pim.db cannot be opened", pim_base());
        return -1;
    }
    snprintf(lock, sizeof(lock), "%s/.sync-%s.lock", pim_base(), kind);
    fd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB) != 0) {
        set_err(res, "another sync of %s is running", kind);
        if (fd >= 0)
            close(fd);
        return -1;
    }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    state_load(kind, &st);

    /* the collection: found again when the account's address is not where it was found */
    if (!st.collection[0] || strncasecmp(st.collection, a.url, strlen(a.url)) != 0) {
        char coll[URL_MAX];
        char o1[URL_MAX], o2[URL_MAX];
        if (st.collection[0]) {         /* (the same host still: it may be under another path, a redirect's) */
            origin_of(st.collection, o1, sizeof(o1));
            origin_of(a.url, o2, sizeof(o2));
        }
        if (!st.collection[0] || strcasecmp(o1, o2) != 0) {
            if (discover(&a, cal, todos, coll, err, sizeof(err)) != 0) {
                set_err(res, "%s", err);
                goto out;
            }
            if (st.collection[0] && strcmp(coll, st.collection) != 0)
                st.n = 0;               /* (another collection: nothing of the old one's state holds) */
            snprintf(st.collection, sizeof(st.collection), "%s", coll);
        }
    }
    snprintf(res->collection, sizeof(res->collection), "%s", st.collection);

    /* the members and their ETags */
    if (propfind(&a, st.collection, 1, PF_HEAD "<d:getetag/><d:resourcetype/>" PF_TAIL, &remote, NULL, err,
                 sizeof(err)) != 0) {
        set_err(res, "%s", err);
        goto out;
    }
    char *rseen = calloc(remote.n + 1, 1);
    if (!rseen) {
        set_err(res, "out of memory");
        goto out;
    }
    for (size_t k = 0; k < remote.n; k++)
        if (remote.v[k].collection || same_url(remote.v[k].href, st.collection))
            rseen[k] = 1;               /* (the collection itself, or one inside it: not items) */

    size_t nstate = st.n;
    for (size_t k = 0; k < nstate; k++) {
        Entry *e = &st.v[k];
        DavItem *rem = NULL;
        for (size_t j = 0; j < remote.n; j++)
            if (!rseen[j] && same_url(remote.v[j].href, e->href)) {
                rem = &remote.v[j];
                rseen[j] = 1;
                break;
            }
        e->seen = 1;
        if (!strcmp(e->file, "-")) {                    /* the other kind's: looked at again when it changed */
            if (!rem) {
                e->href[0] = 0;
            } else if (strcmp(rem->etag, e->etag) != 0) {
                if (http(&a, "GET", e->href, -1, NULL, NULL, NULL, 0, &r, err, sizeof(err)) == 0 && r.status == 200 &&
                    r.body && strstr(r.body, want)) {
                    file_for(kind, r.body, e->href, ext, e->file, sizeof(e->file));
                    write_in(kind, e->file, r.body, r.n);
                    e->hash = fnv(r.body, r.n);
                    res->got++;
                }
                snprintf(e->etag, sizeof(e->etag), "%s", rem->etag);
            }
            continue;
        }
        size_t llen = 0;
        char *local = read_in(kind, e->file, &llen);
        int lchanged = local && fnv(local, llen) != e->hash;
        if (!rem) {                                     /* gone from the server */
            if (!local) {
                e->href[0] = 0;
            } else if (lchanged) {                      /* changed here meanwhile: put back as new */
                if (http(&a, "PUT", e->href, -1, ctype, local, NULL, 1, &r, err, sizeof(err)) == 0 &&
                    r.status >= 200 && r.status < 300) {
                    snprintf(e->etag, sizeof(e->etag), "%s", r.etag);
                    e->hash = fnv(local, llen);
                    res->sent++;
                } else {
                    set_err(res, "PUT %s: %ld %s", e->href, r.status, err);
                }
            } else {
                if (pim_item_delete(kind, e->file) == 0)
                    res->deleted_here++;
                e->href[0] = 0;
            }
            free(local);
            continue;
        }
        int rchanged = strcmp(rem->etag, e->etag) != 0 || !e->etag[0];
        if (!local) {                                   /* deleted here */
            if (rchanged) {                             /* (changed there meanwhile: the server's kept) */
                if (http(&a, "GET", e->href, -1, NULL, NULL, NULL, 0, &r, err, sizeof(err)) == 0 && r.status == 200 &&
                    r.body) {
                    write_in(kind, e->file, r.body, r.n);
                    snprintf(e->etag, sizeof(e->etag), "%s", rem->etag);
                    e->hash = fnv(r.body, r.n);
                    res->got++;
                }
            } else if (http(&a, "DELETE", e->href, -1, NULL, NULL, e->etag, 0, &r, err, sizeof(err)) == 0 &&
                       (r.status == 204 || r.status == 200 || r.status == 404)) {
                res->deleted_there++;
                e->href[0] = 0;
            } else {
                set_err(res, "DELETE %s: %ld %s", e->href, r.status, err);
            }
            continue;
        }
        if (rchanged) {
            if (lchanged) {                             /* both: the server's wins, the person's kept beside it */
                char c[260];
                snprintf(c, sizeof(c), "%s.conflict", e->file);
                write_in(kind, c, local, llen);
                res->conflicts++;
            }
            if (http(&a, "GET", e->href, -1, NULL, NULL, NULL, 0, &r, err, sizeof(err)) == 0 && r.status == 200 && r.body) {
                write_in(kind, e->file, r.body, r.n);
                snprintf(e->etag, sizeof(e->etag), "%s", r.etag[0] ? r.etag : rem->etag);
                e->hash = fnv(r.body, r.n);
                res->got++;
            } else {
                set_err(res, "GET %s: %ld %s", e->href, r.status, err);
            }
        } else if (lchanged) {
            if (http(&a, "PUT", e->href, -1, ctype, local, e->etag, 0, &r, err, sizeof(err)) == 0 &&
                r.status >= 200 && r.status < 300) {
                snprintf(e->etag, sizeof(e->etag), "%s", r.etag);   /* ("" when not said: read again below) */
                e->hash = fnv(local, llen);
                res->sent++;
            } else if (r.status == 412) {
                e->etag[0] = 0;                         /* (changed there meanwhile: the next sync takes it up) */
            } else {
                set_err(res, "PUT %s: %ld %s", e->href, r.status, err);
            }
        }
        free(local);
    }

    /* new on the server */
    for (size_t j = 0; j < remote.n; j++) {
        if (rseen[j])
            continue;
        if (http(&a, "GET", remote.v[j].href, -1, NULL, NULL, NULL, 0, &r, err, sizeof(err)) != 0 || r.status != 200 ||
            !r.body) {
            set_err(res, "GET %s: %ld %s", remote.v[j].href, r.status, err);
            continue;
        }
        char file[200];
        if (!strstr(r.body, want)) {                    /* the other kind's: remembered, not fetched again */
            Entry *e = add_entry(&st);
            if (!e)
                break;
            snprintf(e->href, sizeof(e->href), "%s", remote.v[j].href);
            snprintf(e->etag, sizeof(e->etag), "%s", r.etag[0] ? r.etag : remote.v[j].etag);
            snprintf(e->file, sizeof(e->file), "-");
            e->seen = 1;
            continue;
        }
        file_for(kind, r.body, remote.v[j].href, ext, file, sizeof(file));
        size_t llen = 0;
        char *local = read_in(kind, file, &llen);
        int known = 0;
        for (size_t k = 0; k < st.n; k++)
            if (st.v[k].href[0] && !strcmp(st.v[k].file, file))
                known = 1;
        if (local && !known && (llen != r.n || memcmp(local, r.body, r.n))) {
            char c[260];                                /* (a file of that UID made here too: kept beside) */
            snprintf(c, sizeof(c), "%s.conflict", file);
            write_in(kind, c, local, llen);
            res->conflicts++;
        }
        free(local);
        write_in(kind, file, r.body, r.n);
        Entry *e = add_entry(&st);
        if (!e)
            break;
        snprintf(e->href, sizeof(e->href), "%s", remote.v[j].href);
        snprintf(e->etag, sizeof(e->etag), "%s", r.etag[0] ? r.etag : remote.v[j].etag);
        snprintf(e->file, sizeof(e->file), "%s", file);
        e->hash = fnv(r.body, r.n);
        e->seen = 1;
        res->got++;
    }
    free(rseen);

    /* new here */
    char **files = pim_items(kind, ext);
    for (char **f = files; *f; f++) {
        const char *b = *f;
        int known = 0;
        for (size_t k = 0; k < st.n; k++)
            if (st.v[k].href[0] && !strcmp(st.v[k].file, b))
                known = 1;
        if (known)
            continue;
        size_t llen = 0;
        char *local = pim_item_get(kind, b, &llen), href[URL_MAX];
        if (!local)
            continue;
        snprintf(href, sizeof(href), "%s%s", st.collection, b);
        if (http(&a, "PUT", href, -1, ctype, local, NULL, 1, &r, err, sizeof(err)) == 0 && r.status >= 200 &&
            r.status < 300) {
            Entry *e = add_entry(&st);
            if (e) {
                snprintf(e->href, sizeof(e->href), "%s", href);
                snprintf(e->etag, sizeof(e->etag), "%s", r.etag);
                snprintf(e->file, sizeof(e->file), "%s", b);
                e->hash = fnv(local, llen);
                e->seen = 1;
            }
            res->sent++;
        } else {
            set_err(res, "PUT %s: %ld %s", href, r.status, err);
        }
        free(local);
    }
    pim_files_free(files);

    /* the ETags the PUTs did not say: read again */
    int missing = 0;
    for (size_t k = 0; k < st.n; k++)
        missing |= st.v[k].href[0] && !st.v[k].etag[0];
    if (missing) {
        DavList again = { 0 };
        if (propfind(&a, st.collection, 1, PF_HEAD "<d:getetag/>" PF_TAIL, &again, NULL, err, sizeof(err)) == 0)
            for (size_t k = 0; k < st.n; k++)
                if (st.v[k].href[0] && !st.v[k].etag[0])
                    for (size_t j = 0; j < again.n; j++)
                        if (same_url(again.v[j].href, st.v[k].href))
                            snprintf(st.v[k].etag, sizeof(st.v[k].etag), "%s", again.v[j].etag);
        free(again.v);
    }
    rc = res->error[0] ? -1 : 0;
out:
    state_save(kind, &st);
    free(st.v);
    free(remote.v);
    free(r.body);
    flock(fd, LOCK_UN);
    close(fd);
    return rc;
}
