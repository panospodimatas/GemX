/*
 * OpenCon header
 *
 * Copyright (C) 2013-2022 The EmuTOS development team
 *
 * Authors:
 *  RFB    Roger Burrows
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */
#ifndef STANDALONE_CONSOLE
 #include "config.h"
 #include "sysconf.h"
 #include "nls.h"
#else
 /* config.h */
#ifdef __LP64__
 /* OpenTOS (C5): a program in a console window, no screen of its own */
 #define CONF_ATARI_HARDWARE    0
 #define CONF_WITH_TT_SHIFTER   0
#else
 #define CONF_ATARI_HARDWARE    1
 #define CONF_WITH_TT_SHIFTER   1
#endif
#ifdef __LP64__
 #define MAXPATHLEN      1024    /* OpenTOS: PATH_MAX, a name 255 characters */
#else
 #define MAXPATHLEN      256
#endif
 #define BLKDEVNUM       26
 /* sysconf.h */
#ifdef __GEMX__
 /* Gem-X: one rooted name space, / its separator, no drives (plan, D7):
  * DRIVESEP is a byte no path holds, so OpenCon's drive cases never apply */
 #define DRIVESEP       '\001'
 #define PATHSEP        '/'
#else
 #define DRIVESEP       ':'
 #define PATHSEP        '\\'
#endif
 /* nls.h */
 #define _(a) a
 #define N_(a) a
 #define gettext(a) a
#endif

#include "portab.h"


/*
 * system calls
 */
#ifdef __GEMX__
/*
 * Gem-X (X3): NetCon, a Linux program on libtos (GEMDOS, the BIOS and the XBIOS in user space)
 * (libtos's __gemdos, __bios, __xbios), each argument a long of its own
 */
long __gemdos(long, long, long, long, long, long, long);
long __bios(long, long, long, long, long, long);
long __xbios(long, long, long, long, long, long);
#define __CMD_TRAP(n, f, a, b, c, d) \
    ((n) == 1 ? __gemdos((f), (a), (b), (c), (d), 0L, 0L) : \
     (n) == 13 ? __bios((f), (a), (b), (c), (d), 0L) : __xbios((f), (a), (b), (c), (d), 0L))
#define __OT_TRAP6(n, f, a, b, c, d, e) __gemdos((f), (a), (b), (c), (d), (e), 0L)
#endif
#ifdef __LP64__
/*
 * OpenTOS (C5): OpenCon as a 64-bit program, the OpenTOS console
 * (/System/GEM/bin/NetCon on Gem-X).  Each call is its trap (svc
 * #1 GEMDOS, #13 BIOS, #14 XBIOS), the function in x0 and each argument
 * in a register of its own from x1, extended from its own width --
 * a variadic call would leave the upper half of a word's or a LONG's
 * register undefined.
 */
#ifndef __GEMX__
#include "ottrap.h"     /* sdk/include's, the CPU's trap (X0) */
#define __CMD_TRAP(n, f, a, b, c, d)    __OT_TRAP(n, f, a, b, c, d)
#endif
#define _W(x)   ((long)(WORD)(x))
#define _L(x)   ((long)(LONG)(x))
#define _P(x)   ((long)(x))

