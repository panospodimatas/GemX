/* GemX -- GEM.PRG's shell calls: the scrap directory, the shell's
 * buffer, the default shell, programs started, messages to all, and
 * MagiC's appl_control (G5g1, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What every program shares is the server's: the scrap directory
 * (scrp_read, scrp_write), the shell's buffer (shel_get, shel_put), PC
 * GEM's default shell (shel_rdef, shel_wdef) and drive vectors
 * (appl_bvset).  shel_write starts a program beside the others -- the AES
 * is multitasking, so every start is MagiC's "parallel" -- with its
 * command tail, or sends a message to every program (SHW_BROADCAST).
 * appl_control hides, shows and tops a program's windows (wind.c).  What
 * a program can answer for itself (shel_read, shel_find, shel_envrn,
 * scrp_clear) is AES.SLB's.
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <aes.h>
#include "gemsrv.h"

static char scrap[128];                    /* NetBSD edition: ~/.local/share/gemx/clipboard/, until scrp_write (MagiC's C:\CLIPBRD\) */

static void scrap_default(void)
{
    const char *home = getenv("HOME");
    if (scrap[0] || !home || !*home)
        return;
    snprintf(scrap, sizeof(scrap), "%s/.local/share/gemx/clipboard/", home);
    for (char *p = scrap + strlen(home) + 1; *p; p++)  /* made the first time, its parents too (N11b) */
        if (*p == '/') {
            *p = 0;
            mkdir(scrap, 0700);
            *p = '/';
        }
}
static char shelbuf[GEM_DATA];
static uint32_t shellen;
static char defcmd[128], defdir[128];
static int16_t bvdisk, bvhard;

/* a string of the slot's data at off, at most n bytes with its NUL */
static void str_at(const struct gem_slot *s, uint32_t off, char *out, size_t n)
{
    size_t k = 0;
    while (off + k < (uint32_t)s->ndata && off + k < GEM_DATA && k + 1 < n && s->data[off + k]) {
        out[k] = (char)s->data[off + k];
        k++;
    }
    out[k] = 0;
}

/* SHW_BROADCAST: the 16 bytes to every program but the sender */
static void broadcast(int from, const struct gem_slot *s)
{
    int16_t m[8];
    memcpy(m, s->data, sizeof(m));
    for (int k = 1; k < GEM_SLOTS; k++)
        if (k != from && gem_alive(k))
            gem_message(k, m);
}

/* shel_write(doex, isgr, iscr; cmd, tail): data the command, its NUL,
 * then the MS-DOS tail (its length byte first, 128 bytes) -- or MagiC's
 * long one, 0xFF and the line to its NUL (C9b5a) */
static int16_t write_shell(int i, struct gem_slot *s)
{
    int16_t mode = (int16_t)(s->intin[0] & 0xFF);
    switch (mode) {
    case SHW_NOEXEC:                            /* 0: a program -- with us, beside the others */
    case SHW_EXEC:                              /* 1: a GEM program */
    case SHW_EXEC_ACC: {                        /* 3: an accessory: a program too */
        static char cmd[PATH_MAX], tail[GEM_DATA];
        str_at(s, 0, cmd, sizeof(cmd));
        size_t at = strlen(cmd) + 1;
        memset(tail, 0, 128);
        tail[1] = '\r';
        if (at < (size_t)s->ndata)
            memcpy(tail, s->data + at, (size_t)s->ndata - at < sizeof(tail) ? (size_t)s->ndata - at : sizeof(tail));
        tail[sizeof(tail) - 1] = 0;
        static char dir[SHEL_DEFDIR_MAX];       /* C9b5d: SW_DEFDIR's folder, else the program's own */
        dir[0] = 0;
        if ((s->intin[0] & SW_DEFDIR) && s->ndata == GEM_DATA)
            snprintf(dir, sizeof(dir), "%s", s->data + GEM_DATA - SHEL_DEFDIR_MAX);
        gem_start_parent = i;                   /* NetBSD edition: its CH_EXIT this program's (gem.c) */
        int ok = gem_start_in(cmd, tail, dir[0] ? dir : NULL);
        gem_start_parent = 0;
        return ok ? 1 : 0;
    }
    case SHW_SHUTDOWN:                          /* 4: the session ended: GEM.PRG ends every program (D128) */
        gem_quit = s->intin[1] == 2 ? 2 : 1;    /* C9b5d: 2, MultiTOS's complete shutdown -- the machine off after (X11e) */
        return 1;
    case SHW_BROADCAST:                         /* 7 */
        broadcast(i, s);
        return 1;
    case SWM_ENVIRON: {                         /* 8: ENVIRON_CHANGE, the programs started after (G7d) */
        char e[256];
        str_at(s, 0, e, sizeof(e));
        char *eq = strchr(e, '=');
        if (s->intin[1] != ENVIRON_CHANGE || !eq || eq == e)
            return 0;
        *eq = 0;
        return (eq[1] ? setenv(e, eq + 1, 1) : unsetenv(e)) == 0;
    }
    default:
        return 0;                               /* shutdown, resolutions: not here */
    }
}

