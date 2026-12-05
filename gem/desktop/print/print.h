/* GemX -- printing's shared parts: PRINTD.PRG's and Settings' (the bare-metal edition's progs/print, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * link.c   a connection to a printer: TCP (ipp://, socket://), TLS (ipps://,
 *          OpenSSL) or a USB printer's raw port, usblp's (usb://lpN), the same calls
 * ipp.c    IPP/2.0 over HTTP/1.1 on a link: a printer's attributes
 *          (Get-Printer-Attributes) and a job sent (Print-Job), its state
 * mdns.c   printers found on the network: DNS-SD over multicast DNS,
 *          _ipp._tcp, _ipps._tcp and _pdl-datastream._tcp
 * raster.c the queue's PWG raster read a line at a time, written again as
 *          Apple's URF, HP's PCL or Epson's ESC/P 2
 * job.c    a job's .JOB file, the queue's order
 */
#ifndef PRINT_H
#define PRINT_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <vdi.h>

/* ---- URIs: scheme://host[:port][/path] -------------------------------------------------- */
struct uri {
    char scheme[8];                 /* ipp, ipps, socket, usb, file */
    char host[128];
    int port;                       /* ipp 631, socket 9100 when not given */
    char path[160];                 /* "/ipp/print"; usb: "?serial=...&channel=ipp" */
};
int uri_parse(const char *s, struct uri *u);    /* 0, or -1 */

/* ---- links ------------------------------------------------------------------------------------ */
#define LINK_TCP    1
#define LINK_USB    2
#define LINK_TLS    3               /* ipps://: TCP, then TLS (OpenSSL) */

struct tls;
struct link {
    int kind;
    long h;                         /* the socket, or usblp's descriptor */
    struct tls *tls;                /* LINK_TLS's */
    char err[128];
};
/* ipp: the printer's IPP channel (ipp:// or usb://'s IPP-over-USB), else its raw one */
int link_open(struct link *l, const char *uri, int ipp, int timeout_ms);
int link_send(struct link *l, const void *b, size_t n);
long link_recv(struct link *l, void *b, size_t n, int timeout_ms);  /* bytes, 0 the end, -1 an error */
void link_close(struct link *l);

/* ---- the queue (N9d): the machine's printers, the one user's ------------------------------------- */
#define PRINT_DIR       "/var/db/gem/printers"
#define PRINT_QUEUE     "/var/spool/gem"                /* Jnnnnn.PDF or .PWG and Jnnnnn.JOB, NEXT, PRINTD.LOG */
#define PRINT_FIFO      PRINT_QUEUE "/PRINTD.FIFO"    /* PRINTD.PRG reads it: a byte, the queue to be looked at */
#define PRINTD_PRG      "/System/GEM/libexec/PRINTD.PRG"

/* ---- IPP -------------------------------------------------------------------------------------- */
/* a printer's attributes into p (make, pdl, dpi, color, duplex, media, media_default): 0, or -1 */
int ipp_query(const char *uri, VDI_PRINTER *p, char *state, size_t state_room, char *err, size_t err_room);

struct job {
    char name[24];                  /* J00001 */
    char printer[64], uri[256], title[120], format[8], data[64], media[40], sides[24], orientation[12];
    char state[16], error[128];
    int pages, copies, color, dpi, tries;
    long long time, retry;
};
int job_read(const char *dir, const char *name, struct job *j);    /* 0, or -1 */
int job_write(const char *dir, const struct job *j);
int job_list(const char *dir, struct job *jobs, int max);          /* the queue, oldest first */

/* a document sent as a job: 0 done (the printer's job id out), -1 not (err), 1 the printer busy: later */
int ipp_print(const char *uri, const char *path, const char *mime, const struct job *j, int copies_by_printer,
              int *job_id, char *err, size_t err_room);

/* ---- mDNS ------------------------------------------------------------------------------------- */
struct found {
    char name[64], uri[256], make[96], pdl[96];
    int color, duplex;
};
/* printers that answer within ms; also asked at extra ("host:port", a responder for unicast
 * queries, the gates'), if not NULL: how many */
int mdns_find(struct found *list, int max, int ms, const char *extra);
/* the USB printers connected (usblp's /dev/usb/lpN; link.c): each one's name and make from its IEEE 1284
 * ID, usb://lpN, what it takes ("pcl" or "escp"): how many */
int usb_find(struct found *list, int max);
/* a USB printer's (usb://lpN) language into pdl, its make and model into make (unless NULL; left as it
 * is when the printer gives none): the resolution to use, 300 or 360 dpi */
int usb_info(const char *uri, char *pdl, size_t pdl_room, char *make, size_t make_room);

/* ---- raster ----------------------------------------------------------------------------------- */
#define RAST_URF    1
#define RAST_PCL    2
#define RAST_ESCP   3
/* the PWG raster file in, the printer's language out: 0, or -1 (err) */
int raster_convert(const char *in, const char *out, int fmt, int color, int copies, const char *sides,
                   char *err, size_t err_room);
/* plain text (PRN:'s) as raster pages: not here -- PRINTD prints it through the VDI */

#endif