#define jmp_gemdos_v(a)         __CMD_TRAP(1, a, 0, 0, 0, 0)
#define jmp_gemdos_w(a,b)       __CMD_TRAP(1, a, _W(b), 0, 0, 0)
#define jmp_gemdos_l(a,b)       __CMD_TRAP(1, a, _L(b), 0, 0, 0)
#define jmp_gemdos_p(a,b)       __CMD_TRAP(1, a, _P(b), 0, 0, 0)
#define jmp_gemdos_ww(a,b,c)    __CMD_TRAP(1, a, _W(b), _W(c), 0, 0)
#define jmp_gemdos_pw(a,b,c)    __CMD_TRAP(1, a, _P(b), _W(c), 0, 0)
#define jmp_gemdos_wlp(a,b,c,d) __CMD_TRAP(1, a, _W(b), _L(c), _P(d), 0)
#define jmp_gemdos_wpp(a,b,c,d) __CMD_TRAP(1, a, _W(b), _P(c), _P(d), 0)
#define jmp_gemdos_pww(a,b,c,d) __CMD_TRAP(1, a, _P(b), _W(c), _W(d), 0)
#define jmp_gemdos_wppp(a,b,c,d,e)  __CMD_TRAP(1, a, _W(b), _P(c), _P(d), _P(e))
#define jmp_bios_w(a,b)         __CMD_TRAP(13, a, _W(b), 0, 0, 0)
#define jmp_bios_ww(a,b,c)      __CMD_TRAP(13, a, _W(b), _W(c), 0, 0)
#define jmp_xbios_v(a)          __CMD_TRAP(14, a, 0, 0, 0, 0)
#define jmp_xbios_l(a,b)        __CMD_TRAP(14, a, _P(b), 0, 0, 0)
#define jmp_xbios_llww(a,b,c,d,e)   __CMD_TRAP(14, a, _L(b), _L(c), _W(d), _W(e))
#define jmp_xbios_ww(a,b,c)     __CMD_TRAP(14, a, _W(b), _W(c), 0, 0)
#else
extern LONG jmp_gemdos(WORD, ...);
extern LONG jmp_bios(WORD, ...);
extern LONG jmp_xbios(WORD, ...);

#define jmp_gemdos_v(a)         jmp_gemdos((WORD)(a))
#define jmp_gemdos_w(a,b)       jmp_gemdos((WORD)(a),(WORD)(b))
#define jmp_gemdos_l(a,b)       jmp_gemdos((WORD)(a),(LONG)(b))
#define jmp_gemdos_p(a,b)       jmp_gemdos((WORD)(a),(void*)(b))
#define jmp_gemdos_ww(a,b,c)    jmp_gemdos((WORD)(a),(WORD)(b),(WORD)(c))
#define jmp_gemdos_pw(a,b,c)    jmp_gemdos((WORD)(a),(void *)(b),(WORD)(c))
#define jmp_gemdos_wlp(a,b,c,d) jmp_gemdos((WORD)(a),(WORD)(b),(LONG)(c),(void *)(d))
#define jmp_gemdos_wpp(a,b,c,d) jmp_gemdos((WORD)(a),(WORD)(b),(void *)(c),(void *)(d))
#define jmp_gemdos_pww(a,b,c,d) jmp_gemdos((WORD)(a),(void *)(b),(WORD)(c),(WORD)(d))
#define jmp_gemdos_wppp(a,b,c,d,e)  jmp_gemdos((WORD)(a),(WORD)(b),(void *)(c),(void *)(d),(void *)(e))
#define jmp_bios_w(a,b)         jmp_bios((WORD)(a),(WORD)(b))
#define jmp_bios_ww(a,b,c)      jmp_bios((WORD)(a),(WORD)(b),(WORD)(c))
#define jmp_xbios_v(a)          jmp_xbios((WORD)(a))
#define jmp_xbios_l(a,b)        jmp_xbios((WORD)(a),(LONG)(b))
#define jmp_xbios_llww(a,b,c,d,e)   jmp_xbios((WORD)a,(LONG)b,(LONG)c,(WORD)d,(WORD)e)
#define jmp_xbios_ww(a,b,c)     jmp_xbios((WORD)(a),(WORD)(b),(WORD)(c))
#endif

#define Dsetdrv(a)          jmp_gemdos_w(0x0e,a)
#define Dgetdrv()           jmp_gemdos_v(0x19)
#define Fgetdta()           jmp_gemdos_v(0x2f)
#define Sversion()          jmp_gemdos_v(0x30)
#define Dfree(a,b)          jmp_gemdos_pw(0x36,a,b)
#define Dcreate(a)          jmp_gemdos_p(0x39,a)
#define Ddelete(a)          jmp_gemdos_p(0x3a,a)
#define Dsetpath(a)         jmp_gemdos_p(0x3b,a)
#define Fcreate(a,b)        jmp_gemdos_pw(0x3c,a,b)
#define Fopen(a,b)          jmp_gemdos_pw(0x3d,a,b)
#define Fclose(a)           jmp_gemdos_w(0x3e,a)
#define Fread(a,b,c)        jmp_gemdos_wlp(0x3f,a,b,c)
#define Fwrite(a,b,c)       jmp_gemdos_wlp(0x40,a,b,c)
#define Fdelete(a)          jmp_gemdos_p(0x41,a)
#define Fattrib(a,b,c)      jmp_gemdos_pww(0x43,a,b,c)
#define Fdup(a)             jmp_gemdos_w(0x45,a)
#define Fforce(a,b)         jmp_gemdos_ww(0x46,a,b)
#define Dgetpath(a,b)       jmp_gemdos_pw(0x47,a,b)
#define Malloc(a)           jmp_gemdos_l(0x48,a)
#define Mfree(a)            jmp_gemdos_p(0x49,a)
#define Pexec(a,b,c,d)      jmp_gemdos_wppp(0x4b,a,b,c,d)
#ifdef __LP64__
/* OpenTOS: OpenCon's own search, every name whole (cmdfind.c); a path's
 * folder as long as it is (FreeMiNT's Dgetcwd; every caller's buffer is
 * MAXPATHLEN bytes, the drive's two first) */
