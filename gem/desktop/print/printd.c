/* GemX -- PRINTD.PRG: the print queue's server (the bare-metal edition's progs/printd.c, C9f3, its D117; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   PRINTD                  the server: /System/GEM/libexec/PRINTD.PRG, started by the VDI when it has
 *                           queued a job and finds none running
 *   PRINTD /ONCE            the queue sent once, then ended
 *   PRINTD /FIND [host:port]   the printers connected by USB and on the network (mDNS), a line each
 *   PRINTD /QUERY uri       a printer's attributes, asked (IPP)
 *   PRINTD /ADD name uri    a printer added to /var/db/gem/printers/PRINTERS.INF (its attributes asked)
 *   PRINTD /REMOVE name     taken out of it
 *   PRINTD /DEFAULT name    the default ("Print to PDF": GemX's own, D47)
 *   PRINTD /LIST            the queue
 *   PRINTD /CANCEL Jnnnnn   a job taken out of the queue
 *   PRINTD /RETRY Jnnnnn    a held or failed job tried again now
 *
 * The server reads /var/spool/gem/PRINTD.FIFO -- the VDI writes a byte to it when it has queued a job;
 * when no server has it open the VDI's open fails, and the VDI starts one -- or waits five seconds, then
 * sends the queue (/var/spool/gem), oldest first.  One server at a time: it holds a lock on the
 * FIFO.  A job goes to its printer's address:
 *   ipp://      IPP Print-Job: PDF, PWG raster, or (a printer of Apple's
 *               raster alone) the raster made URF; ipps:// the same in TLS;
 *   usb://lpN   the printer's raw port (usblp's /dev/usb/lpN), as socket://;
 *   socket://   the printer's own language on TCP 9100: the raster made PCL
 *               or ESC/P 2, PDF as it is for a printer that takes it.
 * Sent: its files deleted, a line in the queue's PRINTD.LOG.  Not: kept,
 * held, tried again later (30 s, then longer), failed after 20 tries.
 * The bare-metal edition's PRN: text (its kernel's PRNJOB:) is not here: sys/tos has no PRN: yet.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <sys/file.h>
#include <vdi.h>
#include "print.h"

#define SPOOL       PRINT_QUEUE
#define MAXJOBS     64

static int verbose = 1;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
    char line[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (verbose)
        printf("PRINTD: %s\n", line);
    FILE *f = fopen(SPOOL "/PRINTD.LOG", "a");
    if (f) {
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d %s\n", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday,
                tm->tm_hour, tm->tm_min, tm->tm_sec, line);
        fclose(f);
    }
}

static int has_word(const char *words, const char *w)
{
    size_t l = strlen(w);
    for (const char *s = words; s && (s = strstr(s, w)); s += l)
        if ((s == words || s[-1] == ' ') && (s[l] == 0 || s[l] == ' '))
            return 1;
    return 0;
}

static int printer_named(const char *name, VDI_PRINTER *p)
{
    VDI_PRINTER list[VDI_PRINTERS];
    short n = vq_printers(list, VDI_PRINTERS, NULL);
    for (short k = 0; k < n; k++)
        if (!strcmp(list[k].name, name)) {
            *p = list[k];
            return 0;
        }
    return -1;
}

/* ---- a job sent ---------------------------------------------------------------------------- */

static void path_of(char *out, size_t room, const char *name)
{
    snprintf(out, room, SPOOL "/%s", name);
}

/* the raster in the printer's own language, as a file beside the job's: its path in out */
static int convert(const struct job *j, int fmt, char *out, size_t room, char *err, size_t eroom)
{
    char in[96];
    path_of(in, sizeof(in), j->data);
    snprintf(out, room, SPOOL "/%.6s.%s", j->name, fmt == RAST_URF ? "URF" : fmt == RAST_PCL ? "PCL" : "PRN");
    return raster_convert(in, out, fmt, j->color, j->copies, j->sides, err, eroom);
}

/* a file as it is, on the printer's raw channel (socket://, usb://'s raw pipes), copies times */
static int send_raw(const char *uri, const char *file, int copies, char *err, size_t room)
{
    for (int c = 0; c < copies; c++) {
        struct link l;
        if (link_open(&l, uri, 0, 20000)) {
            snprintf(err, room, "%s", l.err);
            return -1;
        }
        FILE *f = fopen(file, "rb");
        if (!f) {
            link_close(&l);
            snprintf(err, room, "the job's data is missing");
            return -1;
        }
        static uint8_t b[16384];
        size_t k;
        int rc = 0;
        while (!rc && (k = fread(b, 1, sizeof(b), f)) > 0)
            rc = link_send(&l, b, k);
        fclose(f);
        if (rc)
            snprintf(err, room, "%s", l.err);
        link_close(&l);
        if (rc)
            return -1;
    }
    return 0;
}

