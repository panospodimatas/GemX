/*
 * mintbind.h - the GEMDOS extensions, on FreeMiNT's numbers (libtos, X3)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The bare-metal edition's SDK header as it is, for source compatibility.  GemX's
 * libtos answers the folder, process and id calls of FreeMiNT's (X3);
 * a call it does not answer gives EINVFN.  Ported software uses Linux's
 * POSIX calls directly, not these.
 */

#ifndef _MINTBIND_H
#define _MINTBIND_H

#include <osbind.h>

#define PE_LOADGO       0       /* Pexec: load, go, wait for its code */
#define PE_ASYNC        100     /* FreeMiNT's: load, go beside it, its pid */

#define Pwait()                 gemdos(0x109, 0, 0, 0, 0)
#define Pgetpid()               gemdos(0x10B, 0, 0, 0, 0)
#define Pgetppid()              gemdos(0x10C, 0, 0, 0, 0)
#define Pwait3(f, r)            gemdos(0x11C, (short)(f), (long *)(r), 0, 0)
#define Pwaitpid(p, f, r)       gemdos(0x13A, (long)(p), (short)(f), (long *)(r), 0)       /* (a pid: long) */
#define Pkill(p, s)             gemdos(0x111, (long)(p), (short)(s), 0, 0)      /* M2: any, or a group */
#define Pfork()                 gemdos(0x11B, 0, 0, 0, 0)       /* M3: a copy-on-write child; 0 in it, its pid in the parent */
#define Pvfork()                gemdos(0x113, 0, 0, 0, 0)       /* M3: the same fork here (a real MMU, copy-on-write) */

#define WNOHANG         1

/* C9b2: MagiC's shared libraries (sdk/lib/dl.c): the handle is the
 * library's base; *fn is Slbexec, which calls function n of the library's
 * slb_functions */
typedef void *SHARED_LIB;
typedef long (*SLB_EXEC)(SHARED_LIB sl, long fn, long nargs, ...);
long Slbopen(const char *name, const char *path, long min_ver, SHARED_LIB *sl, SLB_EXEC *fn);
long Slbclose(SHARED_LIB sl);
long Slbexec(SHARED_LIB sl, long fn, long nargs, ...);     /* nargs a long (va_start after it) */

/* C9b2: FreeMiNT's semaphores: mode 0 make (owned), 1 destroy, 2 own
 * (timeout ms: 0 none, -1 for ever), 3 let go */
#define Psemaphore(m, id, t)    gemdos(0x134, (short)(m), (long)(id), (long)(t), 0)

/* C9b2: threads, the bare-metal edition's one call of its own (GEMDOS 0x1B0; pthread.h and
 * threads.h are over it): 0 create(entry, arg, stack), 1 exit(code),
 * 2 join(tid), 3 self, 4 wait(word, value, ms), 5 wake(word, n), 6 yield */
#define Pthread(op, a, b, c)    gemdos(0x1B0, (short)(op), (long)(a), (long)(b), (long)(c))

/* C9d: Sremote, the bare-metal edition's (GEMDOS 0x1B1): a VNC viewer's input -- 1 a key
 * (scan code, character), 2 a scancode as a keyboard's, 3 the pointer (x,
 * y, buttons), only from C:\SYSTEM\VNCSRV.PRG; 4 the pointer since last
 * taken into a 152-byte record, 1 if it changed (VDI.SLB's) */
#define Sremote(op, a, b, c)    gemdos(0x1B1, (short)(op), (long)(a), (long)(b), (long)(c))
#define Syield()                gemdos(0xFF, 0, 0, 0, 0)

/* C9b4: FreeMiNT's Ssystem, S_GETCOOKIE: a cookie's value into *v (0), or
 * -1 when the jar has none; C9b5c: S_SETCOOKIE, _AKP's keyboard half (the
 * layout in force at once) and _IDT -- any other EACCDN */
#define Ssystem(m, a, b)        gemdos(0x154, (short)(m), (long)(a), (long)(b), 0)

/* C9b5d: FreeMiNT's Shutdown: 0 halt, 1 warm and 2 cold restart (the
 * computer started again), 3 power off; libtos asks INIT (proc.c) */
