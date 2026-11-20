/* GemX -- AES.SLB's shell calls and the scrap (G5g1, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What a program can answer for itself is answered here: shel_read (its
 * own name, from the end of its environment as MS-DOS keeps it, and its
 * command tail from its basepage), shel_find (a file in the current
 * directory, the program's own, then PATH's), shel_envrn (the
 * environment's string), scrp_clear (the scrap directory's SCRAP.*
 * deleted).  What every program shares is GEM.PRG's (gem/shel.c): the
 * scrap directory, the shell's buffer, the default shell, programs
 * started, appl_control, appl_bvset.
 *
 * Since the NetBSD edition (N6f): paths are the system's ('/' between folders), PATH's
 * folders ':' between them.
 */
#include <basepage.h>
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <stdio.h>
#include <aes.h>
#include "aes_int.h"
#include "gemshm.h"
#include "../sys/gemsys.h"
#include <sys/stat.h>

extern char **environ;

/* the program's own path (gemsys: its basepage's image list) */
static const char *own_path(void)
{
    return gemsys_own_path();
}

short aes_shel_read(char *cmd, char *tail)
{
    if (cmd) {
        strncpy(cmd, own_path(), 127);
        cmd[127] = 0;
    }
    if (tail) {
        if (_base)
            memcpy(tail, _base->p_cmdlin, 128);
        else
            tail[0] = 0, tail[1] = '\r';
    }
    return 1;
}

/* a file's there (not a directory) */
static int is_file(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && !S_ISDIR(st.st_mode);
}

static int try_in(const char *dir, size_t n, const char *name, char *out)
{
    char p[256];
    if (n + strlen(name) + 2 > sizeof(p))
        return 0;
    memcpy(p, dir, n);
    if (n && p[n - 1] != '/')
        p[n++] = '/';
    strcpy(p + n, name);
    if (!is_file(p))
        return 0;
    strcpy(out, p);
    return 1;
}