int shel_call(int i)
{
    struct gem_slot *s = &gs->slot[i];
    switch (s->op) {
    case 16:                                    /* appl_bvset(disks, hard disks) */
        bvdisk = s->intin[0], bvhard = s->intin[1];
        s->intout[0] = 1;
        break;
    case 80:                                    /* scrp_read: the directory back */
        scrap_default();
        memcpy(s->data, scrap, sizeof(scrap));
        s->intout[0] = scrap[0] ? 1 : 0;
        break;
    case 81:                                    /* scrp_write(dir) */
        str_at(s, 0, scrap, sizeof(scrap));
        s->intout[0] = 1;
        break;
    case 121:                                   /* shel_write */
        s->intout[0] = write_shell(i, s);
        break;
    case 122: {                                 /* shel_get(len): the buffer back */
        int32_t n = (uint16_t)s->intin[0];
        if (s->intin[0] == -1) {                /* AES 4: its size */
            s->intout[0] = (int16_t)(GEM_DATA > 32767 ? 32767 : GEM_DATA);
            break;
        }
        if (n > (int32_t)GEM_DATA)
            n = GEM_DATA;
        memset(s->data, 0, (size_t)n);
        memcpy(s->data, shelbuf, (size_t)(n < (int32_t)shellen ? n : (int32_t)shellen));
        s->intout[0] = 1;
        break;
    }
    case 123: {                                 /* shel_put(len; buffer) */
        uint32_t n = (uint32_t)(uint16_t)s->intin[0];
        if (n > (uint32_t)s->ndata)
            n = (uint32_t)s->ndata;
        if (n > sizeof(shelbuf)) {
            s->intout[0] = 0;
            break;
        }
        memcpy(shelbuf, s->data, n);
        shellen = n;
        s->intout[0] = 1;
        break;
    }
    case 126:                                   /* shel_rdef: the command and its directory back */
        memcpy(s->data, defcmd, sizeof(defcmd));
        memcpy(s->data + sizeof(defcmd), defdir, sizeof(defdir));
        s->intout[0] = 1;
        break;
    case 127: {                                 /* shel_wdef(cmd, dir) */
        str_at(s, 0, defcmd, sizeof(defcmd));
        str_at(s, (uint32_t)strlen(defcmd) + 1, defdir, sizeof(defdir));
        s->intout[0] = 1;
        break;
    }
    case 129: {                                 /* appl_control(ap_id, what) (MagiC) */
        int16_t who = s->intin[0] < 0 ? (int16_t)i : s->intin[0];
        s->intout[0] = gem_alive(who) ? wind_app(who, s->intin[1], &s->intout[1]) : 0;
        break;
    }
    default:
        return 0;
    }
    gem_answer(i);
    return 1;
}
