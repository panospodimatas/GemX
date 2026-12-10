/* vcard.c - libpim's vCards: RFC 6350 (4.0) read and written, 3.0 (RFC 2426) and 2.1 read (X11d1)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A card's lines unfolded (CRLF or LF, then a space or a tab), each "group.NAME;PARAM=V;...:value".  The
 * fields PimContact has are read from FN, N, ORG, TITLE, EMAIL, TEL, ADR, BDAY, NOTE and UID, their types
 * from TYPE (4.0's TYPE="work,voice", 3.0's TYPE=WORK,VOICE or TYPE=WORK;TYPE=VOICE, 2.1's bare WORK;VOICE)
 * and PREF; values unescaped (\n \, \; \\), 2.1's ENCODING=QUOTED-PRINTABLE decoded (its soft line ends
 * joined), every other line (PHOTO, URL, X-...) kept as it came and written back.  A card written is 4.0,
 * folded at 75 octets without splitting a UTF-8 character, lines ending in CRLF.
 */
#define _GNU_SOURCE
#include "pim.h"
#include "pimint.h"
#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* ---- a growing string ---- */

typedef struct {
    char *s;
    size_t n, cap;
} Buf;

static void put(Buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap : 256;
        while (b->n + n + 1 > nc)
            nc *= 2;
        char *ns = realloc(b->s, nc);
        if (!ns)
            return;
        b->s = ns;
        b->cap = nc;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = 0;
}

static void puts_(Buf *b, const char *s)
{
    put(b, s, strlen(s));
}

/* ---- reading ---- */

/* TEXT's lines unfolded, each NUL-ended in one buffer (a quoted-printable value's soft line ends joined too) */
static char *unfold(const char *text, size_t *count)
{
    Buf b = { 0 };
    size_t n = 0, ls = 0;                   /* (ls: where the logical line began in B) */
    const char *p = text;
    while (*p) {
        const char *e = p;
        while (*e && *e != '\n' && *e != '\r')
            e++;
        put(&b, p, (size_t)(e - p));
        /* quoted-printable: a line ending in = goes on with the next, whatever it starts with */
        int qp_soft = e > p && e[-1] == '=' && b.s && strcasestr(b.s + ls, "QUOTED-PRINTABLE");
        if (*e == '\r')
            e++;
        if (*e == '\n')
            e++;
        if (*e == ' ' || *e == '\t') {      /* a folded line: its next part */
            p = e + 1;
            continue;
        }
        if (qp_soft && *e) {
            /* (the = itself goes when the value is decoded) */
            b.n--;
            b.s[b.n] = 0;
            p = e;
            continue;
        }
        put(&b, "", 1);                     /* (the line's end: a NUL) */
        n++;
        ls = b.n;
        p = e;
    }
    *count = n;
    return b.s;
}

