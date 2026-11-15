/*
 * OpenCon: execute external programs
 *
 * Copyright (C) 2013-2022 The EmuTOS development team
 *
 * Authors:
 *  RFB    Roger Burrows
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */
#include "cmd.h"
#include "string.h"

static UWORD old_stdout;

/*
 *  function prototypes
 */
PRIVATE WORD add_to_path(char *path,const char *name);
PRIVATE WORD build_cmdline(char *cmdline,WORD argc,char **argv);
#ifdef __LP64__
PRIVATE char *argv_env(const char *path,WORD argc,char **argv);
#endif
PRIVATE WORD check_user_path(char *path,const char *name);
PRIVATE WORD find_executable(char *fullname,const char *name);
PRIVATE WORD is_graphical(const char *name);
PRIVATE LONG redirect_stdout(char *redir);
PRIVATE void restore_stdout(char *redir);


LONG exec_program(WORD argc,char **argv,char *redir)
{
char path[MAXPATHLEN];
char cmdline[CMDLINELEN];
char *env = NULL;
LONG rc;

    if (has_wildcard(argv[0]))
        return EPTHNF;

#ifdef __LP64__
    /*
     * OpenTOS: arguments that don't fit the command line, or have blanks in
     * them, go in the environment too, as ARGV= (Atari's convention: the
     * command line's length 127)
     */
    if (build_cmdline(cmdline,argc,argv) < 0)
        cmdline[0] = 127;
#else
    if (build_cmdline(cmdline,argc,argv) < 0)
        return CMDLINE_LENGTH;
#endif

    if (find_executable(path,argv[0]) == 0)
        ;
    else if (check_user_path(path,argv[0]) < 0)
        return EFILNF;

#ifdef __LP64__
    if ((UBYTE)cmdline[0] == 127) {
        env = argv_env(path,argc,argv);
        if (!env)
            return ENSMEM;
    }
#endif

    rc = redirect_stdout(redir);
    if (rc < 0L) {
        if (env)
            Mfree(env);
        return rc;
    }

    if (is_graphical(path))
        (void)Cursconf(0,0);
    rc = Pexec(0,path,cmdline,env);
    (void)Cursconf(1,0);

    restore_stdout(redir);
    if (env)
        Mfree(env);

    return rc;
}

#ifdef __LP64__
/*
 *  OpenCon's environment, then ARGV= and the arguments, each a string:
 *  argv[0] the program's path
 */
PRIVATE char *argv_env(const char *path,WORD argc,char **argv)
{
const char *e;
char *env, *p;
LONG n = 0;
WORD i;

    for (e = environment; e && *e; e += strlen(e) + 1)
        n += strlen(e) + 1;
    n += 6 + strlen(path) + 1;
    for (i = 1; i < argc; i++)
        n += strlen(argv[i]) + 1;
    env = (char *)Malloc(n + 2);
    if (!env)
        return NULL;
    p = env;
    for (e = environment; e && *e; e += strlen(e) + 1) {
        strcpy(p,e);
        p += strlen(e) + 1;
    }
    strcpy(p,"ARGV=");
    p += 6;
    strcpy(p,path);
    p += strlen(path) + 1;
    for (i = 1; i < argc; i++) {
        strcpy(p,argv[i]);
        p += strlen(argv[i]) + 1;
    }
    *p = '\0';
    return env;
}
#endif

/*
 *  add filename to path
 */
PRIVATE WORD add_to_path(char *path,const char *name)
{
char *p;
const char *q;

    for (p = path; *p; p++)
        ;
    if (p - path + 1 + strlen(name) + 1 > MAXPATHLEN)
        return -1;          /* too long a path */
    if (*(p-1) != PATHSEP)
        *p++ = PATHSEP;

    for (q = name; *q; )
        *p++ = *q++;

    *p = '\0';
    return 0;
}

/*
 *  build command line from args
 *
 *  returns -1 iff the line is too long
 */
PRIVATE WORD build_cmdline(char *cmdline,WORD argc,char **argv)
{
char *p, *q;
WORD i, len, blank = 0;

    for (i = 1, argv++, p = cmdline+1, len = 0; (i < argc) && (len <= MAXCMDLINE); i++, argv++) {
        for (q = *argv; *q && (len <= MAXCMDLINE); len++) {
            if (*q == ' ')
                blank = 1;  /* OpenTOS: a word with blanks, ARGV's */
            *p++ = *q++;
        }
        if (i < argc-1) {
            *p++ = ' ';
            len++;
        }
    }
    *p = '\0';

#ifdef __LP64__
    if (blank || len > MAXCMDLINE) {
        cmdline[MAXCMDLINE+1] = '\0';   /* as much as fits, for the tail's readers */
        return -1;
    }
#else
    (void)blank;
    if (len > MAXCMDLINE)
        return -1;
#endif

    cmdline[0] = (char) len;

    return 0;
}

