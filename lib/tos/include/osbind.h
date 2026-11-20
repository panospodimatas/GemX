/*
 * osbind.h - GEMDOS, BIOS and XBIOS for GemX's programs (libtos, X3)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The bare-metal edition's SDK header (by way of the NetBSD edition's) with GemX's calls under it:
 * the calls by their Atari names, as an ST compiler's osbind.h has them,
 * each one of libtos's three entry points, __gemdos, __bios and __xbios,
 * which answer them in the program itself on Linux's own calls (plan
 * section 5).  The result is a long, negative for an error (gemerror.h).
 * A pointer or a size is 64 bits, a word still 16.  Programs stay
 * source-compatible with the bare-metal and NetBSD editions.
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
/* tos.hyp coverage: TOS's last GEMDOS calls, MagiC's Sconfig, the network's file locks */
#define Maddalt(s, n)           gemdos(0x14, (void *)(s), (long)(n), 0, 0)
#define Srealloc(n)             gemdos(0x15, (long)(n), 0, 0, 0)
#define Sconfig(m, f)           gemdos(0x33, (short)(m), (long)(f), 0, 0)
#define Ptermres(k, c)          gemdos(0x31, (long)(k), (short)(c), 0, 0)
#define Flock(h, m, s, n)       gemdos(0x5C, (short)(h), (short)(m), (long)(s), (long)(n))
#define Nversion()              gemdos(0x60, 0, 0, 0, 0)
#define Frlock(h, s, n)         gemdos(0x62, (short)(h), (long)(s), (long)(n), 0)
#define Frunlock(h, s)          gemdos(0x63, (short)(h), (long)(s), 0, 0)
#define Funlock(h)              gemdos(0x65, (short)(h), 0, 0, 0)
#define Fflush(h)               gemdos(0x66, (short)(h), 0, 0, 0)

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

