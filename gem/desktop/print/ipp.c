/* GemX -- printing's IPP client (the bare-metal edition's progs/print, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * IPP/2.0 (RFC 8010, 8011) in HTTP/1.1 POSTs on a link (link.c): over TCP
 * to ipp://, over a USB printer's IPP-over-USB interface to usb:// (IPP USB
 * 1.0: the same HTTP, the interface's bulk pipes).  Get-Printer-Attributes
 * fills a printer's entry -- its make and model, the document formats it
 * takes (PDF, PWG raster, Apple's URF), its resolutions, colour, both
 * sides, its media; Print-Job sends a document with the job's copies,
 * sides, media, colour and name, then Get-Job-Attributes until it is
 * printed (or a minute).  A request's body is its attributes then the
 * document, Content-Length long; an answer is read by its Content-Length
 * or chunked.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "print.h"

#define TAG_OPERATION   0x01
#define TAG_JOB         0x02
#define TAG_END         0x03
#define TAG_PRINTER     0x04
#define T_INTEGER       0x21
#define T_BOOLEAN       0x22
#define T_ENUM          0x23
#define T_RESOLUTION    0x32
#define T_TEXT          0x41
#define T_NAME          0x42
#define T_KEYWORD       0x44
#define T_URI           0x45
#define T_CHARSET       0x47
#define T_LANGUAGE      0x48
#define T_MIME          0x49

/* ---- a request ------------------------------------------------------------------------------- */

struct buf {
    uint8_t *b;
    size_t n, room;
};

static void put(struct buf *b, const void *p, size_t n)
{
    if (b->n + n > b->room) {
        size_t r = b->room ? b->room * 2 : 1024;
        while (r < b->n + n)
            r *= 2;
        uint8_t *nb = realloc(b->b, r);
        if (!nb)
            return;
        b->b = nb, b->room = r;
    }
    memcpy(b->b + b->n, p, n);
    b->n += n;
}

static void put8(struct buf *b, unsigned v)
{
    uint8_t c = (uint8_t)v;
    put(b, &c, 1);
}

static void put16(struct buf *b, unsigned v)
{
    put8(b, v >> 8);
    put8(b, v);
}

static void put32(struct buf *b, uint32_t v)
{
    put16(b, v >> 16);
    put16(b, v & 0xFFFF);
}

static void attr(struct buf *b, int tag, const char *name, const void *v, size_t n)
{
    put8(b, (unsigned)tag);
    put16(b, (unsigned)strlen(name));
    put(b, name, strlen(name));
    put16(b, (unsigned)n);
    put(b, v, n);
}

static void attr_s(struct buf *b, int tag, const char *name, const char *v)
{
    attr(b, tag, name, v, strlen(v));
}