#define SHUT_HALT       0
#define SHUT_BOOT       1
#define SHUT_COLD       2
#define SHUT_POWER      3
#define Shutdown(m)             gemdos(0x151, (long)(m), 0, 0, 0)
#define S_GETCOOKIE     8
#define S_SETCOOKIE     9
#define SIGHUP          1
#define SIGINT          2
#define SIGKILL         9
#define SIGTERM         15

/* C8: GEMDOS's objects that are not files */
#define Fpipe(h)                gemdos(0x100, (short *)(h), 0, 0, 0)
#define Fcntl(f, a, c)          gemdos(0x104, (short)(f), (long)(a), (long)(c), 0)   /* the command whole (Linux's ioctls too) */
#define Finstat(f)              gemdos(0x105, (short)(f), 0, 0, 0)
#define Foutstat(f)             gemdos(0x106, (short)(f), 0, 0, 0)
#define Fselect(t, r, w, x)     gemdos(0x11D, (unsigned short)(t), (long *)(r), (long *)(w), (long *)(x))

#ifndef FIONREAD		/* the system's header first: its own */
#define FIONREAD        (('F' << 8) | 1)
#endif
#ifndef FIONWRITE		/* the system's header first: its own */
#define FIONWRITE       (('F' << 8) | 2)
#endif
#ifndef F_GETFD		/* the system's header first: its own */
#define F_GETFD         1       /* C9b4: FD_CLOEXEC, the bare-metal edition's "its owner's alone" */
#endif
#ifndef F_SETFD		/* the system's header first: its own */
#define F_SETFD         2
#endif
#ifndef FD_CLOEXEC		/* the system's header first: its own */
#define FD_CLOEXEC      1
#endif
#ifndef F_GETFL		/* the system's header first: its own */
#define F_GETFL         3
#endif
#ifndef F_SETFL		/* the system's header first: its own */
#define F_SETFL         4
#endif
#ifndef O_NDELAY		/* the system's header first: its own */
#define O_NDELAY        0x100
#endif
#define FPTYSLAVE       (('B' << 8) | 0x50)     /* the bare-metal edition's: a pty master's slave handle */
#define FPTYSIZE        (('B' << 8) | 0x51)     /* the bare-metal edition (C9b4b): its size, columns | rows << 16 */
#define FSIZE           (('B' << 8) | 0x52)     /* the bare-metal edition (C9f1): a file's length, not seeking */
#define FTTYFG          (('B' << 8) | 0x53)     /* the bare-metal edition (BBCON.PRG): a child into its terminal's foreground */
#define FSOCKRESOLVE    (('B' << 8) | 0x54)     /* the bare-metal edition's: on a socket, { char *name; uint32_t addr; }'s
                                                   address by the kernel's DNS: 0, or -33 no such name
                                                   (a new one takes the next number: 0x52 was taken twice) */

/* A terminal's size (a console window's, a pty's), into a struct winsize
 * (tvision): GemX takes Linux's struct and TIOCGWINSZ, which Fcntl
 * answers as FreeMiNT's (('T' << 8) | 11) */
#include <sys/ioctl.h>

/* C8b: sockets, FreeMiNT's calls on its numbers.  A socket is a GEMDOS
 * handle: Fread, Fwrite, Fclose, Fselect and Finstat work on it.  Errors
 * are FreeMiNT's socket errors, -300 ENOTSOCK .. -326 EAGAIN (-321
 * ECONNREFUSED, -320 ETIMEDOUT, -313 ENETUNREACH ...), GEMDOS's for the
 * rest. */