/* 0 sent, 1 later (busy), -1 failed this time */
static int send_job(const struct job *j, char *err, size_t room)
{
    VDI_PRINTER p;
    memset(&p, 0, sizeof(p));
    if (printer_named(j->printer, &p)) {        /* gone from the list: its address as the job has it */
        snprintf(p.name, sizeof(p.name), "%s", j->printer);
        snprintf(p.uri, sizeof(p.uri), "%s", j->uri);
        snprintf(p.pdl, sizeof(p.pdl), "%s", !strcmp(j->format, "pdf") ? "pdf" : "pwg");
    }
    const char *uri = p.uri[0] ? p.uri : j->uri;
    struct uri u;
    if (uri_parse(uri, &u)) {
        snprintf(err, room, "the printer's address is not one: %.80s", uri);
        return -1;
    }
    char data[96], conv[96] = "";
    path_of(data, sizeof(data), j->data);
    int pdf = !strcmp(j->format, "pdf"), rc;
    int ipp = !strcmp(u.scheme, "ipp") ||
              (!strcmp(u.scheme, "usb") && (has_word(p.pdl, "pwg") || has_word(p.pdl, "urf") || has_word(p.pdl, "pdf")));
    ipp |= !strcmp(u.scheme, "ipps");
    if (ipp) {
        const char *mime = pdf ? "application/pdf" : "image/pwg-raster", *file = data;
        if (!pdf && !has_word(p.pdl, "pwg") && has_word(p.pdl, "urf")) {
            if (convert(j, RAST_URF, conv, sizeof(conv), err, room))
                return -1;
            mime = "image/urf", file = conv;
        }
        int id = 0;
        rc = ipp_print(uri, file, mime, j, 1, &id, err, room);
        if (!rc)
            say("%s sent to %s (%s, IPP job %d)", j->name, j->printer, mime, id);
    } else {
        const char *file = data;
        int copies = j->copies;
        if (!pdf) {
            int fmt = has_word(p.pdl, "pcl") ? RAST_PCL : has_word(p.pdl, "escp") ? RAST_ESCP :
                      has_word(p.pdl, "urf") ? RAST_URF : RAST_PCL;
            if (convert(j, fmt, conv, sizeof(conv), err, room))
                return -1;
            file = conv;
            if (fmt == RAST_PCL)
                copies = 1;                 /* PCL's own copies */
        }
        rc = send_raw(uri, file, copies, err, room);
        if (!rc)
            say("%s sent to %s (%s, raw)", j->name, j->printer, conv[0] ? strrchr(conv, '.') + 1 : "PDF");
    }
    if (conv[0])
        remove(conv);
    return rc;
}

static void finish(struct job *j)
{
    char p[96];
    path_of(p, sizeof(p), j->data);
    remove(p);
    snprintf(p, sizeof(p), SPOOL "/%s.JOB", j->name);
    remove(p);
}

/* the queue, oldest first: each due job sent */
static int queue_once(void)
{
    static struct job jobs[MAXJOBS];
    int n = job_list(SPOOL, jobs, MAXJOBS), sent = 0;
    long long now = (long long)time(NULL);
    for (int k = 0; k < n; k++) {
        struct job *j = &jobs[k];
        if (!strcmp(j->state, "failed") || (j->retry && j->retry > now))
            continue;
        char err[160] = "";
        strcpy(j->state, "printing");
        job_write(SPOOL, j);
        int rc = send_job(j, err, sizeof(err));
        if (rc == 0) {
            say("%s printed: \"%s\", %d pages, %d copies, on %s", j->name, j->title, j->pages, j->copies, j->printer);
            finish(j);
            sent++;
            continue;
        }
        j->tries++;
        snprintf(j->error, sizeof(j->error), "%s", err);
        if (j->tries >= 20 && rc < 0) {
            strcpy(j->state, "failed");
            say("%s failed: %s", j->name, err);
        } else {
            strcpy(j->state, "held");
            int wait = 30 * j->tries;
            j->retry = (long long)time(NULL) + (wait > 300 ? 300 : wait);
            say("%s held (%s), again in %d s", j->name, err, wait > 300 ? 300 : wait);
        }
        job_write(SPOOL, j);
    }
    return sent;
}

/* ---- the FIFO (N9d): a running server woken, or the one server's own ---------------------------------- */