/*
 *  check user_path[] directories for matching filename
 *
 *  if match found, 'path' contains full path, rc = 0
 */
PRIVATE WORD check_user_path(char *path,const char *name)
{
char temp[MAXPATHLEN];
const char *p;

    for (p = user_path; *p; ) {
        if (get_path_component(&p,temp) == 0)
            return -1;
        if (add_to_path(temp,name) < 0)
            continue;
        if (find_executable(path,temp) == 0)
            return 0;
    }

    return -1;
}

#ifdef __GEMX__
/*
 *  Gem-X: a program is a plain file the user may run (Fxattr's mode),
 *  named as given (Linux's programs, command-line tools) or NAME.PRG
 */
struct gxattr {
    UWORD   mode;
    int     index;
    UWORD   dev, rdev, nlink, uid, gid;
    int     size, blksize, nblocks;
    UWORD   mtime, mdate, atime, adate, ctime, cdate;
    UWORD   attr, reserved2;
    int     reserved3[2];
} __attribute__((packed));

PRIVATE WORD runnable(const char *name)
{
    struct gxattr x;

    if (__CMD_TRAP(1, 0x12C, 0L, (long)name, (long)&x, 0L) != 0)    /* Fxattr */
        return 0;
    return ((x.mode & 0xF000) == 0x8000) && (x.mode & 0111);
}

PRIVATE WORD find_executable(char *fullname,const char *name)
{
size_t n = strlen(name);

    if (n + 5 > MAXPATHLEN)
        return -1;
    strcpy(fullname,name);
    if (runnable(fullname))
        return 0;
    strcpy(fullname+n,".prg");
    if (runnable(fullname))
        return 0;
    return -1;
}
#else
/*
 *  find executable, adding extension if necessary
 */
PRIVATE WORD find_executable(char *fullname,const char *name)
{
char *p, *dot;
const char *q;
LONG rc;

    if (strlen(name) + 3 > MAXPATHLEN)
        return -1;

    /*
     *  copy name, adding wildcard if no extension
     */
    for (p = fullname, q = name, dot = NULL; *q; ) {
        switch(*q) {
        case '.':
            dot = p;
            break;
        case PATHSEP:
        case DRIVESEP:
            dot = NULL;
            break;
        }
        *p++ = *q++;
    }
    if (!dot) {
        dot = p;
        *p++ = '.';
        *p++ = '*';
    }
    *p = '\0';

    /*
     *  look for matching executable
     */
    for (rc = Fsfirst(fullname,0x07); rc == 0; rc = Fsnext()) {
        q = program_extension(dta);
        if (q) {
            strcpy(dot+1,q);
            return 0;
        }
    }

    return -1;
}
#endif

/*
 *  test type of executed program
 */
PRIVATE WORD is_graphical(const char *name)
{
const char *p;

    for (p = name; *p; p++)
        ;
    p -= 4;         /* back up to putative period */

    if (p < name)
        return 0;

    if (*p++ != '.')
        return 0;

    if (strequal(p,"app") || strequal(p,"gtp") || strequal(p,"prg"))
        return 1;

    return 0;
}

/*
 *  redirect stdout with Fdup()/Fforce()
 */
PRIVATE LONG redirect_stdout(char *redir)
{
LONG rc;

    redir_handle= -1;

    if (!redir[0])
        return 0L;

    rc = Fcreate(redir,0);
    if (rc < 0L)
        return rc;

    redir_handle = rc;
    old_stdout = Fdup(1);           /* remember current stdout */
    rc = Fforce(1,redir_handle);    /* redirect it */
    if (rc < 0L)
        return rc;

    return 0;
}

PRIVATE void restore_stdout(char *redir)
{
    if (!redir[0])                  /* not redirected ... */
        return;

    Fforce(1,old_stdout);           /* get old stdout back */
    Fclose(old_stdout);             /* release duplicate */
    Fclose(redir_handle);           /*  & original */

    redir[0] = '\0';                /* end redirection */
}