#define Fsocket(d, t, p)        gemdos(0x160, (long)(d), (long)(t), (long)(p), 0)
#define Faccept(f, a, l)        gemdos(0x162, (short)(f), (void *)(a), (unsigned long *)(l), 0)
#define Fconnect(f, a, l)       gemdos(0x163, (short)(f), (const void *)(a), (unsigned long)(l), 0)
#define Fbind(f, a, l)          gemdos(0x164, (short)(f), (const void *)(a), (unsigned long)(l), 0)
#define Flisten(f, b)           gemdos(0x165, (short)(f), (long)(b), 0, 0)
#define Fshutdown(f, h)         gemdos(0x16E, (short)(f), (long)(h), 0, 0)
#define Fsetsockopt(f, lv, n, v, l)  gemdos6(0x16A, (short)(f), (long)(lv), (long)(n), (const void *)(v), (unsigned long)(l))
#define Fgetsockopt(f, lv, n, v, l)  gemdos6(0x16B, (short)(f), (long)(lv), (long)(n), (void *)(v), (unsigned long *)(l))
#define Fgetpeername(f, a, l)   gemdos(0x16C, (short)(f), (void *)(a), (unsigned long *)(l), 0)
#define Fgetsockname(f, a, l)   gemdos(0x16D, (short)(f), (void *)(a), (unsigned long *)(l), 0)
#define Frecvfrom(f, b, n, fl, a, l) gemdos7(0x168, (short)(f), (void *)(b), (unsigned long)(n), (long)(fl), (void *)(a), (unsigned long *)(l))
#define Fsendto(f, b, n, fl, a, l)   gemdos7(0x169, (short)(f), (const void *)(b), (unsigned long)(n), (long)(fl), (const void *)(a), (unsigned long)(l))

/* Long names: FreeMiNT's folder calls.  A name may be 255 characters,
 * a path 1024 bytes with its NUL (Dpathconf says so); Fsfirst's DTA holds
 * 95 bytes of a name and gives the 8.3 alias for a longer one, these give
 * it whole.  Dopendir's flag 0: each entry is its index (4 bytes), then
 * its name; flag 1: its 8.3 name alone.  Dreaddir: 0, ENMFIL (-49) after
 * the last, ERANGE_TOS (-64) if len is too small for it. */
typedef struct xattr
{
    unsigned short  mode;
    int             index;
    unsigned short  dev, rdev, nlink, uid, gid;
    int             size, blksize, nblocks;
    unsigned short  mtime, mdate, atime, adate, ctime, cdate;
    unsigned short  attr, reserved2;
    int             reserved3[2];
} __attribute__((packed)) XATTR;

#define Dpathconf(n, m)         gemdos(0x124, (const char *)(n), (short)(m), 0, 0)
#define Dopendir(n, f)          gemdos(0x128, (const char *)(n), (short)(f), 0, 0)
#define Dreaddir(l, d, b)       gemdos(0x129, (short)(l), (long)(d), (char *)(b), 0)
#define Drewinddir(d)           gemdos(0x12A, (long)(d), 0, 0, 0)
#define Dclosedir(d)            gemdos(0x12B, (long)(d), 0, 0, 0)
#define Fxattr(f, n, x)         gemdos(0x12C, (short)(f), (const char *)(n), (XATTR *)(x), 0)
/* M4: links on JFS.  Flink makes `new` a hard link to `old`; Fsymlink
 * makes `new` a symbolic link whose text is `old`; Freadlink reads that
 * text (not NUL-ended) into buf, returning its length. */
#define Flink(old, new)         gemdos(0x12D, (const char *)(old), (const char *)(new), 0, 0)
#define Fsymlink(old, new)      gemdos(0x12E, (const char *)(old), (const char *)(new), 0, 0)
#define Freadlink(siz, buf, nm) gemdos(0x12F, (short)(siz), (char *)(buf), (const char *)(nm), 0)
#define Dgetcwd(b, d, s)        gemdos(0x13B, (char *)(b), (short)(d), (short)(s), 0)
#define Dxreaddir(l, d, b, x, r) gemdos6(0x142, (short)(l), (long)(d), (char *)(b), (XATTR *)(x), (long *)(r))

#define DP_IOPEN        0
#define DP_MAXLINKS     1
#define DP_PATHMAX      2
#define DP_NAMEMAX      3
#define DP_ATOMIC       4
#define DP_TRUNC        5
#define DP_CASE         6
#define DP_MODEATTR     7
#define DP_XATTRFIELDS  8