#define Fsfirst(a,b)        cli_sfirst(a,b)
#define Fsnext()            cli_snext()
#undef Dgetpath
#define Dgetpath(a,b)       jmp_gemdos_pww(0x13b,a,b,MAXPATHLEN-2)
#else
#define Fsfirst(a,b)        jmp_gemdos_pw(0x4e,a,b)
#define Fsnext()            jmp_gemdos_v(0x4f)
#endif
#define Frename(a,b,c)      jmp_gemdos_wpp(0x56,a,b,c)

#define Bconstat(a)         jmp_bios_w(0x01,a)
#define Bconin(a)           jmp_bios_w(0x02,a)
#define Bconout(a,b)        jmp_bios_ww(0x03,a,b)

#define Getrez()            jmp_xbios_v(0x04)
#define Setscreen(a,b,c,d)  jmp_xbios_llww(0x05,a,b,c,d)
#define Setcolor(a,b)       jmp_xbios_ww(0x07,a,b)
#define Cursconf(a,b)       jmp_xbios_ww(0x15,a,b)
#define Kbrate(a,b)         jmp_xbios_ww(0x23,a,b)
#define Supexec(a)          jmp_xbios_l(0x26,a)


/*
 * program parameters
 */
#define CMDLINELEN      128     /* allow for length char etc */
#define MAXCMDLINE      125     /* the most amount of real data allowed */

#define IOBUFSIZE       16384L  /* buffer size */

#ifdef __LP64__
#define MAX_LINE_SIZE   1024L   /* OpenTOS: a line scrolls sideways in its window */
#else
#define MAX_LINE_SIZE   200L    /* must be greater than the largest screen width */
#endif
#define HISTORY_SIZE    10      /* number of lines of history */
#define MAX_ARGS        30      /* maximum number of args we can parse */

#define LOCAL           static  /* comment out for testing */
#define PRIVATE         static  /* comment out for testing */

/*
 * date/time display format stuff
 */
#define _IDT_COOKIE     0x5f494454      /* '_IDT' */
#define _IDT_MDY        0               /* date format: month-day-year */
#define _IDT_DMY        1               /*              day-month-year */
#define _IDT_YMD        2               /*              year-month-day */
#define _IDT_YDM        3               /*              year-day-month */
#define _IDT_12H        0               /* time format: 12-hour */
#define _IDT_24H        1               /*              24-hour */

#define DEFAULT_DT_SEPARATOR    '/'
#define DEFAULT_DT_FORMAT   ((_IDT_12H<<12) + (_IDT_YMD<<8) + DEFAULT_DT_SEPARATOR)

/*
 * video stuff
 */
#define _VDO_COOKIE     0x5f56444fL     /* '_VDO' */
#define _VDO_ST         0x00000000L     /* ST */
#define _VDO_TT         0x00020000L     /* TT */
#define _VDO_VIDEL      0x00030000L     /* Falcon videl */
#define ST_LOW          0               /* from Getrez() */
#define ST_MEDIUM       1
#define ST_HIGH         2
#define TT_MEDIUM       4
#define TT_HIGH         6
#define TT_LOW          7
#define BLACK           0x0000          /* for Setcolor() */

/*
 *  typedefs
 */
