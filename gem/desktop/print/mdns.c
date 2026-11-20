/* GemX -- printing's discovery: DNS-SD over multicast DNS (the bare-metal edition's progs/print, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One question for _ipp._tcp.local, _ipps._tcp.local and
 * _pdl-datastream._tcp.local's PTR records, sent to 224.0.0.251:5353 from
 * a port of its own -- RFC 6762's one-shot query: each responder answers
 * to that port, unicast, its PTR, SRV, TXT and A records together (no
 * group to join: lwIP's IGMP not needed).  Asked at extra too ("host:port",
 * a responder taking unicast queries: the gates', through QEMU's network,
 * which carries no multicast).  Each instance found: its name, its address
 * (ipp://address:port/rp -- the TXT record's rp, else ipp/print;
 * socket://address:port for a raw port alone), its make (ty), what it
 * takes (pdl), colour and both sides (Color, Duplex).
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "print.h"

#define MAXREC  64

struct rec {
    char name[128];                         /* its owner, dotted */
    int type;
    char target[128];                       /* PTR's, SRV's */
    int port;                               /* SRV's */
    uint32_t addr;                          /* A's, network order */
    char txt[384];                          /* TXT's strings, '\n' between */
};

static void qname(uint8_t *p, size_t *n, const char *name)
{
    while (*name) {
        const char *dot = strchr(name, '.');
        size_t l = dot ? (size_t)(dot - name) : strlen(name);
        p[(*n)++] = (uint8_t)l;
        memcpy(p + *n, name, l);
        *n += l;
        name += l + (dot ? 1 : 0);
    }
    p[(*n)++] = 0;
}

/* a name at *at in the message, its compression followed; 0, or -1 */
static int rname(const uint8_t *m, size_t len, size_t *at, char *out, size_t room)
{
    size_t p = *at, o = 0;
    int jumped = 0, hops = 0;
    out[0] = 0;
    while (p < len) {
        unsigned l = m[p];
        if (l == 0) {
            p++;
            break;
        }
        if ((l & 0xC0) == 0xC0) {
            if (p + 1 >= len || ++hops > 16)
                return -1;
            if (!jumped)
                *at = p + 2;
            jumped = 1;
            p = ((l & 0x3F) << 8) | m[p + 1];
            continue;
        }
        p++;
        if (p + l > len)
            return -1;
        if (o && o + 1 < room)
            out[o++] = '.';
        for (unsigned k = 0; k < l && o + 1 < room; k++)
            out[o++] = (char)m[p + k];
        out[o] = 0;
        p += l;
    }
    if (!jumped)
        *at = p;
    return 0;
}

static int parse(const uint8_t *m, size_t len, struct rec *recs, int n)
{
    if (len < 12 || !(m[2] & 0x80))
        return n;                           /* not an answer */
    unsigned qd = (unsigned)(m[4] << 8 | m[5]);
    unsigned rr = (unsigned)((m[6] << 8 | m[7]) + (m[8] << 8 | m[9]) + (m[10] << 8 | m[11]));
    size_t at = 12;
    char tmp[128];
    for (unsigned k = 0; k < qd; k++) {
        if (rname(m, len, &at, tmp, sizeof(tmp)))
            return n;
        at += 4;
    }
    for (unsigned k = 0; k < rr && n < MAXREC; k++) {
        struct rec r;
        memset(&r, 0, sizeof(r));
        if (rname(m, len, &at, r.name, sizeof(r.name)) || at + 10 > len)
            return n;
        r.type = m[at] << 8 | m[at + 1];
        unsigned rdl = (unsigned)(m[at + 8] << 8 | m[at + 9]);
        at += 10;
        if (at + rdl > len)
            return n;
        size_t rd = at;
        at += rdl;
        if (r.type == 12) {                 /* PTR */
            if (rname(m, len, &rd, r.target, sizeof(r.target)))
                continue;
        } else if (r.type == 33 && rdl >= 7) {      /* SRV: priority, weight, port, target */
            r.port = m[rd + 4] << 8 | m[rd + 5];
            size_t t = rd + 6;
            if (rname(m, len, &t, r.target, sizeof(r.target)))
                continue;
        } else if (r.type == 16) {          /* TXT */
            size_t o = 0;
            for (size_t p = rd; p < rd + rdl;) {
                unsigned l = m[p++];
                for (unsigned i = 0; i < l && p < rd + rdl && o + 2 < sizeof(r.txt); i++)
                    r.txt[o++] = (char)m[p++];
                if (o + 1 < sizeof(r.txt))
                    r.txt[o++] = '\n';
            }
            r.txt[o] = 0;
        } else if (r.type == 1 && rdl == 4) {       /* A */
            memcpy(&r.addr, m + rd, 4);
        } else {
            continue;
        }
        int dup = 0;
        for (int i = 0; i < n && !dup; i++)
            dup = recs[i].type == r.type && !strcasecmp(recs[i].name, r.name) &&
                  !strcmp(recs[i].target, r.target) && recs[i].addr == r.addr;
        if (!dup)
            recs[n++] = r;
    }
    return n;
}

static const char *txt_get(const char *txt, const char *key, char *out, size_t room)
{
    size_t kl = strlen(key);
    out[0] = 0;
    for (const char *s = txt; s && *s;) {
        const char *e = strchr(s, '\n');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        if (l > kl && s[kl] == '=' && !strncasecmp(s, key, kl)) {
            size_t v = l - kl - 1 < room - 1 ? l - kl - 1 : room - 1;
            memcpy(out, s + kl + 1, v);
            out[v] = 0;
            return out;
        }
        s = e ? e + 1 : NULL;
    }
    return NULL;
}

