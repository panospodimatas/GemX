/* GemX -- printing's links: TCP, TLS, or a USB printer's port (the bare-metal edition's progs/print/link.c, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * ipp://host[:631]/path and socket://host[:9100] are TCP connections.  ipps://host[:631]/path is TCP and
 * TLS, NetBSD's OpenSSL (D9) in place of the bare-metal edition's mbedTLS: a printer's certificate is its own, made by
 * itself, signed by no authority -- taken as it is, the connection encrypted (as CUPS's ipps does on first
 * use).  usb://ulptN is NetBSD's ulpt(4), /dev/ulptN: a USB printer's raw pipes, its own language (PCL,
 * ESC/P 2) -- the bare-metal edition's IPP-over-USB channel (its USBPRN:) is not here yet.  An IPP client (ipp.c)
 * speaks HTTP over any of them.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include "print.h"

struct tls {
    SSL_CTX *ctx;
    SSL *ssl;
};

/* TLS on the connected socket s: 0, or -1 (l->err) */
static int tls_start(struct link *l, int s, const char *host)
{
    struct tls *t = calloc(1, sizeof(*t));
    if (!t) {
        snprintf(l->err, sizeof(l->err), "no memory for TLS");
        return -1;
    }
    t->ctx = SSL_CTX_new(TLS_client_method());
    if (t->ctx) {
        SSL_CTX_set_verify(t->ctx, SSL_VERIFY_NONE, NULL);     /* the printer's own certificate */
        t->ssl = SSL_new(t->ctx);
    }
    int ok = t->ssl && SSL_set_fd(t->ssl, s) == 1 && SSL_set_tlsext_host_name(t->ssl, host) == 1 &&
             SSL_connect(t->ssl) == 1;
    if (!ok) {
        char e[120] = "";
        ERR_error_string_n(ERR_get_error(), e, sizeof(e));
        snprintf(l->err, sizeof(l->err), "TLS with the printer failed: %s", e[0] ? e : "no handshake");
        if (t->ssl)
            SSL_free(t->ssl);
        if (t->ctx)
            SSL_CTX_free(t->ctx);
        free(t);
        return -1;
    }
    l->tls = t;
    return 0;
}

int uri_parse(const char *s, struct uri *u)
{
    memset(u, 0, sizeof(*u));
    const char *c = strstr(s, "://");
    if (!c || c - s >= (long)sizeof(u->scheme))
        return -1;
    memcpy(u->scheme, s, (size_t)(c - s));
    for (char *q = u->scheme; *q; q++)
        if (*q >= 'A' && *q <= 'Z')
            *q = (char)(*q + 32);
    const char *h = c + 3, *e = h;
    while (*e && *e != '/' && *e != ':' && *e != '?')
        e++;
    if (e == h || e - h >= (long)sizeof(u->host))
        return -1;
    memcpy(u->host, h, (size_t)(e - h));
    u->port = !strcmp(u->scheme, "socket") ? 9100 : 631;
    if (*e == ':') {
        u->port = atoi(e + 1);
        while (*e && *e != '/' && *e != '?')
            e++;
    }
    snprintf(u->path, sizeof(u->path), "%s", *e ? e : "/");
    return u->port > 0 && u->port < 65536 ? 0 : -1;
}

/* usb://ulptN: ulpt(4)'s raw port */
static int usb_open(struct link *l, const struct uri *u, int ipp)
{
    char dev[32];
    if (ipp) {
        snprintf(l->err, sizeof(l->err), "IPP over USB is not GemX's yet: the printer's raw port only");
        return -1;
    }
    if (strncmp(u->host, "ulpt", 4) || !u->host[4]) {
        snprintf(l->err, sizeof(l->err), "not a USB printer's address (usb://ulpt0): %s", u->host);
        return -1;
    }
    snprintf(dev, sizeof(dev), "/dev/%s", u->host);
    int fd = open(dev, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        snprintf(l->err, sizeof(l->err), "the USB printer %s is not connected (%d)", dev, errno);
        return -1;
    }
    l->kind = LINK_USB;
    l->h = fd;
    return 0;
}