/* ---- tos.hyp coverage: the rest of the BIOS and XBIOS (libtos's xbiosx.c, xbsound.c), MiNTLib's names */
#define Getmpb(p)               bios(0, (void *)(p), 0, 0, 0)
#define Rwabs(rw, b, n, r, d)   __bios(4, (short)(rw), (long)(b), (short)(n), (short)(r), (short)(d))
#define Getbpb(d)               ((void *)bios(7, (short)(d), 0, 0, 0))
#define Mediach(d)              bios(9, (short)(d), 0, 0, 0)
#define Initmouse(t, p, v)      xbios(0, (short)(t), (void *)(p), (void *)(v), 0)
#define Ssbrk(n)                ((void *)xbios(1, (short)(n), 0, 0, 0))
#define Setscreen(l, p, r)      xbios(5, (long)(l), (long)(p), (short)(r), 0)
#define Setpalette(p)           xbios(6, (const void *)(p), 0, 0, 0)
#define Floprd(b, f, d, s, t, sd, n)  __xbios(8, (long)(b), (short)(d), (short)(s), (short)(t), (short)(n))
#define Flopwr(b, f, d, s, t, sd, n)  __xbios(9, (long)(b), (short)(d), (short)(s), (short)(t), (short)(n))
#define Flopfmt(b, f, d, sp, t, sd, i, m, v)  __xbios(10, (long)(b), (short)(d), (short)(sp), (short)(t), (short)(sd))
#define Flopver(b, f, d, s, t, sd, n) __xbios(19, (long)(b), (short)(d), (short)(s), (short)(t), (short)(n))
#define Dbmsg(r, n, a)          xbios(11, (short)(r), (short)(n), (long)(a), 0)
#define Midiws(n, p)            xbios(12, (short)(n), (const void *)(p), 0, 0)
#define Mfpint(n, v)            xbios(13, (short)(n), (void *)(v), 0, 0)
#define Iorec(d)                ((void *)xbios(14, (short)(d), 0, 0, 0))
#define Rsconf(b, c, u, r, t, s) __xbios(15, (short)(b), (short)(c), (short)(u), (short)(r), ((long)(t) << 16) | (unsigned short)(s))
#define Protobt(b, s, t, e)     xbios(18, (void *)(b), (long)(s), (short)(t), (short)(e))
#define Scrdmp()                xbios(20, 0, 0, 0, 0)
#define Ikbdws(n, p)            xbios(25, (short)(n), (const void *)(p), 0, 0)
#define Jdisint(n)              xbios(26, (short)(n), 0, 0, 0)
#define Jenabint(n)             xbios(27, (short)(n), 0, 0, 0)
#define Giaccess(d, r)          xbios(28, (short)(d), (short)(r), 0, 0)
#define Offgibit(m)             xbios(29, (short)(m), 0, 0, 0)
#define Ongibit(m)              xbios(30, (short)(m), 0, 0, 0)
#define Xbtimer(t, c, d, v)     xbios(31, (short)(t), (short)(c), (short)(d), (void *)(v))
#define Dosound(p)              xbios(32, (const void *)(p), 0, 0, 0)
#define Setprt(c)               xbios(33, (short)(c), 0, 0, 0)
#define Kbdvbase()              ((void *)xbios(34, 0, 0, 0, 0))
#define Prtblk(p)               xbios(36, (void *)(p), 0, 0, 0)
#define Puntaes()               xbios(39, 0, 0, 0, 0)
#define Floprate(d, r)          xbios(41, (short)(d), (short)(r), 0, 0)
#define DMAread(s, n, b, d)     xbios(42, (long)(s), (short)(n), (void *)(b), (short)(d))
#define DMAwrite(s, n, b, d)    xbios(43, (long)(s), (short)(n), (const void *)(b), (short)(d))
#define Bconmap(d)              xbios(44, (short)(d), 0, 0, 0)
#define NVMaccess(o, s, n, b)   xbios(46, (short)(o), (short)(s), (short)(n), (void *)(b))
#define Waketime(d, t)          xbios(47, (unsigned short)(d), (unsigned short)(t), 0, 0)
#define Blitmode(m)             xbios(64, (short)(m), 0, 0, 0)
#define EsetShift(m)            xbios(80, (short)(m), 0, 0, 0)
#define EgetShift()             xbios(81, 0, 0, 0, 0)
#define EsetBank(b)             xbios(82, (short)(b), 0, 0, 0)
#define EsetColor(n, c)         xbios(83, (short)(n), (short)(c), 0, 0)
#define EsetPalette(f, n, p)    xbios(84, (short)(f), (short)(n), (void *)(p), 0)
#define EgetPalette(f, n, p)    xbios(85, (short)(f), (short)(n), (void *)(p), 0)
#define EsetGray(m)             xbios(86, (short)(m), 0, 0, 0)
#define EsetSmear(m)            xbios(87, (short)(m), 0, 0, 0)
#define VsetMode(m)             xbios(88, (short)(m), 0, 0, 0)
#define VgetMonitor()           xbios(89, 0, 0, 0, 0)
#define mon_type()              VgetMonitor()
#define VsetSync(e)             xbios(90, (short)(e), 0, 0, 0)
#define VgetSize(m)             xbios(91, (short)(m), 0, 0, 0)
#define VsetVars(...)           xbios(92, 0, 0, 0, 0)
#define VsetRGB(f, n, p)        xbios(93, (short)(f), (short)(n), (const void *)(p), 0)
#define VgetRGB(f, n, p)        xbios(94, (short)(f), (short)(n), (void *)(p), 0)
#define ValidMode(m)            xbios(95, (short)(m), 0, 0, 0)
#define VcheckMode(m)           ValidMode(m)
#define VsetMask(a, o, v)       xbios(150, (short)(a), (short)(o), (short)(v), 0)
/* the Falcon's DSP56001 (libtos's dsp.c: Hatari's core, emulated) */
typedef struct { short blocktype; long blocksize; void *blockaddr; } DSPBLOCK;
#define Dsp_DoBlock(i, ni, o, no)       xbios(96, (void *)(i), (long)(ni), (void *)(o), (long)(no))
#define Dsp_BlkHandShake(i, ni, o, no)  xbios(97, (void *)(i), (long)(ni), (void *)(o), (long)(no))
#define Dsp_BlkUnpacked(i, ni, o, no)   xbios(98, (void *)(i), (long)(ni), (void *)(o), (long)(no))
#define Dsp_InStream(i, bs, nb, d)      xbios(99, (void *)(i), (long)(bs), (long)(nb), (long *)(d))
#define Dsp_OutStream(o, bs, nb, d)     xbios(100, (void *)(o), (long)(bs), (long)(nb), (long *)(d))
#define Dsp_IOStream(i, o, bi, bo, nb, d) __xbios(101, (long)(i), (long)(o), (long)(bi), (long)(bo), \
                                                (long)(long[]){ (long)(nb), (long)(d) })