/* a running server told to look at the queue: 1, or 0 when none has the FIFO open */
static int wake(void)
{
    int fd = open(PRINT_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0)
        return 0;
    char c = 1;
    (void)!write(fd, &c, 1);
    close(fd);
    return 1;
}

/* the server's FIFO, made if need be and locked: its descriptor, -1 when another server has it */
static int serve_fifo(void)
{
    if (mkfifo(PRINT_FIFO, 0600) && errno != EEXIST)
        return -1;
    /* the one server: a lock on a plain file beside the FIFO (a FIFO takes no advisory lock), held while it runs */
    int lk = open(PRINT_QUEUE "/PRINTD.LOCK", O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lk < 0)
        return -1;
    if (flock(lk, LOCK_EX | LOCK_NB)) {
        close(lk);
        return -2;
    }
    int fd = open(PRINT_FIFO, O_RDWR | O_NONBLOCK | O_CLOEXEC);    /* RDWR: never at its end */
    if (fd < 0) {
        close(lk);
        return -1;
    }
    return fd;
}

/* until a byte comes or ms pass, what came read away */
static void wait_fifo(int fd, int ms)
{
    struct pollfd p = { fd, POLLIN, 0 };
    if (poll(&p, 1, ms) > 0) {
        char b[64];
        while (read(fd, b, sizeof(b)) > 0)
            ;
    }
}

/* ---- the command line ------------------------------------------------------------------------------ */

static int add(const char *name, const char *uri)
{
    VDI_PRINTER list[VDI_PRINTERS];
    short dflt = 0, n = vq_printers(list, VDI_PRINTERS, &dflt);
    int at = n;
    for (int k = 0; k < n; k++)
        if (!strcmp(list[k].name, name))
            at = k;
    if (at == VDI_PRINTERS) {
        printf("PRINTD: nine printers already\n");
        return 1;
    }
    VDI_PRINTER p;
    memset(&p, 0, sizeof(p));
    snprintf(p.name, sizeof(p.name), "%s", name);
    snprintf(p.uri, sizeof(p.uri), "%s", uri);
    struct uri u;
    if (uri_parse(uri, &u)) {
        printf("PRINTD: not a printer's address: %s\n", uri);
        return 1;
    }
    char state[32] = "", err[160] = "";
    if (!strcmp(u.scheme, "ipp") || !strcmp(u.scheme, "ipps") || !strcmp(u.scheme, "usb")) {
        if (ipp_query(uri, &p, state, sizeof(state), err, sizeof(err))) {
            if (strcmp(u.scheme, "usb")) {
                printf("PRINTD: %s: %s\n", uri, err);
                return 1;
            }
            /* a USB printer without IPP: its raw pipes, in the language its 1284 ID names */
            p.dpi[0] = (short)usb_info(uri, p.pdl, sizeof(p.pdl), p.make, sizeof(p.make));
        }
    } else {                                /* socket://: PCL, as most printers on 9100 take */
        strcpy(p.pdl, "pcl");
        p.dpi[0] = 300;
    }
    if (at == n)
        n++;
    list[at] = p;                           /* (the default as it was: Print to PDF unless one is named, D47) */
    if (!vs_printers(list, n, dflt)) {
        printf("PRINTD: " PRINT_DIR "/PRINTERS.INF not written\n");
        return 1;
    }
    printf("PRINTD: added %s: %s; %s; takes %s; %d dpi; %s; %s\n", p.name, p.uri, p.make[0] ? p.make : "?", p.pdl,
           p.dpi[0], p.color ? "colour" : "grey", p.duplex ? "both sides" : "one side");
    return 0;
}

static int remove_printer(const char *name, int make_default)
{
    VDI_PRINTER list[VDI_PRINTERS];
    short dflt = -1, n = vq_printers(list, VDI_PRINTERS, &dflt);
    if (!strcasecmp(name, VDI_PRINT_TO_PDF)) {  /* GemX's own: made the default, never removed */
        if (make_default)
            return vs_printers(list, n, -1) ? 0 : 1;
        printf("PRINTD: %s is GemX's own: it stays\n", VDI_PRINT_TO_PDF);
        return 1;
    }
    for (int k = 0; k < n; k++)
        if (!strcmp(list[k].name, name)) {
            if (make_default)
                return vs_printers(list, n, (short)k) ? 0 : 1;
            memmove(&list[k], &list[k + 1], (size_t)(n - k - 1) * sizeof(list[0]));
            n--;
            dflt = dflt == k ? -1 : dflt > k ? (short)(dflt - 1) : dflt;  /* the default gone: Print to PDF */
            return vs_printers(list, n, dflt) ? 0 : 1;
        }
    printf("PRINTD: no printer %s\n", name);
    return 1;
}

