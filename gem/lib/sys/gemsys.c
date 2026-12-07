/*
 * gemsys.c - what GEM asks of the system, on Linux (N6a; from
 * the bare-metal edition's, C9b3)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See gemsys.h.  In libvdi, for it and for what is over it (libaes,
 * GEM.PRG).  GEM is a display service (plan, D16): GEM.PRG listens on an
 * AF_UNIX socket; each program has one connection, made the first time
 * its AES or VDI needs the server.  At connect the server gives the
 * program its slot and two file descriptors (SCM_RIGHTS): its shared
 * state (struct gem_state, gemshm.h) and the screen, both memfds.  A
 * call goes as before -- its words and data into the program's slot --
 * and the socket carries the signals: a byte 'A' from the program (a call
 * asked), 'W' (wake: the cursor's changes), 'R' from the server (the
 * call answered).  The connection closing is the program's end: the
 * server cleans up at once.
 */

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <osbind.h>
#include <mintbind.h>
#include "gemsys.h"
#include "../aes/gemshm.h"

#define EACCDN          (-36)

/* ---- the connection ------------------------------------------------------------ */

/* a memfd's size in whole pages: a mapping is used only within its file's size,
 * the mapping's length rounded up to a page */
static size_t pages(size_t n)
{
    size_t pg = (size_t)sysconf(_SC_PAGESIZE);
    return (n + pg - 1) / pg * pg;
}

static int conn = -1;                   /* the program's connection to GEM.PRG */
static int conn_tried;
static int my_slot = -1;
static struct gem_state *gem;           /* the server's state, mapped */

/* the screen: the server's memfd, mapped (the server's own, or a program's
 * without a server: its private one) */
static int scr_fd = -1;
static void *scr_fb;
static unsigned scr_w, scr_h;
static struct gem_dirty *scr_dirty;     /* the page of dirty tiles after the pixels (N6b) */
static unsigned want_w, want_h;         /* the server's display's size (gemsys_set_size) */
static int serving;                     /* this process is GEM.PRG */

const char *gemsys_socket_path(void)
{
    const char *p = getenv("GEM_SOCKET");
    return p && *p ? p : GEM_SOCKET_PATH;
}

static int unix_socket(struct sockaddr_un *a)
{
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    memset(a, 0, sizeof(*a));
    a->sun_family = AF_UNIX;
    snprintf(a->sun_path, sizeof(a->sun_path), "%s", gemsys_socket_path());
    return s;
}

/* the hello: the slot, the screen's size, the two fds */
struct hello {
    char     magic[8];
    int32_t  slot;
    uint32_t w, h;
};

/* the screen's memfd: the pixels, then a page (or more) of dirty tiles */
static size_t dirty_size(unsigned w, unsigned h)
{
    return sizeof(struct gem_dirty) + (size_t)((w + GEM_TILE_W - 1) / GEM_TILE_W) * ((h + GEM_TILE_H - 1) / GEM_TILE_H);
}

static size_t screen_size(unsigned w, unsigned h)
{
    return pages((size_t)w * h * 4) + pages(dirty_size(w, h));
}

static int map_screen(int fd, unsigned w, unsigned h)
{
    void *a = mmap(NULL, screen_size(w, h), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (a == MAP_FAILED)
        return -1;
    scr_fd = fd;
    scr_fb = a;
    scr_w = w;
    scr_h = h;
    scr_dirty = (struct gem_dirty *)(void *)((uint8_t *)a + pages((size_t)w * h * 4));
    return 0;
}

struct gem_state *gemsys_gem(int *slot)
{
    if (gem || conn_tried || serving) {
        if (slot)
            *slot = my_slot;
        return gem;
    }
    conn_tried = 1;
    struct sockaddr_un a;
    int s = unix_socket(&a);
    if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof(a)) < 0) {
        if (s >= 0)
            close(s);
        return NULL;
    }
    struct hello h;
    char cbuf[CMSG_SPACE(2 * sizeof(int))];
    struct iovec iov = { &h, sizeof(h) };
    struct msghdr m;
    memset(&m, 0, sizeof(m));
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    m.msg_control = cbuf;
    m.msg_controllen = sizeof(cbuf);
    ssize_t n = recvmsg(s, &m, MSG_CMSG_CLOEXEC);
    struct cmsghdr *c = CMSG_FIRSTHDR(&m);
    if (n != (ssize_t)sizeof(h) || memcmp(h.magic, GEM_MAGIC, 8) || !c || c->cmsg_type != SCM_RIGHTS ||
        c->cmsg_len != CMSG_LEN(2 * sizeof(int))) {
        close(s);
        return NULL;                    /* no slot free, or not GEM */
    }
    int fds[2];
    memcpy(fds, CMSG_DATA(c), sizeof(fds));
    struct gem_state *g = mmap(NULL, sizeof(*g), PROT_READ | PROT_WRITE, MAP_SHARED, fds[0], 0);
    close(fds[0]);
    if (g == MAP_FAILED || g->size != sizeof(*g)) {
        close(fds[1]);
        close(s);
        return NULL;
    }
    if (scr_fd < 0 && map_screen(fds[1], h.w, h.h) < 0) {
        close(fds[1]);
        close(s);
        return NULL;
    }
    else if (scr_fd != fds[1])
        close(fds[1]);                  /* a screen of its own before: kept */
    conn = s;
    my_slot = h.slot;
    gem = g;
    if (slot)
        *slot = my_slot;
    return gem;
}