#define Dsp_RemoveInterrupts(m)         xbios(102, (short)(m), 0, 0, 0)
#define Dsp_GetWordSize()               xbios(103, 0, 0, 0, 0)
#define Dsp_Lock()                      xbios(104, 0, 0, 0, 0)
#define Dsp_Unlock()                    xbios(105, 0, 0, 0, 0)
#define Dsp_Available(x, y)             xbios(106, (long *)(x), (long *)(y), 0, 0)
#define Dsp_Reserve(x, y)               xbios(107, (long)(x), (long)(y), 0, 0)
#define Dsp_LoadProg(f, a, b)           xbios(108, (const char *)(f), (short)(a), (void *)(b), 0)
#define Dsp_ExecProg(c, s, a)           xbios(109, (const void *)(c), (long)(s), (short)(a), 0)
#define Dsp_ExecBoot(c, s, a)           xbios(110, (const void *)(c), (long)(s), (short)(a), 0)
#define Dsp_LodToBinary(f, c)           xbios(111, (const char *)(f), (void *)(c), 0, 0)
#define Dsp_TriggerHC(v)                xbios(112, (short)(v), 0, 0, 0)
#define Dsp_RequestUniqueAbility()      xbios(113, 0, 0, 0, 0)
#define Dsp_GetProgAbility()            xbios(114, 0, 0, 0, 0)
#define Dsp_FlushSubroutines()          xbios(115, 0, 0, 0, 0)
#define Dsp_LoadSubroutine(p, s, a)     xbios(116, (const void *)(p), (long)(s), (short)(a), 0)
#define Dsp_InqSubrAbility(a)           xbios(117, (short)(a), 0, 0, 0)
#define Dsp_RunSubroutine(h)            xbios(118, (short)(h), 0, 0, 0)
#define Dsp_Hf0(f)                      xbios(119, (short)(f), 0, 0, 0)
#define Dsp_Hf1(f)                      xbios(120, (short)(f), 0, 0, 0)
#define Dsp_Hf2()                       xbios(121, 0, 0, 0, 0)
#define Dsp_Hf3()                       xbios(122, 0, 0, 0, 0)
#define Dsp_BlkWords(i, ni, o, no)      xbios(123, (void *)(i), (long)(ni), (void *)(o), (long)(no))
#define Dsp_BlkBytes(i, ni, o, no)      xbios(124, (void *)(i), (long)(ni), (void *)(o), (long)(no))
#define Dsp_HStat()                     xbios(125, 0, 0, 0, 0)
#define Dsp_SetVectors(r, t)            xbios(126, (void *)(r), (void *)(t), 0, 0)
#define Dsp_MultBlocks(ns, nr, s, r)    xbios(127, (long)(ns), (long)(nr), (DSPBLOCK *)(s), (DSPBLOCK *)(r))
#define Locksnd()               xbios(128, 0, 0, 0, 0)
#define Unlocksnd()             xbios(129, 0, 0, 0, 0)
#define Soundcmd(m, d)          xbios(130, (short)(m), (short)(d), 0, 0)
#define Setbuffer(r, b, e)      xbios(131, (short)(r), (void *)(b), (void *)(e), 0)
#define Setmode(m)              xbios(132, (short)(m), 0, 0, 0)
#define Settracks(p, r)         xbios(133, (short)(p), (short)(r), 0, 0)
#define Setmontracks(t)         xbios(134, (short)(t), 0, 0, 0)
#define Setinterrupt(s, c)      xbios(135, (short)(s), (short)(c), 0, 0)
#define Buffoper(m)             xbios(136, (short)(m), 0, 0, 0)
#define Dsptristate(d, r)       xbios(137, (short)(d), (short)(r), 0, 0)
#define Gpio(m, d)              xbios(138, (short)(m), (short)(d), 0, 0)
#define Devconnect(s, d, c, p, r) __xbios(139, (short)(s), (short)(d), (short)(c), (short)(p), (short)(r))
#define Sndstatus(r)            xbios(140, (short)(r), 0, 0, 0)
#define Buffptr(p)              xbios(141, (void *)(p), 0, 0, 0)

/* The standard handles, and GEMDOS's devices. */
#define GSH_CONIN       0
#define GSH_CONOUT      1
#define GSH_AUX         2
#define GSH_PRN         3
#define GSH_BIOSCON     (-1)
#define GSH_BIOSAUX     (-2)
#define GSH_BIOSPRN     (-3)

/* Fsfirst's DTA: 32 bytes, then the name in UTF-8 (the bare-metal edition's long names). */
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