/* the calls with more than four arguments (ottrap.h, as osbind.h's) */
#define gemdos6(f, a, b, c, d, e)       __gemdos((long)(f), (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), 0L)
#define gemdos7(f, a, b, c, d, e, g)    __gemdos((long)(f), (long)(a), (long)(b), (long)(c), (long)(d), (long)(e), (long)(g))

/* The MiNT phase 1: FreeMiNT's calls as the single-user bare-metal edition answers them.  The ids are 0 (one user,
 * root); 0 is the only one that may be set (EACCDN for any other).  Pnice and Prenice give FreeMiNT's
 * priority, -nice; Pgetpriority nice + 20.  Sysconf: -1 the highest n, 0 memory regions, 1 an argument's
 * length, 2 open files, 3 groups, 4 processes (0x7FFFFFFF: no limit).  Psysctl: BSD's kern.ostype,
 * .osrelease, .osrevision, .version, .hostname; hw.machine, .model, .ncpu, .byteorder, .physmem (8
 * bytes), .usermem (8), .pagesize -- read alone.  Fsync and Sync: every write is on its drive when it
 * returns.  Fstat64 and Ffstat64 fill a struct mint_stat.  Fpoll's struct pollfd is <poll.h>'s. */
#define Pgetuid()               gemdos(0x10F, 0, 0, 0, 0)
#define Pgetgid()               gemdos(0x114, 0, 0, 0, 0)
#define Pgeteuid()              gemdos(0x138, 0, 0, 0, 0)
#define Pgetegid()              gemdos(0x139, 0, 0, 0, 0)
#define Pgetauid()              gemdos(0x145, 0, 0, 0, 0)
#define Psetuid(i)              gemdos(0x110, (short)(i), 0, 0, 0)
#define Psetgid(i)              gemdos(0x115, (short)(i), 0, 0, 0)
#define Pseteuid(i)             gemdos(0x143, (short)(i), 0, 0, 0)
#define Psetegid(i)             gemdos(0x144, (short)(i), 0, 0, 0)
#define Psetauid(i)             gemdos(0x146, (short)(i), 0, 0, 0)
#define Psetreuid(r, e)         gemdos(0x14E, (short)(r), (short)(e), 0, 0)
#define Psetregid(r, e)         gemdos(0x14F, (short)(r), (short)(e), 0, 0)
#define Pgetgroups(n, g)        gemdos(0x147, (short)(n), (short *)(g), 0, 0)
#define Psetgroups(n, g)        gemdos(0x148, (short)(n), (short *)(g), 0, 0)
#define Pumask(m)               gemdos(0x133, (short)(m), 0, 0, 0)
#define Pusrval(v)              gemdos(0x118, (long)(v), 0, 0, 0)
#define Pdomain(d)              gemdos(0x119, (short)(d), 0, 0, 0)
#define Prusage(r)              gemdos(0x11E, (long *)(r), 0, 0, 0)
#define Psetlimit(i, v)         gemdos(0x11F, (short)(i), (long)(v), 0, 0)
#define Pnice(d)                gemdos(0x10A, (short)(d), 0, 0, 0)
#define Prenice(p, d)           gemdos(0x127, (long)(p), (short)(d), 0, 0)
#define Pgetpriority(w, i)      gemdos(0x158, (short)(w), (long)(i), 0, 0)
#define Psetpriority(w, i, p)   gemdos(0x159, (short)(w), (long)(i), (short)(p), 0)
#define Sysconf(n)              gemdos(0x122, (short)(n), 0, 0, 0)
#define Psysctl(n, nl, o, ol, nw, nwl) gemdos7(0x15E, (const int *)(n), (unsigned)(nl), (void *)(o), \
                                               (unsigned long *)(ol), (const void *)(nw), (unsigned long)(nwl))