static int list_queue(void)
{
    static struct job jobs[MAXJOBS];
    int n = job_list(SPOOL, jobs, MAXJOBS);
    for (int k = 0; k < n; k++)
        printf("%s  %-8s  %-16s  %3d pages  %s%s%s\n", jobs[k].name, jobs[k].state, jobs[k].printer, jobs[k].pages,
               jobs[k].title, jobs[k].error[0] ? "  -- " : "", jobs[k].error);
    printf("PRINTD: %d jobs\n", n);
    return 0;
}

static int job_op(const char *name, int retry)
{
    struct job j;
    char n[8];
    snprintf(n, sizeof(n), "%.6s", name);
    if (n[0] == 'j')
        n[0] = 'J';
    if (job_read(SPOOL, n, &j)) {
        printf("PRINTD: no job %s\n", n);
        return 1;
    }
    if (retry) {
        strcpy(j.state, "queued");
        j.retry = 0, j.tries = 0;
        j.error[0] = 0;
        job_write(SPOOL, &j);
    } else {
        finish(&j);
        say("%s canceled", j.name);
    }
    wake();
    return 0;
}

int main(int argc, char **argv)
{
    mkdir(PRINT_DIR, 0755);
    mkdir(SPOOL, 0755);
    const char *a = argc > 1 ? argv[1] : "";
    if (!strcasecmp(a, "/FIND")) {
        static struct found f[32];
        int n = usb_find(f, 32);
        if (n < 32)
            n += mdns_find(f + n, 32 - n, 3000, argc > 2 ? argv[2] : NULL);
        for (int k = 0; k < n; k++)
            printf("%s|%s|%s|%s|%s|%s\n", f[k].name, f[k].uri, f[k].make, f[k].pdl, f[k].color ? "colour" : "grey",
                   f[k].duplex ? "duplex" : "simplex");
        printf("PRINTD: %d printers found\n", n);
        return 0;
    }
    if (!strcasecmp(a, "/QUERY") && argc > 2) {
        VDI_PRINTER p;
        memset(&p, 0, sizeof(p));
        char state[32] = "", err[160] = "";
        if (ipp_query(argv[2], &p, state, sizeof(state), err, sizeof(err))) {
            printf("PRINTD: %s\n", err);
            return 1;
        }
        printf("make = %s\npdl = %s\ndpi = %d %d %d\ncolor = %d\nduplex = %d\nmedia_default = %s\nstate = %s\n",
               p.make, p.pdl, p.dpi[0], p.dpi[1], p.dpi[2], p.color, p.duplex, p.media_default, state);
        for (int k = 0; k < VDI_PRN_MEDIA && p.media[k][0]; k++)
            printf("media = %s\n", p.media[k]);
        return 0;
    }
    if (!strcasecmp(a, "/ADD") && argc > 3)
        return add(argv[2], argv[3]);
    if (!strcasecmp(a, "/REMOVE") && argc > 2)
        return remove_printer(argv[2], 0);
    if (!strcasecmp(a, "/DEFAULT") && argc > 2)
        return remove_printer(argv[2], 1);
    if (!strcasecmp(a, "/LIST"))
        return list_queue();
    if (!strcasecmp(a, "/CANCEL") && argc > 2)
        return job_op(argv[2], 0);
    if (!strcasecmp(a, "/RETRY") && argc > 2)
        return job_op(argv[2], 1);
    if (!strcasecmp(a, "/ONCE")) {
        int sent = queue_once();
        printf("PRINTD: %d jobs sent\n", sent);
        return 0;
    }
    if (*a) {
        printf("PRINTD [/ONCE | /FIND [host:port] | /QUERY uri | /ADD name uri | /REMOVE name | /DEFAULT name |"
               " /LIST | /CANCEL job | /RETRY job]\n");
        return 1;
    }
    /* the server: one at a time, its lines in PRINTD.LOG alone (it starts beside the shell) */
    verbose = 0;
    int fifo = serve_fifo();
    if (fifo == -2) {
        printf("PRINTD: already running\n");
        return 1;
    }
    if (fifo < 0) {
        printf("PRINTD: no FIFO at %s\n", PRINT_FIFO);
        return 1;
    }
    say("the print queue's server, on %s", SPOOL);
    for (;;) {
        queue_once();
        wait_fifo(fifo, 5000);
    }
}
