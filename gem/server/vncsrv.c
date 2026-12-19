/* GemX -- VNCSRV.PRG: GEM's screen over VNC (the bare-metal edition's progs/vncsrv.c, its K9c6, D42, D68; N9e).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * VNCSRV [-p port] [-n count]       /System/GEM/libexec/VNCSRV.PRG, under GEM.PRG
 *
 * RFB 3.8 (3.3 and 3.7 too) on the loopback only: a viewer reaches it
 * through SSH (ssh -L 5900:localhost:5900, sshd's), so it asks no VNC
 * password ("None"): SSH has said who it is and keeps the bytes private.
 *
 *   -p 5900   GEM's screen, mirrored: GEM.PRG's shared screen, mapped here
 *             (gemsys_screen); the viewer's keys and pointer given to GEM.PRG
 *             (ot_remote, the AES's request 143), which takes them from this
 *             program alone, /System/GEM/libexec/VNCSRV.PRG -- a key with its
 *             shift keys and its character's Unicode, as the server's keyboard
 *             makes them (N7j), the pointer where the viewer has it
 *   -n count  end after that many viewers (the gates')
 *
 * What a viewer asks for is sent as it changes, in 64-pixel tiles
 * compared with a copy of what it was last sent, raw, in the pixel format
 * it asks for (true colour, 8, 16 or 32 bits).  A new screen size is
 * followed: the viewer told (DesktopSize), or let go if it cannot be.
 * Each viewer has a thread of its own.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <threads.h>
#include <unistd.h>
#include <aes.h>
#include "../lib/sys/gemsys.h"

#define TILE            64
#define ENC_RAW         0
#define ENC_DESKTOPSIZE (-223)

static mtx_t out_lock, lock, in_lock;   /* the log's; the mirror's; GEM.PRG's calls' (one at a time) */
static int active;                      /* viewers being served (lock) */