#ifdef __LP64__
/* OpenTOS: OpenCon's own DTA, as Fsfirst's (bdos/bdosdefs.h), with room for
 * any name (cmdfind.c fills it) */
typedef struct {
    char    d_reserved[23];
    char    d_attrib;
    WORD    d_time;
    WORD    d_date;
    LONG    d_length;
    char    d_fname[MAXPATHLEN];
} __attribute__((packed)) DTA;
#else
typedef struct {
    char    d_reserved[21];
    char    d_attrib;
    WORD    d_time;
    WORD    d_date;
    LONG    d_length;
    char    d_fname[14];
} DTA;
#endif

/* Type of function run by execute() */
typedef LONG FUNC(WORD argc,char **argv);

/*
 *  return codes from get_next_arg()
 */
#define ARG_NORMAL      1
#define NO_MORE_ARGS    0
#define QUOTING_ERROR   -1

/*
 *  manifest constants
 */
#define EFILNF          -33
#define EPTHNF          -34
#define ENHNDL          -35
#define EACCDN          -36
#define ENSMEM          -39
#define EDRIVE          -46
#define ENMFIL          -49
                                /* additional opencon-only error codes */
#define USER_BREAK      -100        /* user interrupted long output */
#define NOT_DIRECTORY   -101        /* path points to a file */
#define DISK_FULL       -102
#define CMDLINE_LENGTH  -103
#define DIR_NOT_EMPTY   -104        /* translated from EACCDN for folders */
#define CANT_DELETE     -105        /* translated from EACCDN for files */
#define CHANGE_RES      -125        /* returned by mode command */
#define INVALID_PARAM   -126        /* for builtin commands */
#define WRONG_NUM_ARGS  -127        /* for builtin commands */

#define ESC             0x1b
#define DBLQUOTE        0x22

#define CTL_C           ('C'-0x40)
#define CTL_Q           ('Q'-0x40)
#define CTL_S           ('S'-0x40)

#define blank_line()    escape('l')
#define clear_screen()  escape('E')
#define cursor_left()   escape('D')
#define cursor_right()  escape('C')
#define enable_cursor() escape('e')
#define conin()         Bconin(2)
#define constat()       Bconstat(2)
#define conout(c)       Bconout(2,(unsigned char)(c))

#define LOOKUP_EXIT     (FUNC *)-1L     /* special return values from lookup_builtin() */
#define LOOKUP_ARGS     (FUNC *)-2L

/*
 *  global variables
 */
extern LONG idt_value;
extern UWORD screen_cols, screen_rows;
extern WORD current_res, requested_res;
extern WORD linewrap;
extern WORD nflops_copy;
extern DTA *dta;
extern LONG redir_handle;
extern char user_path[MAXPATHLEN];     /* from PATH command */
extern char *environment;              /* from cmdasm.S, or cmda64.c */

/*
 *  function prototypes
 */
/* cmdmain.c */
int valid_res(WORD res);

/* cmdedit.c */
WORD init_cmdedit(void);
void init_screen(void);
void insert_char(char *line,WORD pos,WORD len,char c);
WORD read_line(char *line);
void save_history(const char *line);

/* cmdexec.c */
LONG exec_program(WORD argc,char **argv,char *redir_name);

#ifdef __LP64__
/* cmdfind.c */
DTA *cli_dta(void);
LONG cli_sfirst(const char *spec,WORD attr);
LONG cli_snext(void);
#endif

/* cmdint.c */
LONG get_path(char *buf,WORD drive);
LONG (*lookup_builtin(WORD argc,char **argv))(WORD,char **);

/* cmdparse.c */
WORD parse_line(char *line,char **argv,char *redir_name);

/* cmdutil.c */
WORD decode_date_time(char *s,UWORD date,UWORD time);
void errmsg(LONG rc);
void escape(char c);
WORD getcookie(LONG cookie,LONG *pvalue);
WORD getword(char *buf);
WORD get_path_component(const char **pp,char *dest);
WORD has_wildcard(const char *name);
void message(const char *msg);
void messagenl(const char *msg);
const char *program_extension(const DTA *dta);
WORD strequal(const char *s1,const char *s2);
char *strlower(char *str);
char *strupper(char *str);

/* cmdasm.S (Gem-X: netcon.c) */
ULONG getwh(void);
WORD getht(void);