#define Suptime(u, a)           gemdos(0x13F, (long *)(u), (long *)(a), 0, 0)
#define Tsettimeofday(t, z)     gemdos(0x156, (const void *)(t), (const void *)(z), 0, 0)
#define Tadjtime(d, o)          gemdos(0x157, (const void *)(d), (void *)(o), 0, 0)
#define Salert(m)               gemdos(0x13C, (const char *)(m), 0, 0, 0)
#define Mvalidate(p, a, n, f)   gemdos(0x141, (long)(p), (const void *)(a), (unsigned long)(n), (long)(f))
/* M5: process tracing for a debugger (requests + struct ptrace_regs in <sys/ptrace.h>) */
#define Ptrace(req, pid, addr, data) gemdos(0x140, (short)(req), (long)(pid), (void *)(addr), (long)(data))
#define Maccess(a, n, m)        gemdos(0x17D, (const void *)(a), (unsigned long)(n), (short)(m), 0)
#define Fpoll(f, n, t)          gemdos(0x15A, (void *)(f), (unsigned long)(n), (long)(t), 0)
#define Fsync(f)                gemdos(0x103, (short)(f), 0, 0, 0)
#define Sync()                  gemdos(0x150, 0, 0, 0, 0)
#define Fgetchar(f, m)          gemdos(0x107, (short)(f), (short)(m), 0, 0)
#define Fputchar(f, c, m)       gemdos(0x108, (short)(f), (long)(c), (short)(m), 0)
#define Freadv(f, v, n)         gemdos(0x15C, (short)(f), (const void *)(v), (long)(n), 0)
#define Fwritev(f, v, n)        gemdos(0x15B, (short)(f), (const void *)(v), (long)(n), 0)
#define Fstat64(fl, n, s)       gemdos(0x14B, (short)(fl), (const char *)(n), (struct mint_stat *)(s), 0)
#define Ffstat64(f, s)          gemdos(0x15D, (short)(f), (struct mint_stat *)(s), 0, 0)
#define Fseek64(h, l, f, w, p)  gemdos6(0x14C, (long)(h), (long)(l), (short)(f), (short)(w), (long long *)(p))
#define Fchdir(f)               gemdos(0x181, (long)(f), 0, 0, 0)
#define Ffdopendir(f)           gemdos(0x182, (long)(f), 0, 0, 0)
#define Fdirfd(d)               gemdos(0x183, (long)(d), 0, 0, 0)
#define Dreadlabel(p, l, n)     gemdos(0x152, (const char *)(p), (char *)(l), (short)(n), 0)
#define Dwritelabel(p, l)       gemdos(0x153, (const char *)(p), (const char *)(l), 0, 0)
#define Dlock(m, d)             gemdos(0x135, (short)(m), (short)(d), 0, 0)
#define MINTEOF         0xFF1A  /* Fgetchar's at the end */
#define F_GETLK_MINT    5       /* Fcntl's record locks, FreeMiNT's numbers (fcntl() takes newlib's) */
#define F_SETLK_MINT    6
#define F_SETLKW_MINT   7
#ifndef ELOCKED		/* the system's header first: its own */
#define ELOCKED         (-58)
#endif

/* FreeMiNT's struct stat, Fstat64's and Ffstat64's */
struct mint_time
{
    int high_time, time, nanoseconds;
};

struct mint_stat
{
    long long        st_dev;
    unsigned int     st_ino, st_mode, st_nlink, st_uid, st_gid;
    long long        st_rdev;
    struct mint_time st_atim, st_mtim, st_ctim;
    long long        st_size, st_blocks;
    unsigned int     st_blksize, st_flags, st_gen;
    int              res[7];
};

/* the types: BSD's headers (C9), which libgemx's socket functions take */
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#define GEMDOS_ENOTSOCK     (-300)
#define GEMDOS_ENETUNREACH  (-313)
#define GEMDOS_ECONNREFUSED (-321)
#define GEMDOS_ETIMEDOUT    (-320)
#define GEMDOS_EAGAIN       (-326)

/* C9 */
#define Tgettimeofday(tv, tz)   gemdos(0x155, (void *)(tv), (void *)(tz), 0, 0)

/* ---- the MiNT phase 2: signals, process groups, alarms (FreeMiNT's numbers; newlib's signals) ---- */

/* Psigaction's: the action of a signal.  handler 0 the default, 1 ignore; flags SA_*, as <sys/signal.h>
 * has them; restorer, the code a handler returns to (LIBC's __ot_sigreturn, which calls Psigreturn) */