int gemsys_ask(void)
{
    return conn >= 0 && send(conn, "A", 1, MSG_NOSIGNAL) == 1 ? 0 : -1;     /* the server gone: -1, no SIGPIPE */
}

void gemsys_wake(void)
{
    if (conn >= 0)
        (void)send(conn, "W", 1, MSG_NOSIGNAL);
}

int gemsys_wait(void)
{
    char b;
    for (;;) {
        ssize_t n = read(conn, &b, 1);
        if (n == 1 && b == 'R')
            return 0;
        if (n == 0 || (n < 0 && errno != EINTR))
            return -1;                  /* the server gone */
    }
}

/* ---- GEM.PRG's side -------------------------------------------------------------- */

static int listen_fd = -1;
static int state_fd = -1;

struct gem_state *gemsys_serve(void)
{
    struct sockaddr_un a;
    int s = unix_socket(&a);
    if (s < 0)
        return NULL;
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) == 0) {
        close(s);                       /* one runs already */
        return NULL;
    }
    unlink(a.sun_path);                 /* one left by a server that died */
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0 || chmod(a.sun_path, 0600) < 0 || listen(s, 16) < 0) {
        fprintf(stderr, "GEM: %s: %s\n", a.sun_path, strerror(errno));
        close(s);
        return NULL;
    }
    int fd = memfd_create("GEM", MFD_CLOEXEC);
    if (fd < 0 || ftruncate(fd, (off_t)pages(sizeof(struct gem_state))) < 0) {
        fprintf(stderr, "GEM: its state (memfd): %s\n", strerror(errno));
        close(s);
        return NULL;
    }
    struct gem_state *g = mmap(NULL, sizeof(*g), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (g == MAP_FAILED) {
        fprintf(stderr, "GEM: its state (mmap): %s\n", strerror(errno));
        close(fd);
        close(s);
        return NULL;
    }
    serving = 1;
    listen_fd = s;
    state_fd = fd;
    gem = g;
    return g;
}

int gemsys_listen_fd(void)
{
    return listen_fd;
}

int gemsys_accept(int slot)
{
    int c = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
    if (c < 0)
        return -1;
    struct ucred cr;                    /* GemX: Linux's peer credentials */
    socklen_t crn = sizeof(cr);
    if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &crn) < 0 || cr.uid != geteuid()) {
        close(c);                       /* the session's person's programs only */
        return -1;
    }
    if (slot < 0) {                     /* no slot free: closed with no hello */
        close(c);
        return -1;
    }
    struct hello h;
    memcpy(h.magic, GEM_MAGIC, 8);
    h.slot = slot;
    h.w = scr_w;
    h.h = scr_h;
    int fds[2] = { state_fd, scr_fd };
    char cbuf[CMSG_SPACE(sizeof(fds))];
    memset(cbuf, 0, sizeof(cbuf));
    struct iovec iov = { &h, sizeof(h) };
    struct msghdr m;
    memset(&m, 0, sizeof(m));
    m.msg_iov = &iov;
    m.msg_iovlen = 1;
    m.msg_control = cbuf;
    m.msg_controllen = sizeof(cbuf);
    struct cmsghdr *cm = CMSG_FIRSTHDR(&m);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(fds));
    memcpy(CMSG_DATA(cm), fds, sizeof(fds));
    if (sendmsg(c, &m, MSG_NOSIGNAL) != (ssize_t)sizeof(h)) {     /* gone already: no SIGPIPE */
        close(c);
        return -1;
    }
    return c;
}