int link_open(struct link *l, const char *uri, int ipp, int timeout_ms)
{
    struct uri u;
    memset(l, 0, sizeof(*l));
    l->h = -1;
    if (uri_parse(uri, &u)) {
        snprintf(l->err, sizeof(l->err), "not a printer's address: %.100s", uri);
        return -1;
    }
    if (!strcmp(u.scheme, "usb"))
        return usb_open(l, &u, ipp);
    if (strcmp(u.scheme, "ipp") && strcmp(u.scheme, "ipps") && strcmp(u.scheme, "socket") &&
        strcmp(u.scheme, "http")) {
        snprintf(l->err, sizeof(l->err), "%s:// is not printed to here", u.scheme);
        return -1;
    }
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((unsigned short)u.port);
    if (inet_aton(u.host, &sa.sin_addr) == 0) {
        struct hostent *he = gethostbyname(u.host);
        if (!he || !he->h_addr_list || !he->h_addr_list[0]) {
            snprintf(l->err, sizeof(l->err), "the printer's name %.80s is not known", u.host);
            return -1;
        }
        memcpy(&sa.sin_addr, he->h_addr_list[0], 4);
    }
    int s = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (s < 0) {
        snprintf(l->err, sizeof(l->err), "no network (%d)", errno);
        return -1;
    }
    struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        snprintf(l->err, sizeof(l->err), "the printer at %.80s:%d does not answer (%d)", u.host, u.port, errno);
        close(s);
        return -1;
    }
    l->kind = LINK_TCP;
    l->h = s;
    if (!strcmp(u.scheme, "ipps")) {
        struct timeval rt = { 20, 0 };
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &rt, sizeof(rt));
        if (tls_start(l, s, u.host)) {
            close(s);
            l->h = -1;
            return -1;
        }
        l->kind = LINK_TLS;
    }
    return 0;
}

int link_send(struct link *l, const void *b, size_t n)
{
    const char *p = b;
    while (n) {
        long k;
        if (l->kind == LINK_TLS)
            k = SSL_write(l->tls->ssl, p, n > 0x40000000 ? 0x40000000 : (int)n);
        else if (l->kind == LINK_TCP)
            k = send((int)l->h, p, n, MSG_NOSIGNAL);
        else
            k = write((int)l->h, p, n);
        if (k <= 0) {
            if (k < 0 && errno == EINTR && l->kind != LINK_TLS)
                continue;
            snprintf(l->err, sizeof(l->err), "the printer stopped taking data");
            return -1;
        }
        p += k, n -= (size_t)k;
    }
    return 0;
}

long link_recv(struct link *l, void *b, size_t n, int timeout_ms)
{
    if (l->kind == LINK_TLS) {
        struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
        setsockopt((int)l->h, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        int k = SSL_read(l->tls->ssl, b, n > 0x40000000 ? 0x40000000 : (int)n);
        if (k > 0)
            return k;
        int e = SSL_get_error(l->tls->ssl, k);
        if (e == SSL_ERROR_ZERO_RETURN)
            return 0;
        snprintf(l->err, sizeof(l->err), "no answer from the printer (TLS)");
        return -1;
    }
    if (l->kind == LINK_TCP) {
        struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
        setsockopt((int)l->h, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        long k = recv((int)l->h, b, n, 0);
        if (k < 0)
            snprintf(l->err, sizeof(l->err), "no answer from the printer (%d)", errno);
        return k;
    }
    struct pollfd pf = { (int)l->h, POLLIN, 0 };          /* ulpt: what the printer says back, if anything */
    if (poll(&pf, 1, timeout_ms) <= 0) {
        snprintf(l->err, sizeof(l->err), "no answer from the USB printer");
        return -1;
    }
    long k = read((int)l->h, b, n);
    if (k < 0)
        snprintf(l->err, sizeof(l->err), "the USB printer is gone");
    return k;
}

void link_close(struct link *l)
{
    if (l->h < 0)
        return;
    if (l->tls) {
        SSL_shutdown(l->tls->ssl);
        SSL_free(l->tls->ssl);
        SSL_CTX_free(l->tls->ctx);
        free(l->tls);
        l->tls = NULL;
    }
    close((int)l->h);
    l->h = -1;
}
