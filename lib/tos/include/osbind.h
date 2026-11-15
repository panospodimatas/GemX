/*
 * osbind.h - GEMDOS, BIOS and XBIOS for Gem-X's programs (libtos, X3)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * OpenTOS's SDK header (by way of GemBSD's) with Gem-X's calls under it:
 * the calls by their Atari names, as an ST compiler's osbind.h has them,
 * each one of libtos's three entry points, __gemdos, __bios and __xbios,
 * which answer them in the program itself on Linux's own calls (plan
 * section 5).  The result is a long, negative for an error (gemerror.h).
 * A pointer or a size is 64 bits, a word still 16.  Programs stay
 * source-compatible with OpenTOS and GemBSD.
 */

#ifndef _OSBIND_H
#define _OSBIND_H

#ifdef __cplusplus
extern "C" {
#endif

/* libtos's three entry points: the function, then up to six arguments for gemdos(), five for
 * bios() and xbios() */
long __gemdos(long, long, long, long, long, long, long);
long __bios(long, long, long, long, long, long);
long __xbios(long, long, long, long, long, long);

#define gemdos(f, a, b, c, d)   __gemdos((long)(f), (long)(a), (long)(b), (long)(c), (long)(d), 0L, 0L)
#define bios(f, a, b, c, d)     __bios((long)(f), (long)(a), (long)(b), (long)(c), (long)(d), 0L)
#define xbios(f, a, b, c, d)    __xbios((long)(f), (long)(a), (long)(b), (long)(c), (long)(d), 0L)

/* ---- GEMDOS ---- */
#define Pterm0()                gemdos(0x00, 0, 0, 0, 0)
#define Cconin()                gemdos(0x01, 0, 0, 0, 0)
#define Cconout(c)              gemdos(0x02, (short)(c), 0, 0, 0)
#define Cauxin()                gemdos(0x03, 0, 0, 0, 0)
#define Cauxout(c)              gemdos(0x04, (short)(c), 0, 0, 0)
#define Cprnout(c)              gemdos(0x05, (short)(c), 0, 0, 0)
#define Crawio(c)               gemdos(0x06, (short)(c), 0, 0, 0)
#define Crawcin()               gemdos(0x07, 0, 0, 0, 0)
#define Cnecin()                gemdos(0x08, 0, 0, 0, 0)
#define Cconws(s)               gemdos(0x09, (const char *)(s), 0, 0, 0)
#define Cconrs(b)               gemdos(0x0A, (char *)(b), 0, 0, 0)
#define Cconis()                gemdos(0x0B, 0, 0, 0, 0)
#define Dsetdrv(d)              gemdos(0x0E, (short)(d), 0, 0, 0)
#define Cconos()                gemdos(0x10, 0, 0, 0, 0)
#define Cprnos()                gemdos(0x11, 0, 0, 0, 0)
#define Cauxis()                gemdos(0x12, 0, 0, 0, 0)
#define Cauxos()                gemdos(0x13, 0, 0, 0, 0)
#define Dgetdrv()               gemdos(0x19, 0, 0, 0, 0)
#define Fsetdta(d)              gemdos(0x1A, (void *)(d), 0, 0, 0)
#define Tgetdate()              gemdos(0x2A, 0, 0, 0, 0)
#define Tsetdate(d)             gemdos(0x2B, (unsigned short)(d), 0, 0, 0)
#define Tgettime()              gemdos(0x2C, 0, 0, 0, 0)
#define Tsettime(t)             gemdos(0x2D, (unsigned short)(t), 0, 0, 0)
#define Fgetdta()               ((_DTA *)gemdos(0x2F, 0, 0, 0, 0))
#define Sversion()              gemdos(0x30, 0, 0, 0, 0)
#define Dfree(b, d)             gemdos(0x36, (_DISKINFO *)(b), (short)(d), 0, 0)
#define Dcreate(p)              gemdos(0x39, (const char *)(p), 0, 0, 0)
#define Ddelete(p)              gemdos(0x3A, (const char *)(p), 0, 0, 0)
#define Dsetpath(p)             gemdos(0x3B, (const char *)(p), 0, 0, 0)
#define Fcreate(p, a)           gemdos(0x3C, (const char *)(p), (short)(a), 0, 0)
#define Fopen(p, m)             gemdos(0x3D, (const char *)(p), (short)(m), 0, 0)
#define Fclose(h)               gemdos(0x3E, (short)(h), 0, 0, 0)
#define Fread(h, n, b)          gemdos(0x3F, (short)(h), (long)(n), (void *)(b), 0)
#define Fwrite(h, n, b)         gemdos(0x40, (short)(h), (long)(n), (const void *)(b), 0)
#define Fdelete(p)              gemdos(0x41, (const char *)(p), 0, 0, 0)
#define Fseek(o, h, m)          gemdos(0x42, (long)(o), (short)(h), (short)(m), 0)
#define Fattrib(p, w, a)        gemdos(0x43, (const char *)(p), (short)(w), (short)(a), 0)
#define Mxalloc(n, m)           ((void *)gemdos(0x44, (long)(n), (short)(m), 0, 0))
#define Fdup(h)                 gemdos(0x45, (short)(h), 0, 0, 0)
#define Fforce(s, h)            gemdos(0x46, (short)(s), (short)(h), 0, 0)
#define Dgetpath(b, d)          gemdos(0x47, (char *)(b), (short)(d), 0, 0)
#define Malloc(n)               ((void *)gemdos(0x48, (long)(n), 0, 0, 0))
#define Mfree(p)                gemdos(0x49, (void *)(p), 0, 0, 0)
#define Mshrink(p, n)           gemdos(0x4A, 0, (void *)(p), (long)(n), 0)
#define Pexec(m, p, t, e)       gemdos(0x4B, (short)(m), (const char *)(p), (const void *)(t), (const char *)(e))
#define Pterm(c)                gemdos(0x4C, (short)(c), 0, 0, 0)
#define Fsfirst(p, a)           gemdos(0x4E, (const char *)(p), (short)(a), 0, 0)
#define Fsnext()                gemdos(0x4F, 0, 0, 0, 0)
#define Frename(z, o, n)        gemdos(0x56, (short)(z), (const char *)(o), (const char *)(n), 0)
#define Fdatime(t, h, w)        gemdos(0x57, (void *)(t), (short)(h), (short)(w), 0)

/* ---- BIOS ---- */
#define Bconstat(d)             bios(1, (short)(d), 0, 0, 0)
#define Bconin(d)               bios(2, (short)(d), 0, 0, 0)
#define Bconout(d, c)           bios(3, (short)(d), (short)(c), 0, 0)
#define Tickcal()               bios(6, 0, 0, 0, 0)
#define Bcostat(d)              bios(8, (short)(d), 0, 0, 0)
#define Drvmap()                bios(10, 0, 0, 0, 0)
#define Kbshift(m)              bios(11, (short)(m), 0, 0, 0)

/* ---- XBIOS ---- */
/* C9b2: Setexc(34, vector) is the process's own svc #2 vector (-1 asks) */
#define Setexc(v, a)            bios(5, (short)(v), (long)(a), 0, 0)
#define Physbase()              ((void *)xbios(2, 0, 0, 0, 0))
#define Logbase()               ((void *)xbios(3, 0, 0, 0, 0))
/* C9b2: Milan's (and CT60's): Vsetscreen(-1, &info, 'VN', CMD_GETINFO 2)
 * describes the screen, its fields 64 bits wide */
#define Vsetscreen(l, p, r, m)  xbios(5, (long)(l), (long)(p), (short)(r), (short)(m))
/* C9b6c: Keytbl(-1, -1, -1), a KEYTAB in the program's own memory and the
 * keyboard's tables in force there (the kernel's: new tables not taken);
 * Supexec is refused (EINVFN: no supervisor mode for programs), there for
 * the sources that ask Ssystem first and fall back to it */
#define Keytbl(u, s, c)         ((void *)xbios(16, (long)(u), (long)(s), (long)(c), 0))
#define Supexec(f)              xbios(38, (long)(f), 0, 0, 0)
/* C9b6d: Super, as refused as Supexec (EINVFN): a program stays a user's;
 * FlyDials' list manager asks it around its reads of the clock */
#define Super(s)                gemdos(0x20, (long)(s), 0, 0, 0)
#define Getrez()                xbios(4, 0, 0, 0, 0)
#define Setcolor(n, c)          xbios(7, (short)(n), (short)(c), 0, 0)
#define Random()                xbios(17, 0, 0, 0, 0)
#define Cursconf(f, r)          xbios(21, (short)(f), (short)(r), 0, 0)
#define Settime(t)              xbios(22, (long)(t), 0, 0, 0)
#define Gettime()               xbios(23, 0, 0, 0, 0)
#define Bioskeys()              xbios(24, 0, 0, 0, 0)
#define Kbrate(i, r)            xbios(35, (short)(i), (short)(r), 0, 0)
#define Vsync()                 xbios(37, 0, 0, 0, 0)

/* The standard handles, and GEMDOS's devices. */
#define GSH_CONIN       0
#define GSH_CONOUT      1
#define GSH_AUX         2
#define GSH_PRN         3
#define GSH_BIOSCON     (-1)
#define GSH_BIOSAUX     (-2)
#define GSH_BIOSPRN     (-3)

/* Fsfirst's DTA: 32 bytes, then the name in UTF-8 (OpenTOS's long names). */
typedef struct
{
    char            dta_reserved[23];
    unsigned char   dta_attribute;
    unsigned short  dta_time;
    unsigned short  dta_date;
    unsigned int    dta_size;
    char            dta_name[96];
} __attribute__((packed)) _DTA;

/* Dfree's: four longs. */
typedef struct
{
    long b_free, b_total, b_secsiz, b_clsiz;
} _DISKINFO;

#define FA_RDONLY       0x01
#define FA_HIDDEN       0x02
#define FA_SYSTEM       0x04
#define FA_LABEL        0x08
#define FA_DIR          0x10
#define FA_CHANGED      0x20

#ifdef __cplusplus
}
#endif

#endif