static void attr_i(struct buf *b, int tag, const char *name, int v)
{
    uint8_t x[4] = { (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v };
    attr(b, tag, name, x, 4);
}

static unsigned request_id = 1;

/* the header and the operation attributes every request has */
static void begin(struct buf *b, int op, const char *uri)
{
    put16(b, 0x0200);                       /* IPP/2.0 */
    put16(b, (unsigned)op);
    put32(b, request_id++);
    put8(b, TAG_OPERATION);
    attr_s(b, T_CHARSET, "attributes-charset", "utf-8");
    attr_s(b, T_LANGUAGE, "attributes-natural-language", "en");
    /* a USB printer is localhost on its own interface (IPP over USB) */
    attr_s(b, T_URI, "printer-uri", strncmp(uri, "usb://", 6) ? uri : "ipp://localhost/ipp/print");
}

/* ---- HTTP ------------------------------------------------------------------------------------ */

struct answer {
    int http;                               /* its status: 200 */
    uint8_t *body;
    size_t len;
};

/* a line of the answer's head, up to CRLF */
static int head_line(struct link *l, char *line, size_t room, uint8_t *pend, size_t *npend)
{
    size_t n = 0;
    for (;;) {
        if (!*npend) {
            long k = link_recv(l, pend, 4096, 30000);
            if (k <= 0)
                return -1;
            *npend = (size_t)k;
        }
        uint8_t c = pend[0];
        memmove(pend, pend + 1, --*npend);
        if (c == '\n') {
            if (n && line[n - 1] == '\r')
                n--;
            line[n] = 0;
            return 0;
        }
        if (n + 1 < room)
            line[n++] = (char)c;
    }
}

/* n bytes of the body: what is pending first */
static int body_bytes(struct link *l, struct answer *a, size_t n, uint8_t *pend, size_t *npend)
{
    uint8_t *nb = realloc(a->body, a->len + n + 1);
    if (!nb)
        return -1;
    a->body = nb;
    while (n) {
        if (!*npend) {
            long k = link_recv(l, pend, 4096, 60000);
            if (k <= 0)
                return -1;
            *npend = (size_t)k;
        }
        size_t t = n < *npend ? n : *npend;
        memcpy(a->body + a->len, pend, t);
        memmove(pend, pend + t, *npend - t);
        *npend -= t, a->len += t, n -= t;
    }
    return 0;
}

/* POST the request (and the file after it, if any): the answer; 0, or -1 (err) */
static int post(const char *uri, struct buf *req, const char *file, struct answer *a, char *err, size_t room)
{
    struct uri u;
    struct link l;
    memset(a, 0, sizeof(*a));
    if (uri_parse(uri, &u)) {
        snprintf(err, room, "not a printer's address: %.100s", uri);
        return -1;
    }
    long long fsize = 0;
    FILE *f = NULL;
    if (file) {
        f = fopen(file, "rb");
        if (!f) {
            snprintf(err, room, "the job's data is missing (%.60s)", file);
            return -1;
        }
        fseek(f, 0, SEEK_END);
        fsize = ftell(f);
        fseek(f, 0, SEEK_SET);
    }
    if (link_open(&l, uri, 1, 20000)) {
        snprintf(err, room, "%s", l.err);
        if (f)
            fclose(f);
        return -1;
    }
    /* an IPP-over-USB printer is localhost on its own interface, its path the URI's or /ipp/print */
    char head[512];
    int usb = l.kind == LINK_USB;
    snprintf(head, sizeof(head),
             "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: application/ipp\r\nContent-Length: %lld\r\n"
             "User-Agent: GemX PRINTD/1.0\r\n%s\r\n",
             usb ? "/ipp/print" : u.path, usb ? "localhost" : u.host, usb ? 80 : u.port,
             (long long)req->n + fsize, usb ? "" : "Connection: close\r\n");
    int rc = link_send(&l, head, strlen(head)) || link_send(&l, req->b, req->n);
    static uint8_t chunk[16384];
    while (!rc && f) {
        size_t k = fread(chunk, 1, sizeof(chunk), f);
        if (!k)
            break;
        rc = link_send(&l, chunk, k);
    }
    if (f)
        fclose(f);
    if (rc) {
        snprintf(err, room, "%s", l.err);
        link_close(&l);
        return -1;
    }
    /* the answer: its status line (past any 100 Continue), its head, its body */
    static uint8_t pend[4096];
    size_t npend = 0;
    char line[512];
    long long clen = -1;
    int chunked = 0;
    for (;;) {
        if (head_line(&l, line, sizeof(line), pend, &npend)) {
            snprintf(err, room, "the printer did not answer");
            link_close(&l);
            return -1;
        }
        if (sscanf(line, "HTTP/%*d.%*d %d", &a->http) != 1)
            continue;
        int cont = a->http / 100 == 1;
        while (!head_line(&l, line, sizeof(line), pend, &npend) && line[0]) {
            if (!strncasecmp(line, "Content-Length:", 15))
                clen = atoll(line + 15);
            else if (!strncasecmp(line, "Transfer-Encoding:", 18) && strstr(line, "chunked"))
                chunked = 1;
        }
        if (!cont)
            break;
    }
    rc = 0;
    if (chunked) {
        for (;;) {
            if (head_line(&l, line, sizeof(line), pend, &npend)) {
                rc = -1;
                break;
            }
            long n = strtol(line, NULL, 16);
            if (n <= 0)
                break;
            if (body_bytes(&l, a, (size_t)n, pend, &npend) || head_line(&l, line, sizeof(line), pend, &npend)) {
                rc = -1;
                break;
            }
        }
    } else if (clen >= 0) {
        rc = body_bytes(&l, a, (size_t)clen, pend, &npend);
    } else {                                /* to the connection's end */
        for (;;) {
            if (!npend) {
                long k = link_recv(&l, pend, sizeof(pend), 10000);
                if (k <= 0)
                    break;
                npend = (size_t)k;
            }
            if (body_bytes(&l, a, npend, pend, &npend))
                break;
        }
    }
    link_close(&l);
    if (rc) {
        snprintf(err, room, "the printer's answer broke off");
        free(a->body);
        a->body = NULL;
        return -1;
    }
    if (a->http != 200) {
        snprintf(err, room, "the printer answered HTTP %d", a->http);
        free(a->body);
        a->body = NULL;
        return -1;
    }
    return 0;
}

/* ---- an answer's attributes ------------------------------------------------------------------- */

struct value {
    int tag;
    char name[48];                          /* the attribute's (an additional value: the one before's) */
    const uint8_t *v;
    unsigned n;
};

/* the answer's status, and each value through fn */
static int walk(const struct answer *a, void (*fn)(const struct value *, void *), void *ud)
{
    if (a->len < 8)
        return -1;
    int status = a->body[2] << 8 | a->body[3];
    size_t at = 8;
    struct value v = { 0 };
    while (at < a->len) {
        int tag = a->body[at++];
        if (tag == TAG_END)
            break;
        if (tag < 0x10)
            continue;                       /* a group's delimiter */
        if (at + 2 > a->len)
            break;
        unsigned nl = (unsigned)(a->body[at] << 8 | a->body[at + 1]);
        at += 2;
        if (at + nl + 2 > a->len)
            break;
        if (nl) {
            size_t k = nl < sizeof(v.name) - 1 ? nl : sizeof(v.name) - 1;
            memcpy(v.name, a->body + at, k);
            v.name[k] = 0;
        }
        at += nl;
        unsigned vl = (unsigned)(a->body[at] << 8 | a->body[at + 1]);
        at += 2;
        if (at + vl > a->len)
            break;
        v.tag = tag, v.v = a->body + at, v.n = vl;
        at += vl;
        if (fn)
            fn(&v, ud);
    }
    return status;
}

static int ival(const struct value *v)
{
    return v->n == 4 ? (int)((uint32_t)v->v[0] << 24 | (uint32_t)v->v[1] << 16 | (uint32_t)v->v[2] << 8 | v->v[3]) : 0;
}

static int is(const struct value *v, const char *name)
{
    return !strcmp(v->name, name);
}

static int sval(const struct value *v, const char *s)
{
    return v->n == strlen(s) && !memcmp(v->v, s, v->n);
}

static void words_add(char *words, size_t room, const char *w)
{
    size_t n = strlen(w);
    for (const char *s = words; (s = strstr(s, w)); s += n)
        if ((s == words || s[-1] == ' ') && (s[n] == 0 || s[n] == ' '))
            return;
    if (strlen(words) + n + 2 > room)
        return;
    if (*words)
        strcat(words, " ");
    strcat(words, w);
}

struct query {
    VDI_PRINTER *p;
    char *state;
    size_t state_room;
    int ndpi, nmedia;
};

static void query_value(const struct value *v, void *ud)
{
    struct query *q = ud;
    VDI_PRINTER *p = q->p;
    if (is(v, "printer-make-and-model") && (v->tag == T_TEXT || v->tag == T_NAME)) {
        size_t k = v->n < sizeof(p->make) - 1 ? v->n : sizeof(p->make) - 1;
        memcpy(p->make, v->v, k);
        p->make[k] = 0;
    } else if (is(v, "document-format-supported") && v->tag == T_MIME) {
        if (sval(v, "application/pdf"))
            words_add(p->pdl, sizeof(p->pdl), "pdf");
        else if (sval(v, "image/pwg-raster"))
            words_add(p->pdl, sizeof(p->pdl), "pwg");
        else if (sval(v, "image/urf"))
            words_add(p->pdl, sizeof(p->pdl), "urf");
        else if (sval(v, "application/vnd.hp-PCL") || sval(v, "application/vnd.hp-pcl"))
            words_add(p->pdl, sizeof(p->pdl), "pcl");
        else if (sval(v, "text/plain"))
            words_add(p->pdl, sizeof(p->pdl), "text");
    } else if ((is(v, "pwg-raster-document-resolution-supported") || is(v, "printer-resolution-supported")) &&
               v->tag == T_RESOLUTION && v->n == 9 && v->v[8] == 3) {
        int d = ival(&(struct value){ 0, "", v->v, 4 });
        int have = 0;
        for (int k = 0; k < q->ndpi; k++)
            have |= p->dpi[k] == d;
        if (!have && q->ndpi < 3 && d >= 72 && d <= 1200)
            p->dpi[q->ndpi++] = (short)d;
    } else if (is(v, "color-supported") && v->tag == T_BOOLEAN && v->n == 1) {
        p->color = v->v[0] != 0;
    } else if (is(v, "sides-supported") && v->tag == T_KEYWORD) {
        if (sval(v, "two-sided-long-edge"))
            p->duplex = 1;
    } else if (is(v, "media-supported") && v->tag == T_KEYWORD && q->nmedia < VDI_PRN_MEDIA &&
               v->n < sizeof(p->media[0])) {
        memcpy(p->media[q->nmedia], v->v, v->n);
        p->media[q->nmedia++][v->n] = 0;
    } else if (is(v, "media-default") && v->tag == T_KEYWORD && v->n < sizeof(p->media_default)) {
        memcpy(p->media_default, v->v, v->n);
        p->media_default[v->n] = 0;
    } else if (is(v, "printer-state") && v->tag == T_ENUM && q->state) {
        int s = ival(v);
        snprintf(q->state, q->state_room, "%s", s == 3 ? "idle" : s == 4 ? "printing" : s == 5 ? "stopped" : "?");
    }
}

int ipp_query(const char *uri, VDI_PRINTER *p, char *state, size_t state_room, char *err, size_t err_room)
{
    struct buf b = { 0 };
    begin(&b, 0x000B, uri);                 /* Get-Printer-Attributes */
    attr_s(&b, T_NAME, "requesting-user-name", "user");
    static const char *const want[] = {
        "printer-make-and-model", "document-format-supported", "printer-resolution-supported",
        "pwg-raster-document-resolution-supported", "color-supported", "sides-supported", "media-supported",
        "media-default", "printer-state", "urf-supported",
    };
    for (size_t k = 0; k < sizeof(want) / sizeof(want[0]); k++)
        attr_s(&b, T_KEYWORD, k ? "" : "requested-attributes", want[k]);
    put8(&b, TAG_END);
    struct answer a;
    int rc = post(uri, &b, NULL, &a, err, err_room);
    free(b.b);
    if (rc)
        return -1;
    VDI_PRINTER keep = *p;
    p->pdl[0] = p->make[0] = p->media_default[0] = 0;
    memset(p->dpi, 0, sizeof(p->dpi));
    memset(p->media, 0, sizeof(p->media));
    p->color = p->duplex = 0;
    struct query q = { p, state, state_room, 0, 0 };
    int status = walk(&a, query_value, &q);
    free(a.body);
    if (status < 0 || status >= 0x0100) {
        *p = keep;
        snprintf(err, err_room, "the printer refused the question (IPP status %04X)", status < 0 ? 0xFFFF : status);
        return -1;
    }
    if (!p->dpi[0])
        p->dpi[0] = 300;
    if (!p->media_default[0] && p->media[0][0])
        snprintf(p->media_default, sizeof(p->media_default), "%s", p->media[0]);
    return 0;
}

/* ---- a job ------------------------------------------------------------------------------------- */

struct printed {
    int job_id, job_state;
};

static void print_value(const struct value *v, void *ud)
{
    struct printed *r = ud;
    if (is(v, "job-id") && v->tag == T_INTEGER)
        r->job_id = ival(v);
    else if (is(v, "job-state") && v->tag == T_ENUM)
        r->job_state = ival(v);
}

int ipp_print(const char *uri, const char *path, const char *mime, const struct job *j, int copies_by_printer,
              int *job_id, char *err, size_t err_room)
{
    struct buf b = { 0 };
    begin(&b, 0x0002, uri);                 /* Print-Job */
    attr_s(&b, T_NAME, "requesting-user-name", "user");
    attr_s(&b, T_NAME, "job-name", j->title[0] ? j->title : j->name);
    attr_s(&b, T_MIME, "document-format", mime);
    put8(&b, TAG_JOB);
    if (copies_by_printer && j->copies > 1)
        attr_i(&b, T_INTEGER, "copies", j->copies);
    if (j->sides[0] && strcmp(j->sides, "one-sided"))
        attr_s(&b, T_KEYWORD, "sides", j->sides);
    if (j->media[0])
        attr_s(&b, T_KEYWORD, "media", j->media);
    attr_s(&b, T_KEYWORD, "print-color-mode", j->color ? "color" : "monochrome");
    put8(&b, TAG_END);
    struct answer a;
    int rc = post(uri, &b, path, &a, err, err_room);
    free(b.b);
    if (rc)
        return -1;
    struct printed r = { 0, 0 };
    int status = walk(&a, print_value, &r);
    free(a.body);
    if (status == 0x0507 || status == 0x0506) {     /* server-error-busy, not accepting jobs */
        snprintf(err, err_room, "the printer is busy");
        return 1;
    }
    if (status < 0 || status >= 0x0100) {
        snprintf(err, err_room, "the printer refused the job (IPP status %04X)", status < 0 ? 0xFFFF : status);
        return -1;
    }
    if (job_id)
        *job_id = r.job_id;
    /* until it is printed: Get-Job-Attributes, a minute at most */
    for (int t = 0; t < 60 && r.job_id > 0 && r.job_state < 7; t++) {
        struct buf q = { 0 };
        begin(&q, 0x0009, uri);
        attr_i(&q, T_INTEGER, "job-id", r.job_id);
        attr_s(&q, T_NAME, "requesting-user-name", "user");
        attr_s(&q, T_KEYWORD, "requested-attributes", "job-state");
        put8(&q, TAG_END);
        char e2[128];
        struct answer qa;
        rc = post(uri, &q, NULL, &qa, e2, sizeof(e2));
        free(q.b);
        if (rc)
            break;
        walk(&qa, print_value, &r);
        free(qa.body);
        if (r.job_state < 7)
            sleep(1);                                   /* a second */
    }
    if (r.job_state == 8 || r.job_state == 7) {     /* aborted, canceled */
        snprintf(err, err_room, "the printer %s the job", r.job_state == 8 ? "aborted" : "canceled");
        return -1;
    }
    return 0;
}