long gemsys_peer_pid(int fd)
{
    struct ucred cr;                    /* GemX: Linux's peer credentials */
    socklen_t n = sizeof(cr);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &n) < 0)
        return -1;
    return (long)cr.pid;
}

void gemsys_answer(int fd)
{
    if (fd >= 0)
        (void)send(fd, "R", 1, MSG_NOSIGNAL);    /* a program gone: no SIGPIPE in the server */
}

/* ---- the screen ------------------------------------------------------------------ */

/* The server's (and a program's without a server): a memfd of XRGB8888,
 * the display's size (gemsys_set_size, N6b), else GEM_MODE's ("1024x768",
 * the default), with the dirty tiles' page after it; a program under
 * GEM.PRG maps the server's. */
void gemsys_set_size(unsigned w, unsigned h)
{
    want_w = w;
    want_h = h;
}

int gemsys_screen(void **fb, unsigned *w, unsigned *h, unsigned *bits, size_t *pitch)
{
    if (scr_fd < 0 && !serving)
        gemsys_gem(NULL);               /* under GEM.PRG: its screen */
    if (scr_fd < 0) {
        unsigned mw = 1024, mh = 768;
        const char *m = getenv("GEM_MODE");
        if (want_w && want_h)
            mw = want_w, mh = want_h;
        else if (m && sscanf(m, "%ux%u", &mw, &mh) != 2)
            mw = 1024, mh = 768;
        if (mw < 320 || mh < 200 || mw > 8192 || mh > 8192)
            mw = 1024, mh = 768;
        int fd = memfd_create("GEM screen", MFD_CLOEXEC);
        if (fd < 0 || ftruncate(fd, (off_t)screen_size(mw, mh)) < 0 || map_screen(fd, mw, mh) < 0) {
            if (fd >= 0)
                close(fd);
            return -1;
        }
        scr_dirty->magic = GEM_DIRTY_MAGIC;
        scr_dirty->tile_w = GEM_TILE_W;
        scr_dirty->tile_h = GEM_TILE_H;
        scr_dirty->cols = (uint16_t)((mw + GEM_TILE_W - 1) / GEM_TILE_W);
        scr_dirty->rows = (uint16_t)((mh + GEM_TILE_H - 1) / GEM_TILE_H);
    }
    *fb = scr_fb;
    *w = scr_w;
    *h = scr_h;
    *bits = 32;
    *pitch = (size_t)scr_w * 4;
    return 0;
}

int gemsys_screen_fd(void)
{
    return scr_fd;
}

struct gem_dirty *gemsys_dirty(void)
{
    return scr_fd >= 0 && scr_dirty && scr_dirty->magic == GEM_DIRTY_MAGIC ? scr_dirty : NULL;
}

/* ---- shared memory by name -------------------------------------------------------- */

/* POSIX shared memory, the one user's: "/gem-UID-NAME" (blanks as '_') */
static void shm_name(char *out, size_t n, const char *name)
{
    int k = snprintf(out, n, "/gem-%u-", (unsigned)geteuid());
    for (const char *s = name; *s && (size_t)k < n - 1; s++)
        out[k++] = *s == ' ' || *s == '/' ? '_' : *s;
    out[k] = 0;
}

static struct { void *addr; size_t size; } maps[32];

static void *shm_map(int fd, size_t size)
{
    void *a = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (a == MAP_FAILED)
        return NULL;
    for (int i = 0; i < 32; i++)
        if (!maps[i].addr) {
            maps[i].addr = a;
            maps[i].size = size;
            break;
        }
    return a;
}

void *gemsys_shm_create(const char *name, size_t size)
{
    char n[64];
    shm_name(n, sizeof(n), name);
    int fd = shm_open(n, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0)
        return NULL;
    if (ftruncate(fd, (off_t)size) < 0) {
        close(fd);
        shm_unlink(n);
        return NULL;
    }
    return shm_map(fd, size);
}