struct ot_sigaction
{
    unsigned long   handler, mask, flags, restorer;
};

/* the frame a handler is called with (its third argument: x2, rdx), on the thread's stack: what
 * Psigreturn puts back */
#define OT_SIGFRAME_MAGIC       0x4F54534947465231ULL   /* "OTSIGFR1" */
#ifdef __x86_64__
struct ot_sigframe
{
    unsigned long   magic, mask;
    unsigned long   call[8];                            /* rdi rsi rdx r10 r8 r9 r12 r13 */
    unsigned long   rax, rbx, rcx, rbp, r11, r14, r15;
    unsigned long   fault;                              /* a page fault's address (cr2) */
    unsigned long   pad, vector, error, rip, cs, rflags, rsp, ss;
    unsigned char   pad2[48];
    unsigned char   xsave[832];     /* XSAVE's standard form: fxsave's 512 bytes (x87, MXCSR, xmm0-15),
                                     * the header, ymm0-15's upper halves; fxsave's alone without AVX */
    struct { int signo, code, pid, pad; unsigned long addr; } info;     /* rsi */
};
#elif defined(__aarch64__)
struct ot_sigframe
{
    unsigned long   magic, mask;
    unsigned long   x[31], sp, pc, pstate, esr, fault;   /* fault: the faulting address (FAR); not "far",
                                                          * which the retro DOS headers (commcon) #define */
    __uint128_t     q[32];
    unsigned long   fpsr, fpcr;
    struct { int signo, code, pid, pad; unsigned long addr; } info;     /* x1 */
};
#elif defined(__arm__)
struct ot_sigframe                                      /* (32-bit ARM, X18; the magic's low word) */
{
    unsigned long   magic, mask;
    unsigned long   r[16], cpsr, fault;                 /* r0-r15; the faulting address (FAR) */
    unsigned long long d[32];                           /* VFP's d0-d31 */
    unsigned long   fpscr;
    struct { int signo, code, pid, pad; unsigned long addr; } info;     /* r1 */
};
#endif

#define PW_STATUS               0x100   /* Pwaitpid's flag: Unix's wait status in the low word */
#define PW_UNTRACED             2       /* with it: a stopped child too */

#define Psignal(s, h)           gemdos(0x112, (short)(s), (long)(h), 0, 0)
#define Psigblock(m)            gemdos(0x116, (unsigned long)(m), 0, 0, 0)
#define Psigsetmask(m)          gemdos(0x117, (unsigned long)(m), 0, 0, 0)
#define Psigreturn()            gemdos(0x11A, 0, 0, 0, 0)
#define Pause()                 gemdos(0x121, 0, 0, 0, 0)
#define Psigpending()           gemdos(0x123, 0, 0, 0, 0)
#define Psigpause(m)            gemdos(0x136, (unsigned long)(m), 0, 0, 0)
#define Psigaction(s, a, o)     gemdos(0x137, (short)(s), (const struct ot_sigaction *)(a), \
                                       (struct ot_sigaction *)(o), 0)
#define Pgetpgrp()              gemdos(0x10D, 0, 0, 0, 0)
#define Psetpgrp(p, g)          gemdos(0x10E, (long)(p), (long)(g), 0, 0)
#define Talarm(s)               gemdos(0x120, (long)(s), 0, 0, 0)
#define Tmalarm(ms)             gemdos(0x13D, (long)(ms), 0, 0, 0)
#define Tsetitimer(w, i, v, oi, ov) gemdos6(0x149, (short)(w), (long *)(i), (long *)(v), (long *)(oi), \
                                            (long *)(ov))

static inline unsigned short ot_htons(unsigned short v)
{
    return (unsigned short)(v << 8 | v >> 8);
}

static inline in_addr_t ot_ipv4(unsigned a, unsigned b, unsigned c, unsigned d)
{
    return a | b << 8 | c << 16 | d << 24;      /* network order, as stored */
}

/* ---- M4: System V IPC -- the raw GEMDOS calls ----------------------------- */

/* The constants (IPC_*, GETVAL/SETVAL), struct sembuf and SHM_RDONLY come
 * from the POSIX headers, so a program that includes <sys/sem.h> and
 * mintbind.h gets one definition of each. */