/* shel_find: buf's name found and its full path written back */
short aes_shel_find(char *buf)
{
    char name[128];
    strncpy(name, buf, sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    if (strchr(name, '/')) {
        if (!is_file(name))
            return 0;
        if (name[0] != '/') {                   /* relative: made whole */
            char cwd[200];
            if (getcwd(cwd, sizeof(cwd)) && try_in(cwd, strlen(cwd), name, buf))
                return 1;
        }
        return 1;
    }
    char cwd[200], own[200];
    if (getcwd(cwd, sizeof(cwd)) && try_in(cwd, strlen(cwd), name, buf))
        return 1;
    aes_own_dir(own, sizeof(own));
    if (own[0] && try_in(own, strlen(own), name, buf))
        return 1;
    const char *path = getenv("PATH");
    while (path && *path) {
        size_t n = strcspn(path, ":");          /* PATH's separator */
        if (n && try_in(path, n, name, buf))
            return 1;
        path += n + (path[n] == ':');
    }
    return 0;
}

/* shel_envrn: *value the text after "NAME=" in the environment, or NULL */
short aes_shel_envrn(char **value, const char *name)
{
    size_t n = strlen(name);
    int eq = n && name[n - 1] == '=';
    *value = NULL;
    for (char **e = environ; e && *e; e++)
        if (!strncmp(*e, name, n) && (eq || (*e)[n] == '=')) {
            *value = *e + n + !eq;
            break;
        }
    return 1;
}

/* C9b5a: the command as long as a GEMDOS path; the tail MS-DOS's (its length
 * byte first, 128 bytes) or MagiC's long one (0xFF, then the line, NUL) */
short aes_shel_write(short doex, short isgr, short iscr, const void *cmd, const char *tail)
{
    short in[3] = { doex, isgr, iscr };
    if ((doex & 0xFF) == SHW_BROADCAST)
        return aes_server(121, in, 3, cmd, 16);
    static char data[GEM_DATA];
    const char *defdir = NULL;
    if (doex & SW_DEFDIR) {                     /* C9b5d: MultiTOS's -- the command and its folder in a SHELW */
        const struct { char *newcmd; long psetlimit, prenice; char *defdir; char *env; } *x = cmd;
        cmd = x ? x->newcmd : NULL;
        defdir = x ? x->defdir : NULL;
    }
    size_t n = cmd ? strnlen(cmd, PATH_MAX - 1) : 0;
    memcpy(data, cmd, n);
    data[n++] = 0;
    size_t t = 128;
    if (tail && (unsigned char)tail[0] == 0xFF) {
        t = 1 + strnlen(tail + 1, GEM_DATA - n - 2) + 1;
        memcpy(data + n, tail, t - 1);
        data[n + t - 1] = 0;
    } else if (tail) {
        memcpy(data + n, tail, 128);
    } else {
        data[n] = 0, data[n + 1] = '\r';
    }
    if (defdir) {                               /* at the data's end, where GEM.PRG looks for it */
        snprintf(data + GEM_DATA - SHEL_DEFDIR_MAX, SHEL_DEFDIR_MAX, "%s", defdir);
        return aes_server(121, in, 3, data, GEM_DATA);
    }
    return aes_server(121, in, 3, data, (int)(n + t));
}

short aes_shel_get(char *buf, short len)
{
    short in[1] = { len };
    if (len == -1)
        return aes_server(122, in, 1, NULL, 0);
    int n = (uint16_t)len > GEM_DATA ? GEM_DATA : (uint16_t)len;
    return aes_server_back(122, in, 1, NULL, 0, NULL, buf, n);
}

short aes_shel_put(const char *buf, short len)
{
    short in[1] = { len };
    int n = (uint16_t)len > GEM_DATA ? GEM_DATA : (uint16_t)len;
    return aes_server(123, in, 1, buf, n);
}

short aes_shel_rdef(char *cmd, char *dir)
{
    char back[256];
    short r = aes_server_back(126, NULL, 0, NULL, 0, NULL, back, sizeof(back));
    if (cmd)
        memcpy(cmd, back, 128);
    if (dir)
        memcpy(dir, back + 128, 128);
    return r;
}

short aes_shel_wdef(const char *cmd, const char *dir)
{
    char data[256];
    size_t n = cmd ? strnlen(cmd, 127) : 0, m = dir ? strnlen(dir, 127) : 0;
    memcpy(data, cmd, n);
    data[n] = 0;
    memcpy(data + n + 1, dir, m);
    data[n + 1 + m] = 0;
    return aes_server(127, NULL, 0, data, (int)(n + m + 2));
}

short aes_scrp_read(char *dir)
{
    return aes_server_back(80, NULL, 0, NULL, 0, NULL, dir, 128);
}

short aes_scrp_write(const char *dir)
{
    return aes_server(81, NULL, 0, dir, dir ? (int)strnlen(dir, 127) + 1 : 1);
}

/* PC GEM's scrp_clear: SCRAP.* in the scrap directory deleted */
short aes_scrp_clear(void)
{
    char dir[128] = "";
    if (!aes_scrp_read(dir) || !dir[0])
        return 0;
    DIR *d = opendir(dir);
    if (!d)
        return 1;
    struct dirent *e;
    char names[16][64];
    int n = 0;
    while ((e = readdir(d)) && n < 16)
        if (e->d_type != DT_DIR && !strncasecmp(e->d_name, "SCRAP.", 6) && strlen(e->d_name) < 64)
            strcpy(names[n++], e->d_name);
    closedir(d);
    size_t l = strlen(dir);
    for (int k = 0; k < n; k++) {
        char p[200];
        if (l + strlen(names[k]) + 2 > sizeof(p))
            continue;
        strcpy(p, dir);
        if (l && p[l - 1] != '/')
            strcat(p, "/");
        strcat(p, names[k]);
        unlink(p);
    }
    return 1;
}

short aes_appl_control(short ap_id, short what, void *out)
{
    short in[2] = { ap_id, what }, o[16];
    short r = aes_server_back(129, in, 2, NULL, 0, o, NULL, 0);
    if (out && what == APC_INFO)
        *(short *)out = o[1];
    return r;
}

short aes_appl_bvset(short disks, short hard)
{
    short in[2] = { disks, hard };
    return aes_server(16, in, 2, NULL, 0);
}