static __attribute__((format(printf, 1, 2))) void say(const char *fmt, ...)
{
    va_list ap;
    mtx_lock(&out_lock);
    printf("VNCSRV: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
    fflush(stdout);
    mtx_unlock(&out_lock);
}

/* ---- the machine's screen, mirrored ---- */

static struct {
    uint32_t *fb;
    unsigned w, h, pitch;
    unsigned gen;                       /* a new size: one more */
} mirror;

/* GEM's screen, GEM.PRG's (gemsys_screen): 0, or -1 (none, or not 32 bits a pixel) */
static int mirror_map(void)
{
    void *fb = NULL;
    unsigned w = 0, h = 0, bits = 0;
    size_t pitch = 0;
    if (gemsys_screen(&fb, &w, &h, &bits, &pitch) || !fb || bits != 32)
        return -1;
    if (mirror.fb == fb && w == mirror.w && h == mirror.h)
        return 0;
    mirror.fb = fb;
    mirror.pitch = (unsigned)pitch;
    mirror.w = w;
    mirror.h = h;
    mirror.gen++;
    return 0;
}

/* GEM.PRG told of the viewer's input, one call at a time (the AES's calls are the process's) */
static void remote(short kind, short a, short b, short c, long uc)
{
    mtx_lock(&in_lock);
    ot_remote(kind, a, b, c, uc);
    mtx_unlock(&in_lock);
}

/* ---- a viewer ---- */

struct view {
    int s;
    uint32_t *fb;
    unsigned fw, fh, fpitch, gen;
    uint32_t *shadow;                   /* what it was last sent: 0xFFFFFFFF never */
    uint8_t row[4096 * 4];              /* a row of a rectangle, as sent */
    struct {
        unsigned bpp, big, rmax, gmax, bmax, rs, gs, bs;
    } pf;
    int desktop_size, ctrl, alt, shift;
    unsigned wheel;                     /* RFB's wheel bits (3-6) as last sent */
};

static int sendall(int s, const void *b, size_t n)
{
    const uint8_t *p = b;
    while (n) {
        ssize_t k = send(s, p, n, 0);
        if (k <= 0)
            return -1;
        p += k;
        n -= (size_t)k;
    }
    return 0;
}

static int recvall(int s, void *b, size_t n)
{
    uint8_t *p = b;
    while (n) {
        ssize_t k = recv(s, p, n, 0);
        if (k <= 0)
            return -1;
        p += k;
        n -= (size_t)k;
    }
    return 0;
}

static void put16(uint8_t *p, unsigned v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

/* The view's screen now: 1 if it is another than the view had (a new
 * size), 0 the same, -1 none. */
static int view_screen(struct view *v)
{
    mtx_lock(&lock);
    int rc = mirror_map();
    uint32_t *fb = mirror.fb;
    unsigned w = mirror.w, h = mirror.h, pitch = mirror.pitch, gen = mirror.gen;
    mtx_unlock(&lock);
    if (rc)
        return -1;
    if (v->fb && v->gen == gen)
        return 0;
    int changed = v->fb != NULL;
    free(v->shadow);
    v->shadow = malloc((size_t)w * h * 4);
    if (!v->shadow)
        return -1;
    memset(v->shadow, 0xFF, (size_t)w * h * 4);
    v->fb = fb;
    v->fw = w;
    v->fh = h;
    v->fpitch = pitch;
    v->gen = gen;
    return changed;
}

static size_t pixel_out(struct view *v, uint32_t xrgb, uint8_t *o)
{
    unsigned r = (xrgb >> 16) & 255, g = (xrgb >> 8) & 255, b = xrgb & 255;
    uint32_t x = (r * v->pf.rmax / 255) << v->pf.rs | (g * v->pf.gmax / 255) << v->pf.gs |
                 (b * v->pf.bmax / 255) << v->pf.bs;
    unsigned n = v->pf.bpp / 8;
    for (unsigned i = 0; i < n; i++)
        o[i] = (uint8_t)(v->pf.big ? x >> (8 * (n - 1 - i)) : x >> (8 * i));
    return n;
}

static int send_rect(struct view *v, unsigned x, unsigned y, unsigned w, unsigned h)
{
    uint8_t hd[12];
    put16(hd, x);
    put16(hd + 2, y);
    put16(hd + 4, w);
    put16(hd + 6, h);
    put32(hd + 8, ENC_RAW);
    if (sendall(v->s, hd, 12))
        return -1;
    uint8_t *row = v->row;
    for (unsigned j = 0; j < h; j++) {
        const uint32_t *src = (const uint32_t *)((const uint8_t *)v->fb + (size_t)(y + j) * v->fpitch) + x;
        uint32_t *sh = v->shadow + (size_t)(y + j) * v->fw + x;
        size_t n = 0;
        for (unsigned i = 0; i < w; i++) {
            uint32_t p = src[i] & 0xFFFFFF;
            sh[i] = p;
            n += pixel_out(v, p, row + n);
        }
        if (sendall(v->s, row, n))
            return -1;
    }
    return 0;
}

/* The tiles of (x, y, w, h) not as last sent: up to max, into r[4 * k]. */
static unsigned changed(struct view *v, unsigned x, unsigned y, unsigned w, unsigned h,
                        unsigned *r, unsigned max)
{
    unsigned n = 0;
    for (unsigned ty = y / TILE; ty * TILE < y + h && n < max; ty++)
        for (unsigned tx = x / TILE; tx * TILE < x + w && n < max; tx++) {
            unsigned x0 = tx * TILE, y0 = ty * TILE;
            unsigned x1 = x0 + TILE < v->fw ? x0 + TILE : v->fw, y1 = y0 + TILE < v->fh ? y0 + TILE : v->fh;
            if (x0 < x)
                x0 = x;
            if (y0 < y)
                y0 = y;
            if (x1 > x + w)
                x1 = x + w;
            if (y1 > y + h)
                y1 = y + h;
            if (x0 >= x1 || y0 >= y1)
                continue;
            int diff = 0;
            for (unsigned j = y0; j < y1 && !diff; j++) {
                const uint32_t *src = (const uint32_t *)((const uint8_t *)v->fb + (size_t)j * v->fpitch);
                const uint32_t *sh = v->shadow + (size_t)j * v->fw;
                for (unsigned i = x0; i < x1; i++)
                    if ((src[i] & 0xFFFFFF) != sh[i]) {
                        diff = 1;
                        break;
                    }
            }
            if (diff) {
                r[4 * n] = x0;
                r[4 * n + 1] = y0;
                r[4 * n + 2] = x1 - x0;
                r[4 * n + 3] = y1 - y0;
                n++;
            }
        }
    return n;
}

static int send_update(struct view *v, unsigned x, unsigned y, unsigned w, unsigned h, int incremental)
{
    unsigned *r = malloc(4 * 1024 * sizeof(unsigned));
    if (!r)
        return -1;
    unsigned n;
    if (!incremental) {
        r[0] = x;
        r[1] = y;
        r[2] = w;
        r[3] = h;
        n = w && h ? 1 : 0;
    } else {
        n = changed(v, x, y, w, h, r, 1024);
        if (!n) {
            free(r);
            return 0;                       /* nothing yet: the request waits */
        }
    }
    uint8_t hd[4] = { 0, 0, 0, 0 };
    put16(hd + 2, n);
    int rc = sendall(v->s, hd, 4) ? -1 : 1;
    for (unsigned k = 0; rc > 0 && k < n; k++)
        if (send_rect(v, r[4 * k], r[4 * k + 1], r[4 * k + 2], r[4 * k + 3]))
            rc = -1;
    free(r);
    return rc;
}

static int send_desktop_size(struct view *v)
{
    uint8_t m[16] = { 0, 0, 0, 1 };
    put16(m + 8, v->fw);
    put16(m + 10, v->fh);
    put32(m + 12, (uint32_t)ENC_DESKTOPSIZE);
    return sendall(v->s, m, 16);
}

/* The viewer's shift keys: kept here, given with each key (GEM's shift-key bits), so that a key is Ctrl+W or
 * Alt+X to the AES as it is from the machine's keyboard (D130) */
static void modifier(int *held, int down, uint8_t scancode)
{
    (void)scancode;
    *held = down;
}

static short kstate_of(const struct view *v)
{
    return (short)((v->shift ? 0x02 : 0) | (v->ctrl ? 0x04 : 0) | (v->alt ? 0x08 : 0));
}

/* a letter's scan code on the Atari's keyboard (the PC's, the same) */
static unsigned letter_scan(unsigned c)
{
    static const char rows[] = "qwertyuiop\0asdfghjkl\0zxcvbnm";
    static const unsigned char first[3] = { 0x10, 0x1E, 0x2C };
    c = c >= 'A' && c <= 'Z' ? c + 32 : c;
    const char *r = rows;
    for (int row = 0; row < 3; row++, r += strlen(r) + 1)
        for (int k = 0; r[k]; k++)
            if ((unsigned char)r[k] == c)
                return (unsigned)(first[row] + k);
    return 0;
}

/* An X keysym: the character and scan code (0 and 0: none of its). */
static void keysym(struct view *v, uint32_t sym, int down, unsigned *c, unsigned *scan)
{
    *c = *scan = 0;
    if (sym == 0xffe3 || sym == 0xffe4) {   /* Control */
        modifier(&v->ctrl, down, 0x1d);
        return;
    }
    if (sym == 0xffe9 || sym == 0xffea || sym == 0xffe7 || sym == 0xffe8) {     /* Alt, Meta */
        modifier(&v->alt, down, 0x38);
        return;
    }
    if (sym == 0xffe1 || sym == 0xffe2) {   /* Shift */
        modifier(&v->shift, down, 0x2a);
        return;
    }
    if (!down)
        return;
    /* past ASCII: Latin-1's keysyms, Unicode's (0x01000000 and the code
     * point), X's Greek -- the code point, sent as its UTF-8 (G7a, D75) */
    uint32_t cp = sym >= 0xa0 && sym <= 0xff ? sym : (sym & 0xff000000) == 0x01000000 ? sym & 0xffffff
                : sym >= 0x7c1 && sym <= 0x7d1 ? sym - 0x7c1 + 0x391 : sym == 0x7d2 ? 0x3a3
                : sym >= 0x7d4 && sym <= 0x7d9 ? sym - 0x7d4 + 0x3a4 : sym >= 0x7e1 && sym <= 0x7f1
                ? sym - 0x7e1 + 0x3b1 : sym == 0x7f2 ? 0x3c3 : sym == 0x7f3 ? 0x3c2
                : sym >= 0x7f4 && sym <= 0x7f9 ? sym - 0x7f4 + 0x3c4 : 0;
    if (cp >= 0x80) {
        *c = cp;
        return;
    }
    if (sym >= 0x20 && sym <= 0x7e) {
        *c = sym;
        *scan = letter_scan(*c);
        if (v->alt && *scan) {              /* Alt and a letter: no character, the scan code (as the keyboard's) */
            *c = 0;
            return;
        }
        if (v->ctrl && ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')))
            *c &= 0x1f;                     /* Ctrl-C a Ctrl-C */
        return;
    }
    static const struct { uint32_t sym; uint8_t c, scan; } map[] = {
        { 0xff0d, '\r', 0x1c }, { 0xff08, 8, 0x0e }, { 0xff09, 9, 0x0f }, { 0xff1b, 27, 0x01 },
        { 0xffff, 127, 0x53 }, { 0xff51, 0, 0x4b }, { 0xff52, 0, 0x48 }, { 0xff53, 0, 0x4d },
        { 0xff54, 0, 0x50 }, { 0xff50, 0, 0x47 }, { 0xff57, 0, 0x4f }, { 0xff55, 0, 0x49 },
        { 0xff56, 0, 0x51 }, { 0xff63, 0, 0x52 }, { 0xff8d, '\r', 0x72 },
    };
    for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (map[i].sym == sym) {
            *c = map[i].c;
            *scan = map[i].scan;
            return;
        }
    if (sym >= 0xffbe && sym <= 0xffc7)
        *scan = 0x3b + (sym - 0xffbe);      /* F1-F10 */
}

static void key(struct view *v, uint32_t sym, int down)
{
    unsigned c, scan;
    keysym(v, sym, down, &c, &scan);
    if (!c && !scan)
        return;
    if (c >= 0x80) {                        /* a code point: no byte of GEM's, its Unicode (N7j) */
        remote(1, (short)(scan << 8), kstate_of(v), 0, (long)c);
        return;
    }
    remote(1, (short)(scan << 8 | c), kstate_of(v), 0, c >= 0x20 && c != 0x7f ? (long)c : 0);
}

static int handshake(struct view *v)
{
    char ver[12];
    if (sendall(v->s, "RFB 003.008\n", 12) || recvall(v->s, ver, 12) || memcmp(ver, "RFB 003.", 8))
        return -1;
    int minor = (ver[8] - '0') * 100 + (ver[9] - '0') * 10 + (ver[10] - '0');
    if (minor >= 7) {
        uint8_t t[2] = { 1, 1 };            /* one type: None */
        uint8_t pick;
        if (sendall(v->s, t, 2) || recvall(v->s, &pick, 1) || pick != 1)
            return -1;
        if (minor >= 8) {
            uint8_t ok[4] = { 0, 0, 0, 0 };
            if (sendall(v->s, ok, 4))
                return -1;
        }
    } else {
        uint8_t t[4] = { 0, 0, 0, 1 };
        if (sendall(v->s, t, 4))
            return -1;
    }
    uint8_t shared;
    if (recvall(v->s, &shared, 1))
        return -1;
    const char *name = "GemX";
    size_t nl = strlen(name);
    uint8_t si[24 + 16];
    memset(si, 0, sizeof(si));
    put16(si, v->fw);
    put16(si + 2, v->fh);
    si[4] = 32;                             /* bits a pixel */
    si[5] = 24;                             /* depth */
    si[7] = 1;                              /* true colour, little-endian */
    put16(si + 8, 255);
    put16(si + 10, 255);
    put16(si + 12, 255);
    si[14] = 16;
    si[15] = 8;
    si[16] = 0;
    put32(si + 20, (uint32_t)nl);
    memcpy(si + 24, name, nl);
    v->pf.bpp = 32;
    v->pf.big = 0;
    v->pf.rmax = v->pf.gmax = v->pf.bmax = 255;
    v->pf.rs = 16;
    v->pf.gs = 8;
    v->pf.bs = 0;
    return sendall(v->s, si, 24 + nl);
}

static int viewer(void *arg)
{
    struct view *v = arg;
    if (view_screen(v) < 0 || handshake(v)) {
        say("a viewer did not say hello");
        goto out;
    }
    say("a viewer; the screen %ux%u", v->fw, v->fh);
    int want = 0, incr = 0, resized = 0;
    unsigned wx = 0, wy = 0, ww = 0, wh = 0;
    for (;;) {
        struct pollfd p = { v->s, POLLIN, 0 };
        int k = poll(&p, 1, 50);
        if (k > 0) {
            uint8_t type;
            if (recvall(v->s, &type, 1))
                break;
            uint8_t b[20];
            if (type == 0) {                /* SetPixelFormat */
                if (recvall(v->s, b, 19))
                    break;
                unsigned bpp = b[3];
                if (!b[6] || (bpp != 8 && bpp != 16 && bpp != 32)) {
                    say("a viewer's pixel format refused (%u bits)", bpp);
                    break;
                }
                v->pf.bpp = bpp;
                v->pf.big = b[5];
                v->pf.rmax = (unsigned)(b[7] << 8 | b[8]);
                v->pf.gmax = (unsigned)(b[9] << 8 | b[10]);
                v->pf.bmax = (unsigned)(b[11] << 8 | b[12]);
                v->pf.rs = b[13];
                v->pf.gs = b[14];
                v->pf.bs = b[15];
            } else if (type == 2) {         /* SetEncodings */
                if (recvall(v->s, b, 3))
                    break;
                unsigned n = (unsigned)(b[1] << 8 | b[2]);
                for (unsigned i = 0; i < n; i++) {
                    uint8_t e[4];
                    if (recvall(v->s, e, 4))
                        goto gone;
                    int32_t enc = (int32_t)((uint32_t)e[0] << 24 | (uint32_t)e[1] << 16 | e[2] << 8 | e[3]);
                    if (enc == ENC_DESKTOPSIZE)
                        v->desktop_size = 1;
                }
            } else if (type == 3) {         /* FramebufferUpdateRequest */
                if (recvall(v->s, b, 9))
                    break;
                incr = b[0];
                wx = (unsigned)(b[1] << 8 | b[2]);
                wy = (unsigned)(b[3] << 8 | b[4]);
                ww = (unsigned)(b[5] << 8 | b[6]);
                wh = (unsigned)(b[7] << 8 | b[8]);
                want = 1;
            } else if (type == 4) {         /* KeyEvent */
                if (recvall(v->s, b, 7))
                    break;
                key(v, (uint32_t)b[3] << 24 | (uint32_t)b[4] << 16 | (uint32_t)b[5] << 8 | b[6], b[0]);
            } else if (type == 5) {         /* PointerEvent: RFB's buttons left, middle, right */
                if (recvall(v->s, b, 5))
                    break;
                unsigned m = b[0], buttons = (m & 1) | (m & 4 ? 2 : 0) | (m & 2 ? 4 : 0);
                remote(3, (short)(b[1] << 8 | b[2]), (short)(b[3] << 8 | b[4]), (short)(buttons & 3), 0);
                /* the wheel: bits 3 and 4 up and down, 5 and 6 left and right, each notch a press -- three lines */
                for (int k = 3; k <= 6; k++)
                    if ((m >> k & 1) && !(v->wheel >> k & 1))
                        remote(4, (short)(k == 3 || k == 5 ? -3 : 3), (short)(k >= 5), 0, 0);
                v->wheel = m & 0x78;
            } else if (type == 6) {         /* ClientCutText: not taken */
                if (recvall(v->s, b, 7))
                    break;
                uint32_t n = (uint32_t)b[3] << 24 | (uint32_t)b[4] << 16 | (uint32_t)b[5] << 8 | b[6];
                if (n > 1 << 20)
                    break;
                while (n) {
                    uint8_t t[256];
                    size_t m = n < sizeof(t) ? n : sizeof(t);
                    if (recvall(v->s, t, m))
                        goto gone;
                    n -= (uint32_t)m;
                }
            } else {
                say("a viewer's message %u not known", type);
                break;
            }
        } else if (k < 0) {
            break;
        }
        int r = view_screen(v);
        if (r < 0)
            break;
        if (r == 1) {                       /* a new size: told at the next request */
            if (!v->desktop_size) {
                say("the screen's size changed; the viewer cannot follow");
                break;
            }
            resized = 1;
        }
        if (want && resized) {
            if (send_desktop_size(v))
                break;
            resized = want = 0;
        } else if (want) {
            if (wx >= v->fw || wy >= v->fh)
                ww = wh = 0;
            if (wx + ww > v->fw)
                ww = v->fw - wx;
            if (wy + wh > v->fh)
                wh = v->fh - wy;
            int sent = send_update(v, wx, wy, ww, wh, incr);
            if (sent < 0)
                break;
            if (sent)
                want = 0;
        }
    }
gone:
    /* the shift keys the viewer held let go */
    modifier(&v->ctrl, 0, 0x1d);
    modifier(&v->alt, 0, 0x38);
    modifier(&v->shift, 0, 0x2a);
    say("the viewer gone");
out:
    mtx_lock(&lock);
    active--;
    mtx_unlock(&lock);
    close(v->s);
    free(v->shadow);
    free(v);
    return 0;
}

static int listener(int port)
{
    int l = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(l, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in me;
    memset(&me, 0, sizeof(me));
    me.sin_family = AF_INET;
    me.sin_port = htons((uint16_t)port);
    me.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (l < 0 || bind(l, (struct sockaddr *)&me, sizeof(me)) || listen(l, 4)) {
        say("not listening on 127.0.0.1:%d", port);
        return -1;
    }
    return l;
}

int main(int argc, char **argv)
{
    int port = 5900, stop_after = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-p"))
            port = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "-n"))
            stop_after = atoi(argv[i + 1]);
    }
    mtx_init(&out_lock, mtx_plain);
    mtx_init(&lock, mtx_plain);
    mtx_init(&in_lock, mtx_plain);
    if (appl_init() < 0) {                  /* GEM.PRG's: its screen, and its ear for the viewer's input */
        say("no GEM");
        return 1;
    }
    if (mirror_map() < 0) {
        say("no screen of 32 bits a pixel");
        return 1;
    }
    int l = listener(port);
    if (l < 0)
        return 1;
    say("the screen %ux%u; listening on 127.0.0.1:%d", mirror.w, mirror.h, port);
    int served = 0;
    while (!stop_after || served < stop_after) {
        int c = accept(l, NULL, NULL);
        if (c < 0)
            continue;
        struct view *v = calloc(1, sizeof(*v));
        if (!v) {
            close(c);
            continue;
        }
        v->s = c;
        thrd_t t;
        mtx_lock(&lock);
        active++;
        mtx_unlock(&lock);
        if (thrd_create(&t, viewer, v) == thrd_success) {
            thrd_detach(t);
        } else {
            mtx_lock(&lock);
            active--;
            mtx_unlock(&lock);
            close(c);
            free(v);
        }
        served++;
    }
    /* the gates': every viewer gone */
    for (;;) {
        mtx_lock(&lock);
        int busy = active;
        mtx_unlock(&lock);
        if (!busy)
            break;
        usleep(100000);
    }
    close(l);
    say("%d viewer%s; done", served, served == 1 ? "" : "s");
    appl_exit();
    return 0;
}