#include <sys/ipc.h>
#include <sys/sem.h>
#include <sys/msg.h>
#include <sys/shm.h>

#define Pshmget(key, sz, flg)       gemdos(0x170, (long)(key), (long)(sz), (short)(flg), 0)
#define Pshmctl(id, cmd, buf)       gemdos(0x171, (long)(id), (short)(cmd), (void *)(buf), 0)
#define Pshmat(id, addr, flg)       gemdos(0x172, (long)(id), (void *)(addr), (short)(flg), 0)
#define Pshmdt(addr)                gemdos(0x173, (void *)(addr), 0, 0, 0)
#define Psemget(key, n, flg)        gemdos(0x174, (long)(key), (short)(n), (short)(flg), 0)
#define Psemctl(id, num, cmd, arg)  gemdos(0x175, (long)(id), (short)(num), (short)(cmd), (long)(arg))
#define Psemop(id, sops, n)         gemdos(0x176, (long)(id), (struct sembuf *)(sops), (long)(n), 0)
#define Psemconfig(flg)             gemdos(0x177, (long)(flg), 0, 0, 0)
#define Pmsgget(key, flg)           gemdos(0x178, (long)(key), (short)(flg), 0, 0)
#define Pmsgctl(id, cmd, buf)       gemdos(0x179, (long)(id), (short)(cmd), (void *)(buf), 0)
#define Pmsgsnd(id, p, sz, flg)     gemdos(0x17A, (long)(id), (void *)(p), (long)(sz), (short)(flg))
#define Pmsgrcv(id, p, sz, t, flg)  gemdos6(0x17B, (long)(id), (void *)(p), (long)(sz), (long)(t), (short)(flg))

/* tos.hyp coverage: the rest of FreeMiNT's GEMDOS (libtos's mint.c) */
#define Ffchown(f, u, g)        gemdos(0x101, (short)(f), (short)(u), (short)(g), 0)
#define Ffchmod(f, m)           gemdos(0x102, (short)(f), (short)(m), 0, 0)
#define Fchown(n, u, g)         gemdos(0x131, (const char *)(n), (short)(u), (short)(g), 0)
#define Fchmod(n, m)            gemdos(0x132, (const char *)(n), (short)(m), 0, 0)
#define Fchown16(n, u, g, f)    gemdos(0x180, (const char *)(n), (short)(u), (short)(g), (short)(f))
#define Dcntl(c, n, a)          gemdos(0x130, (short)(c), (const char *)(n), (long)(a), 0)
#define Dchroot(n)              gemdos(0x14A, (const char *)(n), 0, 0, 0)
#define Dsetkey(h, l, k, c)     gemdos(0x14D, (long)(h), (long)(l), (const char *)(k), (short)(c))
#define Pmsg(m, b, p)           gemdos(0x125, (short)(m), (long)(b), (void *)(p), 0)
#define Fmidipipe(p, i, o)      gemdos(0x126, (short)(p), (short)(i), (short)(o), 0)
#define Psigintr(v, s)          gemdos(0x13E, (short)(v), (short)(s), 0, 0)
#define Pemulation(w, o, a)     gemdos(0x15F, (short)(w), (short)(o), (long)(a), 0)
#define Fsocketpair(d, t, p, f) gemdos(0x161, (long)(d), (long)(t), (long)(p), (short *)(f))
#define Frecvmsg(f, m, fl)      gemdos(0x166, (short)(f), (void *)(m), (long)(fl), 0)
#define Fsendmsg(f, m, fl)      gemdos(0x167, (short)(f), (const void *)(m), (long)(fl), 0)
#define Mmap(a, n, p, fl, f, o) gemdos7(0x17E, (void *)(a), (unsigned long)(n), (long)(p), (long)(fl), (short)(f), (long)(o))
#define Munmap(a, n)            gemdos(0x17F, (void *)(a), (unsigned long)(n), 0, 0)

/* Pmsg's message */
typedef struct {
    long    msg1, msg2;
    short   pid;
} PMSG;

#endif
