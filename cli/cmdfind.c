/*
 * cmdfind.c - OpenCon's Fsfirst and Fsnext on OpenTOS: every name whole
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * GEMDOS's DTA has room for 95 bytes of a name, and gives a longer one's
 * 8.3 alias.  So OpenCon reads a folder itself, with FreeMiNT's Dopendir
 * and Dxreaddir, and matches the pattern itself -- '*' any run, '?' any
 * one character, without regard to ASCII case, "*.*" every name -- so
 * that ls, cp, mv, rm, cat and tab completion see each name as it is,
 * up to 255 characters of UTF-8.  The folder's entries are those GEMDOS's
 * Fsfirst would give for the same attributes, "." and ".." among them;
 * dta (cmd.h) is OpenCon's own, filled as Fsfirst fills a DTA.
 *
 * A pattern without wildcards that matches no name as it is spelt (a file
 * named by its 8.3 alias, or in another case outside ASCII) is GEMDOS's
 * own Fsfirst's to find.
 */
#include "cmd.h"
#include "string.h"

#ifdef __LP64__

/* FreeMiNT's XATTR, a 68000's layout (mintbind.h's in the SDK) */
struct xattr {
    UWORD   mode;
    int     index;
    UWORD   dev, rdev, nlink, uid, gid;
    int     size, blksize, nblocks;
    UWORD   mtime, mdate, atime, adate, ctime, cdate;
    UWORD   attr, reserved2;
    int     reserved3[2];
} __attribute__((packed));

/* the kernel's DTA, for the search GEMDOS does itself */
typedef struct {
    char    d_reserved[23];
    char    d_attrib;
    WORD    d_time;
    WORD    d_date;
    LONG    d_length;
    char    d_fname[96];
} __attribute__((packed)) KDTA;

#define Dopendir(n,f)           __CMD_TRAP(1, 0x128, _P(n), _W(f), 0, 0)
#define Dclosedir(h)            __CMD_TRAP(1, 0x12B, _L(h), 0, 0, 0)
#define Dxreaddir(l,h,b,x,r)    __OT_TRAP6(1, 0x142, _W(l), (long)(h), _P(b), _P(x), _P(r))
#define KFsetdta(a)             __CMD_TRAP(1, 0x1A, _P(a), 0, 0, 0)
#define KFsfirst(a,b)           __CMD_TRAP(1, 0x4E, _P(a), _W(b), 0, 0)

static DTA find_dta;
static KDTA kernel_dta;
static long dir_handle = -1;            /* the search under way, or -1 */
static char pattern[MAXPATHLEN];        /* its last name, the pattern */
static WORD want_attr;
static char entry[4 + MAXPATHLEN];      /* Dxreaddir's: the index, the name */

/* OpenCon's DTA, before the first search (cmdmain.c) */
DTA *cli_dta(void)
{
    return &find_dta;
}

static char fold(char c)
{
    return (c >= 'A' && c <= 'Z') ? c + 0x20 : c;
}

/* the length of the UTF-8 character at s (1 for a stray byte) */
static int char_len(const char *s)
{
    unsigned char c = (unsigned char)*s;
    int n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1, i;

    for (i = 1; i < n; i++)
        if (((unsigned char)s[i] & 0xC0) != 0x80)
            return 1;
    return n;
}

static WORD glob(const char *p, const char *n)
{
    while (*p) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for ( ; *n; n += char_len(n))
                if (glob(p, n))
                    return 1;
            return 0;
        }
        if (!*n)
            return 0;
        if (*p == '?') {
            p++;
            n += char_len(n);
            continue;
        }
        if (fold(*p) != fold(*n))
            return 0;
        p++;
        n++;
    }
    return !*n;
}

static WORD name_matches(const char *name)
{
    if (strcmp(pattern,"*.*") == 0)
        return 1;
    return glob(pattern,name);
}

/* GEMDOS's rule: normal files always; hidden, system files and folders
 * only if asked for; the label only if asked for (fsvfs.c's) */
static WORD attr_matches(WORD want,UWORD a)
{
    if (a & 0x08)
        return (want & 0x08) != 0;
    if (want == 0x08)
        return 0;
    return !(a & (0x02|0x04|0x10) & ~want);
}

static void end_search(void)
{
    if (dir_handle >= 0)
        Dclosedir(dir_handle);
    dir_handle = -1;
}

LONG cli_snext(void)
{
    struct xattr xa;
    long xr, rc;

    while (dir_handle >= 0) {
        xr = 0;
        rc = Dxreaddir(sizeof(entry),dir_handle,entry,&xa,&xr);
        if (rc < 0) {
            end_search();
            return ENMFIL;
        }
        if (xr < 0 || !attr_matches(want_attr,xa.attr) || !name_matches(entry+4))
            continue;
        find_dta.d_attrib = (char)xa.attr;
        find_dta.d_time = xa.mtime;
        find_dta.d_date = xa.mdate;
        find_dta.d_length = (ULONG)xa.size;
        strcpy(find_dta.d_fname,entry+4);
        return 0;
    }
    return ENMFIL;
}

LONG cli_sfirst(const char *spec,WORD attr)
{
    char dir[MAXPATHLEN];
    const char *p, *last = spec;
    long h, rc, n;


    end_search();
    for (p = spec; *p; p++)
        if ((*p == PATHSEP) || (*p == '/') || (*p == DRIVESEP))
            last = p + 1;
    n = last - spec;
    if (n >= (long)sizeof(dir) || strlen(last) >= sizeof(pattern))
        return EPTHNF;
    memcpy(dir,spec,n);
    dir[n] = '\0';
    if (!n)
        strcpy(dir,".");
    strcpy(pattern,last);
    if (!pattern[0])
        strcpy(pattern,"*.*");
    want_attr = attr;

    h = Dopendir(dir,0);
    if (h < 0)
        return h == EFILNF ? EPTHNF : h;
    dir_handle = h;
    rc = cli_snext();
    if ((rc == ENMFIL) && !has_wildcard(pattern)) {
        /* by its alias, or a case outside ASCII: GEMDOS's own search */
        KFsetdta(&kernel_dta);
        rc = KFsfirst(spec,attr);
        if (rc == 0) {
            find_dta.d_attrib = kernel_dta.d_attrib;
            find_dta.d_time = kernel_dta.d_time;
            find_dta.d_date = kernel_dta.d_date;
            find_dta.d_length = kernel_dta.d_length;
            strcpy(find_dta.d_fname,kernel_dta.d_fname);
        }
    }
    if (rc == ENMFIL)
        rc = EFILNF;                    /* as Fsfirst says it */
    return rc;
}

#endif