void *gemsys_shm_open(const char *name, size_t *size)
{
    char n[64];
    struct stat st;
    shm_name(n, sizeof(n), name);
    int fd = shm_open(n, O_RDWR, 0);
    if (fd < 0)
        return NULL;
    if (fstat(fd, &st) < 0 || st.st_size <= 0) {
        close(fd);
        return NULL;
    }
    if (size)
        *size = (size_t)st.st_size;
    return shm_map(fd, (size_t)st.st_size);
}

void gemsys_shm_close(void *addr)
{
    for (int i = 0; i < 32; i++)
        if (maps[i].addr == addr && addr) {
            munmap(addr, maps[i].size);
            maps[i].addr = NULL;
            return;
        }
}

void gemsys_shm_remove(const char *name)
{
    char n[64];
    shm_name(n, sizeof(n), name);
    shm_unlink(n);
}

/* ---- events and semaphores by name ------------------------------------------------- */

/* the bare-metal edition's PIPE: signals.  GEM's own traffic is the socket's now; the
 * others (PRINTD's, GEMVDI's quit) come back with their programs (N6e, N9). */
long gemsys_event_create(const char *name)
{
    (void)name;
    return -32;                         /* EINVFN */
}

long gemsys_event_open(const char *name)
{
    (void)name;
    return -32;
}

void gemsys_event_signal(long h, unsigned count)
{
    (void)h;
    (void)count;
}

int gemsys_event_wait(const long *h, int n, long ms, int drain)
{
    (void)h;
    (void)n;
    (void)drain;
    if (ms > 0)
        poll(NULL, 0, (int)ms);
    return -1;
}

void gemsys_event_close(long h)
{
    (void)h;
}

/* ---- the program ------------------------------------------------------------------ */

static char own_path[1024];

/* a program running another's: GEM68 the Atari program it runs (its name the AES's, appl_search's -- the dock's) */
void gemsys_set_own_path(const char *p)
{
    snprintf(own_path, sizeof(own_path), "%s", p ? p : "");
}

const char *gemsys_own_path(void)
{
    char *path = own_path;
    if (!path[0]) {                     /* GemX: Linux's /proc/self/exe */
        ssize_t n = readlink("/proc/self/exe", path, sizeof(own_path) - 1);
        path[n > 0 ? n : 0] = 0;
    }
    return path;
}

/* the bare-metal edition's countries (its ctrycodes.h), by its keyboards' names
 * (bios/keyb_LL.h; SF, SG the Swiss French and German, SA Arabic); GemX's own layouts
 * (tools/genkbd.py, D33) by TOS.HYP's _AKP numbers, and the four it has none for (Albanian,
 * Icelandic, Canadian French, Latin American: its 45 is Laos) GemX's from 64 */
static const struct { unsigned char code; const char *name; } k[] = {
    { 0, "US" }, { 1, "DE" }, { 2, "FR" }, { 3, "UK" }, { 4, "ES" }, { 5, "IT" }, { 6, "SE" },
    { 7, "SF" }, { 8, "SG" }, { 9, "TR" }, { 10, "FI" }, { 11, "NO" }, { 12, "DK" }, { 13, "SA" },
    { 14, "NL" }, { 15, "CZ" }, { 16, "HU" }, { 17, "PL" }, { 18, "LT" }, { 19, "RU" }, { 20, "EE" },
    { 21, "BY" }, { 22, "UA" }, { 23, "SK" }, { 24, "RO" }, { 25, "BG" }, { 27, "HR" }, { 28, "RS" },
    { 30, "MK" }, { 31, "GR" }, { 32, "LV" }, { 33, "IL" }, { 35, "PT" }, { 36, "BE" }, { 54, "CA" },
    { 64, "AL" }, { 65, "IS" }, { 66, "CF" }, { 67, "LA" },
};

long gemsys_keyb_set(const char *n)
{
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (!strcmp(k[i].name, n))
            return Ssystem(S_SETCOOKIE, 0x5F414B50L, k[i].code);   /* '_AKP': its low byte */
    return -64;                                                     /* ERANGE_TOS */
}

/* the chords and the halves: the server's keyboard's (N6c) */
long gemsys_keyb_chords(void)
{
    return 0;
}

void gemsys_keyb_halves(int on)
{
    (void)on;
}

void gemsys_keyb_shift_state(int on)
{
    (void)on;
}