static int hexv(int c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* a value unescaped into OUT (N bytes): \n \N newlines, \, \; \\ themselves; quoted-printable decoded first */
static void unescape(const char *v, int qp, char *out, size_t n)
{
    char tmp[4096];
    if (qp) {
        size_t k = 0;
        for (const char *s = v; *s && k < sizeof(tmp) - 1; s++) {
            int h, l;
            if (*s == '=' && (h = hexv(s[1])) >= 0 && (l = hexv(s[2])) >= 0) {
                tmp[k++] = (char)(h * 16 + l);
                s += 2;
            } else {
                tmp[k++] = *s;
            }
        }
        tmp[k] = 0;
        v = tmp;
    }
    size_t k = 0;
    for (const char *s = v; *s && k < n - 1; s++) {
        if (*s == '\\' && s[1]) {
            s++;
            out[k++] = (*s == 'n' || *s == 'N') ? '\n' : *s;
        } else {
            out[k++] = *s;
        }
    }
    out[k] = 0;
}

/* VALUE's Nth component (;-separated, a \; not a separator) unescaped */
static void component(const char *value, int nth, int qp, char *out, size_t n)
{
    const char *s = value;
    for (int k = 0; k < nth && *s; s++) {
        if (*s == '\\' && s[1])
            s++;
        else if (*s == ';')
            k++;
    }
    const char *e = s;
    while (*e && *e != ';') {
        if (*e == '\\' && e[1])
            e++;
        e++;
    }
    char raw[4096];
    size_t l = (size_t)(e - s) < sizeof(raw) - 1 ? (size_t)(e - s) : sizeof(raw) - 1;
    memcpy(raw, s, l);
    raw[l] = 0;
    unescape(raw, qp, out, n);
}

typedef struct {
    char name[64];                  /* upper case, without its group */
    char types[32];                 /* lower case, comma-separated */
    int qp, pref;
    const char *value;
} Line;

static void add_type(char *types, size_t n, const char *t, size_t l)
{
    char w[24];
    if (!l || l >= sizeof(w))
        return;
    for (size_t k = 0; k < l; k++)
        w[k] = (char)tolower((unsigned char)t[k]);
    w[l] = 0;
    if (!strcmp(w, "pref") || !strcmp(w, "internet") || !strcmp(w, "x400"))
        return;                     /* (not kinds: PREF is a preference, INTERNET every address) */
    if (strlen(types) + l + 2 > n)
        return;
    if (*types)
        strcat(types, ",");
    strcat(types, w);
}

/* a line's name, parameters and value; 0 when it has no colon */
static int parse_line(const char *line, Line *l)
{
    memset(l, 0, sizeof(*l));
    const char *colon = NULL;
    int quoted = 0;
    for (const char *s = line; *s; s++) {
        if (*s == '"')
            quoted = !quoted;
        else if (*s == ':' && !quoted) {
            colon = s;
            break;
        }
    }
    if (!colon)
        return 0;
    l->value = colon + 1;
    const char *s = line, *dot = NULL;
    for (const char *t = line; t < colon && *t != ';'; t++)
        if (*t == '.')
            dot = t;
    if (dot)
        s = dot + 1;
    size_t k = 0;
    while (s < colon && *s != ';' && k < sizeof(l->name) - 1)
        l->name[k++] = (char)toupper((unsigned char)*s++);
    l->name[k] = 0;
    while (s < colon && *s == ';') {
        s++;
        const char *pe = s;
        quoted = 0;
        while (pe < colon && (quoted || *pe != ';')) {
            if (*pe == '"')
                quoted = !quoted;
            pe++;
        }
        const char *eq = memchr(s, '=', (size_t)(pe - s));
        if (!eq) {                      /* 2.1: a bare type, or QUOTED-PRINTABLE */
            if ((size_t)(pe - s) == 16 && !strncasecmp(s, "QUOTED-PRINTABLE", 16))
                l->qp = 1;
            else if ((size_t)(pe - s) == 4 && !strncasecmp(s, "PREF", 4))
                l->pref = 1;
            else if (!((size_t)(pe - s) > 8 && !strncasecmp(s, "CHARSET", 7)))
                add_type(l->types, sizeof(l->types), s, (size_t)(pe - s));
        } else if ((size_t)(eq - s) == 4 && !strncasecmp(s, "TYPE", 4)) {
            const char *v = eq + 1, *ve = pe;
            if (*v == '"') {
                v++;
                if (ve > v && ve[-1] == '"')
                    ve--;
            }
            while (v < ve) {
                const char *c = v;
                while (c < ve && *c != ',')
                    c++;
                if ((size_t)(c - v) == 4 && !strncasecmp(v, "pref", 4))
                    l->pref = 1;
                add_type(l->types, sizeof(l->types), v, (size_t)(c - v));
                v = c + 1;
            }
        } else if ((size_t)(eq - s) == 8 && !strncasecmp(s, "ENCODING", 8)) {
            if ((size_t)(pe - eq - 1) == 16 && !strncasecmp(eq + 1, "QUOTED-PRINTABLE", 16))
                l->qp = 1;
        } else if ((size_t)(eq - s) == 4 && !strncasecmp(s, "PREF", 4)) {
            l->pref = 1;
        }
        s = pe;
    }
    return 1;
}

static void field(PimField *f, int *n, int max, const Line *l, const char *value)
{
    if (*n >= max || !*value)
        return;
    PimField *x = &f[(*n)++];
    snprintf(x->type, sizeof(x->type), "%s", l->types);
    snprintf(x->value, sizeof(x->value), "%s", value);
    if (l->pref && *n > 1) {                /* the preferred one first */
        PimField t = *x;
        memmove(&f[1], &f[0], (size_t)(*n - 1) * sizeof(PimField));
        f[0] = t;
    }
}

static void keep(Buf *extra, const char *line)
{
    puts_(extra, line);
    puts_(extra, "\n");
}

/* BDAY's value as YYYY-MM-DD (or --MM-DD) */
static void bday_of(const char *v, char *out, size_t n)
{
    int y, m, d;
    out[0] = 0;
    if (sscanf(v, "%4d-%2d-%2d", &y, &m, &d) == 3 || sscanf(v, "%4d%2d%2d", &y, &m, &d) == 3)
        snprintf(out, n, "%04d-%02d-%02d", y, m, d);
    else if (sscanf(v, "--%2d-%2d", &m, &d) == 2 || sscanf(v, "--%2d%2d", &m, &d) == 2)
        snprintf(out, n, "--%02d-%02d", m, d);
}

int pim_vcard_parse(const char *text, PimContacts *out)
{
    size_t lines;
    char *buf = unfold(text, &lines);
    int count = 0, in = 0;
    PimContact c;
    Buf extra = { 0 };
    if (!buf)
        return 0;
    const char *p = buf;
    for (size_t k = 0; k < lines; k++, p += strlen(p) + 1) {
        Line l;
        char v[4096];
        if (!parse_line(p, &l))
            continue;
        if (!strcmp(l.name, "BEGIN") && !strcasecmp(l.value, "VCARD")) {
            memset(&c, 0, sizeof(c));
            extra.n = 0;
            in = 1;
            continue;
        }
        if (!in)
            continue;
        if (!strcmp(l.name, "END") && !strcasecmp(l.value, "VCARD")) {
            in = 0;
            if (!c.fn[0]) {
                if (c.given[0] || c.family[0])
                    snprintf(c.fn, sizeof(c.fn), "%s%s%s", c.given, c.given[0] && c.family[0] ? " " : "", c.family);
                else
                    snprintf(c.fn, sizeof(c.fn), "%s", c.org);
            }
            c.extra = extra.n ? strndup(extra.s, extra.n) : NULL;
            if (out->n >= out->cap) {
                size_t nc = out->cap ? out->cap * 2 : 32;
                PimContact *nv = realloc(out->v, nc * sizeof(PimContact));
                if (!nv) {
                    pim_contact_clear(&c);
                    break;
                }
                out->v = nv;
                out->cap = nc;
            }
            out->v[out->n++] = c;
            count++;
            continue;
        }
        if (!strcmp(l.name, "VERSION") || !strcmp(l.name, "PRODID") || !strcmp(l.name, "REV")) {
            continue;                       /* (written anew) */
        } else if (!strcmp(l.name, "FN")) {
            unescape(l.value, l.qp, c.fn, sizeof(c.fn));
        } else if (!strcmp(l.name, "N")) {
            component(l.value, 0, l.qp, c.family, sizeof(c.family));
            component(l.value, 1, l.qp, c.given, sizeof(c.given));
            char more[128];
            component(l.value, 2, l.qp, more, sizeof(more));
            if (more[0] || strchr(l.value, ';') != strrchr(l.value, ';'))
                keep(&extra, p);            /* (middle names, prefixes, suffixes: the whole N kept too) */
        } else if (!strcmp(l.name, "ORG")) {
            component(l.value, 0, l.qp, c.org, sizeof(c.org));
        } else if (!strcmp(l.name, "TITLE")) {
            unescape(l.value, l.qp, c.title, sizeof(c.title));
        } else if (!strcmp(l.name, "EMAIL")) {
            unescape(l.value, l.qp, v, sizeof(v));
            field(c.email, &c.nemail, PIM_MAX_FIELDS, &l, v);
        } else if (!strcmp(l.name, "TEL")) {
            unescape(l.value, l.qp, v, sizeof(v));
            if (!strncasecmp(v, "tel:", 4))
                memmove(v, v + 4, strlen(v + 4) + 1);
            field(c.tel, &c.ntel, PIM_MAX_FIELDS, &l, v);
        } else if (!strcmp(l.name, "ADR")) {
            /* pobox;ext;street;locality;region;code;country -> street, city, region, code, country by lines */
            char part[5][512];
            static const int idx[5] = { 2, 3, 4, 5, 6 };
            Buf a = { 0 };
            for (int i = 0; i < 5; i++) {
                component(l.value, idx[i], l.qp, part[i], sizeof(part[i]));
                if (i)
                    puts_(&a, "\n");
                puts_(&a, part[i]);
            }
            if (a.s && strspn(a.s, "\n") != a.n)
                field(c.adr, &c.nadr, 4, &l, a.s);
            free(a.s);
        } else if (!strcmp(l.name, "BDAY")) {
            bday_of(l.value, c.bday, sizeof(c.bday));
        } else if (!strcmp(l.name, "NOTE")) {
            unescape(l.value, l.qp, v, sizeof(v));
            free(c.note);
            c.note = strdup(v);
        } else if (!strcmp(l.name, "UID")) {
            unescape(l.value, 0, v, sizeof(v));
            if (!strncasecmp(v, "urn:uuid:", 9))
                memmove(v, v + 9, strlen(v + 9) + 1);
            snprintf(c.uid, sizeof(c.uid), "%s", v);
        } else {
            keep(&extra, p);
        }
    }
    free(extra.s);
    free(buf);
    return count;
}

/* ---- writing ---- */

/* a value escaped (\\ \, \; \n); SEMI: ; escaped too (not between N's or ADR's components) */
static void escaped(Buf *b, const char *s, int semi)
{
    for (; *s; s++) {
        if (*s == '\\' || *s == ',' || (semi && *s == ';')) {
            put(b, "\\", 1);
            put(b, s, 1);
        } else if (*s == '\n') {
            put(b, "\\n", 2);
        } else if (*s != '\r') {
            put(b, s, 1);
        }
    }
}

/* LINE folded at 75 octets (never inside a UTF-8 character), CRLF-ended, into OUT */
static void folded(Buf *out, const char *line, size_t n)
{
    size_t col = 0;
    for (size_t k = 0; k < n;) {
        size_t cl = 1;
        unsigned char ch = (unsigned char)line[k];
        if (ch >= 0xF0)
            cl = 4;
        else if (ch >= 0xE0)
            cl = 3;
        else if (ch >= 0xC0)
            cl = 2;
        if (k + cl > n)
            cl = n - k;
        if (col + cl > 75) {
            put(out, "\r\n ", 3);
            col = 1;
        }
        put(out, line + k, cl);
        col += cl;
        k += cl;
    }
    put(out, "\r\n", 2);
}

static void line_out(Buf *out, Buf *l)
{
    if (l->n)
        folded(out, l->s, l->n);
    l->n = 0;
}

static void typed(Buf *l, const char *name, const char *type)
{
    puts_(l, name);
    if (type && *type) {
        puts_(l, ";TYPE=");
        if (strchr(type, ','))
            puts_(l, "\""), puts_(l, type), puts_(l, "\"");
        else
            puts_(l, type);
    }
    puts_(l, ":");
}

char *pim_vcard_write(const PimContact *c)
{
    Buf out = { 0 }, l = { 0 };
    char uid[160];
    puts_(&out, "BEGIN:VCARD\r\nVERSION:4.0\r\nPRODID:-//GemX//libpim 1.0//EN\r\n");
    if (c->uid[0])
        snprintf(uid, sizeof(uid), "%s", c->uid);
    else
        pim_new_uid(uid, sizeof(uid));
    puts_(&l, "UID:");
    escaped(&l, uid, 1);
    line_out(&out, &l);
    puts_(&l, "FN:");
    escaped(&l, c->fn, 1);
    line_out(&out, &l);
    /* N, unless the card's own (kept in extra, with its middle names) says it */
    if (!c->extra || !(strncasecmp(c->extra, "N:", 2) == 0 || strcasestr(c->extra, "\nN:") || strcasestr(c->extra, "\nN;"))) {
        puts_(&l, "N:");
        escaped(&l, c->family, 1);
        puts_(&l, ";");
        escaped(&l, c->given, 1);
        puts_(&l, ";;;");
        line_out(&out, &l);
    }
    if (c->org[0]) {
        puts_(&l, "ORG:");
        escaped(&l, c->org, 1);
        line_out(&out, &l);
    }
    if (c->title[0]) {
        puts_(&l, "TITLE:");
        escaped(&l, c->title, 1);
        line_out(&out, &l);
    }
    for (int k = 0; k < c->nemail; k++) {
        typed(&l, "EMAIL", c->email[k].type);
        escaped(&l, c->email[k].value, 1);
        line_out(&out, &l);
    }
    for (int k = 0; k < c->ntel; k++) {
        typed(&l, "TEL", c->tel[k].type);
        escaped(&l, c->tel[k].value, 1);
        line_out(&out, &l);
    }
    for (int k = 0; k < c->nadr; k++) {
        typed(&l, "ADR", c->adr[k].type);
        puts_(&l, ";;");
        const char *s = c->adr[k].value;
        for (int i = 0; i < 5; i++) {
            const char *e = strchr(s, '\n');
            size_t n = e ? (size_t)(e - s) : strlen(s);
            char part[512];
            snprintf(part, sizeof(part), "%.*s", (int)n, s);
            if (i)
                puts_(&l, ";");
            escaped(&l, part, 1);
            s = e ? e + 1 : s + n;
        }
        line_out(&out, &l);
    }
    if (c->bday[0]) {
        puts_(&l, "BDAY:");
        if (c->bday[0] == '-')
            puts_(&l, c->bday);
        else {
            char d[16];                     /* 4.0: YYYYMMDD */
            snprintf(d, sizeof(d), "%.4s%.2s%.2s", c->bday, c->bday + 5, c->bday + 8);
            puts_(&l, d);
        }
        line_out(&out, &l);
    }
    if (c->note && *c->note) {
        puts_(&l, "NOTE:");
        escaped(&l, c->note, 0);
        line_out(&out, &l);
    }
    if (c->extra) {
        for (const char *s = c->extra; *s;) {
            const char *e = strchr(s, '\n');
            size_t n = e ? (size_t)(e - s) : strlen(s);
            if (n)
                folded(&out, s, n);
            s += n + (e ? 1 : 0);
        }
    }
    puts_(&out, "END:VCARD\r\n");
    free(l.s);
    return out.s;
}

/* ---- the items (pim.db) ---- */

void pim_contact_clear(PimContact *c)
{
    free(c->note);
    free(c->extra);
    c->note = c->extra = NULL;
}

static void contact_row(const char *name, const char *text, size_t len, void *data)
{
    void **d = data;
    PimContacts *list = d[0];
    size_t before = list->n;
    (void)len;
    pim_vcard_parse(text, list);
    /* one card an item: a card with no UID takes the item's name */
    for (size_t k = before; k < list->n; k++) {
        if (!list->v[k].uid[0])
            snprintf(list->v[k].uid, sizeof(list->v[k].uid), "%.*s", (int)(strlen(name) - 4), name);
        (*(int *)d[1])++;
    }
}

int pim_contacts_load(PimContacts *list)
{
    int count = 0;
    void *d[2] = { list, &count };
    return pim_items_each(PIM_CONTACTS, ".vcf", contact_row, d) < 0 ? -1 : count;
}

void pim_contacts_free(PimContacts *list)
{
    for (size_t k = 0; k < list->n; k++)
        pim_contact_clear(&list->v[k]);
    free(list->v);
    memset(list, 0, sizeof(*list));
}

static const char *sort_key(const PimContact *c, int k)
{
    if (k == 0)
        return c->family[0] ? c->family : c->given[0] ? c->given : c->fn[0] ? c->fn : c->org;
    if (k == 1)
        return c->given;
    return c->org;
}

static int contact_cmp(const void *a, const void *b)
{
    for (int k = 0; k < 3; k++) {
        int r = strcasecmp(sort_key(a, k), sort_key(b, k));
        if (r)
            return r;
    }
    return strcmp(((const PimContact *)a)->uid, ((const PimContact *)b)->uid);
}

void pim_contacts_sort(PimContacts *list)
{
    qsort(list->v, list->n, sizeof(PimContact), contact_cmp);
}

int pim_contact_save(PimContact *c)
{
    char name[220];
    if (!c->uid[0])
        pim_new_uid(c->uid, sizeof(c->uid));
    if (!c->fn[0]) {
        if (c->given[0] || c->family[0])
            snprintf(c->fn, sizeof(c->fn), "%s%s%s", c->given, c->given[0] && c->family[0] ? " " : "", c->family);
        else
            snprintf(c->fn, sizeof(c->fn), "%s", c->org);
    }
    char *text = pim_vcard_write(c);
    if (!text)
        return -1;
    pim_name_of(c->uid, ".vcf", name, sizeof(name));
    int r = pim_item_put(PIM_CONTACTS, name, text, strlen(text));
    free(text);
    return r;
}

int pim_contact_delete(const char *uid)
{
    char name[220];
    pim_name_of(uid, ".vcf", name, sizeof(name));
    return pim_item_delete(PIM_CONTACTS, name);
}

int pim_vcf_import(const char *path)
{
    PimContacts list = { 0 };
    char *text = pim_read_file(path, NULL);
    int count = 0;
    if (!text)
        return -1;
    pim_vcard_parse(text, &list);
    free(text);
    int tx = pim_tx(1) == 0;                /* (the whole file one commit) */
    for (size_t k = 0; k < list.n; k++)
        if (pim_contact_save(&list.v[k]) == 0)
            count++;
    if (tx)
        pim_tx(0);
    pim_contacts_free(&list);
    return count;
}

int pim_vcf_export(const char *path)
{
    PimContacts list = { 0 };
    Buf out = { 0 };
    pim_contacts_load(&list);
    pim_contacts_sort(&list);
    for (size_t k = 0; k < list.n; k++) {
        char *card = pim_vcard_write(&list.v[k]);
        if (card) {
            puts_(&out, card);
            free(card);
        }
    }
    int n = (int)list.n;
    pim_contacts_free(&list);
    int r = pim_write_file(path, out.s ? out.s : "", out.n);
    free(out.s);
    return r == 0 ? n : -1;
}