static void pdl_words(const char *mimes, char *out, size_t room)
{
    out[0] = 0;
    static const char *const map[][2] = {
        { "application/pdf", "pdf" }, { "image/pwg-raster", "pwg" }, { "image/urf", "urf" },
        { "application/vnd.hp-PCL", "pcl" }, { "application/vnd.hp-pcl", "pcl" },
        { "application/vnd.epson.escpr", "escpr" }, { "text/plain", "text" },
    };
    for (size_t k = 0; k < sizeof(map) / sizeof(map[0]); k++)
        if (strstr(mimes, map[k][0]) && !strstr(out, map[k][1]) && strlen(out) + strlen(map[k][1]) + 2 < room) {
            if (*out)
                strcat(out, " ");
            strcat(out, map[k][1]);
        }
}

int mdns_find(struct found *list, int max, int ms, const char *extra)
{
    static const char *const types[] = { "_ipp._tcp.local", "_ipps._tcp.local", "_pdl-datastream._tcp.local" };
    uint8_t q[512];
    size_t n = 12;
    memset(q, 0, 12);
    q[5] = 3;                               /* three questions */
    for (int k = 0; k < 3; k++) {
        qname(q, &n, types[k]);
        q[n++] = 0, q[n++] = 12;            /* PTR */
        q[n++] = 0x80, q[n++] = 1;          /* IN, a unicast answer asked for (QU) */
    }
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0)
        return 0;
    struct sockaddr_in me = { 0 };
    me.sin_family = AF_INET;
    bind(s, (struct sockaddr *)&me, sizeof(me));
    struct sockaddr_in to = { 0 };
    to.sin_family = AF_INET;
    to.sin_port = htons(5353);
    to.sin_addr.s_addr = inet_addr("224.0.0.251");
    sendto(s, q, n, 0, (struct sockaddr *)&to, sizeof(to));
    if (extra && *extra) {
        char host[64];
        int port = 5353;
        snprintf(host, sizeof(host), "%s", extra);
        char *c = strchr(host, ':');
        if (c) {
            *c = 0;
            port = atoi(c + 1);
        }
        struct sockaddr_in x = { 0 };
        x.sin_family = AF_INET;
        x.sin_port = htons((unsigned short)port);
        x.sin_addr.s_addr = inet_addr(host);
        sendto(s, q, n, 0, (struct sockaddr *)&x, sizeof(x));
    }
    static struct rec recs[MAXREC];
    int nrec = 0;
    static uint8_t m[4096];
    struct timeval tv = { 0, 200000 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    for (int waited = 0; waited < ms; waited += 200) {
        for (;;) {
            long k = recv(s, m, sizeof(m), 0);
            if (k <= 0)
                break;
            nrec = parse(m, (size_t)k, recs, nrec);
        }
    }
    close(s);
    /* the instances: each PTR's target, its SRV, its TXT, its host's A */
    int found = 0;
    for (int i = 0; i < nrec && found < max; i++) {
        if (recs[i].type != 12)
            continue;
        const char *inst = recs[i].target, *type = recs[i].name;
        const struct rec *srv = NULL, *txt = NULL, *a = NULL;
        for (int k = 0; k < nrec; k++) {
            if (recs[k].type == 33 && !strcasecmp(recs[k].name, inst))
                srv = &recs[k];
            if (recs[k].type == 16 && !strcasecmp(recs[k].name, inst))
                txt = &recs[k];
        }
        for (int k = 0; srv && k < nrec; k++)
            if (recs[k].type == 1 && !strcasecmp(recs[k].name, srv->target))
                a = &recs[k];
        if (!srv || !a)
            continue;
        struct found f;
        memset(&f, 0, sizeof(f));
        size_t il = strlen(inst), tl = strlen(type);
        size_t nl = il > tl + 1 && !strcasecmp(inst + il - tl, type) ? il - tl - 1 : il;
        if (nl >= sizeof(f.name))
            nl = sizeof(f.name) - 1;
        memcpy(f.name, inst, nl);
        f.name[nl] = 0;
        struct in_addr ia;
        ia.s_addr = a->addr;
        char rp[96] = "ipp/print", v[256];
        const char *t = txt ? txt->txt : "";
        if (txt_get(t, "rp", v, sizeof(v)) && v[0])
            snprintf(rp, sizeof(rp), "%s", v);
        int raw = strstr(type, "_pdl-datastream") != NULL, ipps = strstr(type, "_ipps") != NULL;
        if (raw)
            snprintf(f.uri, sizeof(f.uri), "socket://%s:%d", inet_ntoa(ia), srv->port);
        else
            snprintf(f.uri, sizeof(f.uri), "%s://%s:%d/%s", ipps ? "ipps" : "ipp", inet_ntoa(ia), srv->port, rp);
        if (txt_get(t, "ty", v, sizeof(v)))
            snprintf(f.make, sizeof(f.make), "%s", v);
        if (txt_get(t, "pdl", v, sizeof(v)))
            pdl_words(v, f.pdl, sizeof(f.pdl));
        f.color = txt_get(t, "Color", v, sizeof(v)) && (v[0] == 'T' || v[0] == 't');
        f.duplex = txt_get(t, "Duplex", v, sizeof(v)) && (v[0] == 'T' || v[0] == 't');
        /* one entry a printer: its IPP address before its IPPS one, either before its raw port */
        int at = -1;
        for (int k = 0; k < found; k++)
            if (!strcmp(list[k].name, f.name))
                at = k;
        if (at < 0) {
            list[found++] = f;
        } else if ((!strncmp(list[at].uri, "socket", 6) && !raw) ||
                   (!strncmp(list[at].uri, "ipps", 4) && !raw && !ipps)) {
            list[at] = f;
        }
    }
    return found;
}