const char *gemsys_keyb_long_name(const char *n)
{
    static const struct { const char *kn, *name; } known[] = {
        { "US", "English (US)" }, { "UK", "English (UK)" }, { "DE", "Deutsch (QWERTZ)" },
        { "SG", "Deutsch (Schweiz)" }, { "FR", "Fran\xC3\xA7" "ais (AZERTY)" },
        { "SF", "Fran\xC3\xA7" "ais (Suisse)" }, { "GR", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC" },
        { "ES", "Espa\xC3\xB1ol" }, { "IT", "Italiano" }, { "PT", "Portugu\xC3\xAAs" }, { "NL", "Nederlands" },
        { "SE", "Svenska" }, { "NO", "Norsk" }, { "DK", "Dansk" }, { "FI", "Suomi" }, { "PL", "Polski" },
        { "CZ", "\xC4\x8C" "e\xC5\xA1tina" }, { "HU", "Magyar" }, { "RO", "Rom\xC3\xA2n\xC4\x83" },
        { "RU", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9" }, { "TR", "T\xC3\xBCrk\xC3\xA7" "e" },
        { "SA", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9" },
        /* GemX's own (tools/genkbd.py, 2026-11-22) */
        { "UA", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0" },
        { "BY", "\xD0\x91\xD0\xB5\xD0\xBB\xD0\xB0\xD1\x80\xD1\x83\xD1\x81\xD0\xBA\xD0\xB0\xD1\x8F" },
        { "BG", "\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD1\x81\xD0\xBA\xD0\xB8 "
                "(\xD1\x84\xD0\xBE\xD0\xBD\xD0\xB5\xD1\x82\xD0\xB8\xD1\x87\xD0\xBD\xD0\xB0)" },
        { "RS", "\xD0\xA1\xD1\x80\xD0\xBF\xD1\x81\xD0\xBA\xD0\xB8" },
        { "MK", "\xD0\x9C\xD0\xB0\xD0\xBA\xD0\xB5\xD0\xB4\xD0\xBE\xD0\xBD\xD1\x81\xD0\xBA\xD0\xB8" },
        { "IL", "\xD7\xA2\xD7\x91\xD7\xA8\xD7\x99\xD7\xAA" },
        { "SK", "Sloven\xC4\x8Dina" }, { "HR", "Hrvatski, sloven\xC5\xA1\xC4\x8Dina, bosanski" },
        { "AL", "Shqip" }, { "EE", "Eesti" }, { "LV", "Latvie\xC5\xA1u" }, { "LT", "Lietuvi\xC5\xB3" },
        { "IS", "\xC3\x8Dslenska" }, { "BE", "Belge (AZERTY)" }, { "CF", "Fran\xC3\xA7" "ais (Canada)" },
        { "LA", "Espa\xC3\xB1ol (Latinoam\xC3\xA9rica)" },
    };
    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); i++)
        if (!strcmp(known[i].kn, n))
            return known[i].name;
    return n;
}

long gemsys_idt_set(long idt)
{
    return Ssystem(S_SETCOOKIE, 0x5F494454L, idt);                 /* '_IDT' */
}

long gemsys_idt_get(void)
{
    long v = 0;
    return Ssystem(S_GETCOOKIE, 0x5F494454L, (long)&v) ? -1 : v;  /* '_IDT' */
}

/* each language's two 8-bit sets (D33): GemX's PC code page and the Atari programs' -- the language's own Atari
 * set if one holds its letters (own), else the Atari ST's (the user, 2026-11-22: "if there is no Atari codepage
 * choose Atari ST", and Settings says so); by the language, the United States's English apart */
static const struct { const char *ll; unsigned pc; const char *atari; int own; } lang_sets[] = {
    /* the Western languages: 858 (850 with the euro), the ST's set theirs */
    { "en", 858, "ST", 1 }, { "de", 858, "ST", 1 }, { "fr", 858, "ST", 1 }, { "es", 858, "ST", 1 },
    { "it", 858, "ST", 1 }, { "pt", 858, "ST", 1 }, { "nl", 858, "ST", 1 }, { "sv", 858, "ST", 1 },
    { "da", 858, "ST", 1 }, { "no", 858, "ST", 1 }, { "fi", 858, "ST", 1 }, { "ca", 858, "ST", 1 },
    { "ga", 858, "ST", 1 }, { "eu", 858, "ST", 1 }, { "gl", 858, "ST", 1 }, { "lb", 858, "ST", 1 },
    { "cy", 858, "ST", 0 },                     /* (Welsh's w and y with circumflex: neither set) */
    { "he", 862, "ST", 1 },                     /* the ST's set has Hebrew's letters */
    { "el", 737, "GR", 1 }, { "tr", 857, "TR", 1 }, { "ar", 720, "ST", 0 },
    /* the Slavic languages */
    { "ru", 866, "RU", 1 }, { "bg", 866, "RU", 1 }, { "uk", 1125, "ST", 0 }, { "rue", 1125, "ST", 0 },
    { "be", 1131, "ST", 0 }, { "sr", 855, "ST", 0 }, { "mk", 855, "ST", 0 },
    { "cs", 852, "L2", 1 }, { "sk", 852, "L2", 1 }, { "pl", 852, "L2", 1 }, { "sl", 852, "L2", 1 },
    { "hr", 852, "L2", 1 }, { "bs", 852, "L2", 1 }, { "cnr", 852, "L2", 1 }, { "hsb", 852, "L2", 1 },
    { "dsb", 852, "L2", 1 }, { "csb", 852, "ST", 0 }, { "szl", 852, "ST", 0 },
    /* the others */
    { "hu", 852, "L2", 1 }, { "ro", 852, "L2", 1 }, { "sq", 852, "L2", 1 }, { "et", 775, "ST", 0 },
    { "lv", 775, "ST", 0 }, { "lt", 775, "ST", 0 }, { "is", 861, "ST", 0 }, { "mt", 853, "ST", 0 },
};

int gemsys_codepages(const char *locale, unsigned *pc, const char **atari)
{
    *pc = 858;                                  /* a language not listed: the Western languages' */
    *atari = "ST";
    if (!locale || !locale[0] || !locale[1])
        return 0;
    size_t n = strcspn(locale, "_.@");          /* its language: "el" of "el_GR.UTF-8", "hsb" of "hsb_DE" */
    for (size_t k = 0; k < sizeof(lang_sets) / sizeof(lang_sets[0]); k++)
        if (strlen(lang_sets[k].ll) == n && !strncmp(locale, lang_sets[k].ll, n)) {
            *pc = !strncmp(locale, "en_US", 5) ? 437 : lang_sets[k].pc;
            *atari = lang_sets[k].atari;
            return lang_sets[k].own;
        }
    return 0;
}

const char *gemsys_pc_page_name(unsigned pc)
{
    static char n[12];
    switch (pc) {
    case 437:
        return "United States";
    case 720:
        return "Arabic";
    case 737:
        return "Greek";
    case 775:
        return "Baltic";
    case 852:
        return "Central Europe";
    case 853:
        return "South Europe";
    case 855:
        return "Cyrillic";
    case 857:
        return "Turkish";
    case 858:
        return "Western Europe";
    case 861:
        return "Icelandic";
    case 862:
        return "Hebrew";
    case 866:
        return "Russian";
    case 1125:
        return "Ukrainian";
    case 1131:
        return "Belarusian";
    }
    snprintf(n, sizeof(n), "%u", pc);
    return n;
}

const char *gemsys_atari_set_name(const char *a)
{
    static const struct { const char *n, *name; } sets[] = {
        { "ST", "Atari ST" }, { "GR", "Greek" }, { "RU", "Russian" }, { "L2", "Latin 2" }, { "TR", "Turkish" },
        { "KM", "Kamenick\xC3\xBD" },
    };
    for (size_t k = 0; k < sizeof(sets) / sizeof(sets[0]); k++)
        if (!strcmp(sets[k].n, a))
            return sets[k].name;
    return a;
}

void gemsys_keyb_name(char *n)
{
    long v = 0;

    n[0] = 0;
    if (Ssystem(S_GETCOOKIE, 0x5F414B50L, (long)&v))    /* '_AKP': the layout its low byte */
        return;
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (k[i].code == (v & 0xFF))
        {
            strcpy(n, k[i].name);
            return;
        }
}

/* ---- a mutex by name -------------------------------------------------------------- */

/* GEM's slots are the server's to give now (at connect); nothing else takes one */
long gemsys_mutex_take(const char *name, long ms)
{
    (void)name;
    (void)ms;
    return 0;
}

long gemsys_mutex_give(const char *name)
{
    (void)name;
    return 0;
}
