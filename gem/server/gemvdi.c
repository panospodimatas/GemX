/* GemX -- GEMVDI.PRG: the VDI's shared state while GEM runs (N6e;
 * the bare-metal edition's G4f, design.md D41).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEMVDI [/A:file] [/M:WxH] [/S:name,WxH] [GEM.PRG's arguments]
 *     reads ASSIGN.SYS -- /System/GEM/share/vdi/ASSIGN.SYS, or /A's -- and
 *     puts what it says in the shared memory "GEMVDI", where every
 *     program's libvdi finds it; then starts GEM.PRG (/System/GEM/libexec)
 *     with the arguments left and waits for it, the state going with it.
 *     Its drivers (an .SLB's name: META.SLB) are libraries in ASSIGN.SYS's
 *     folder (libmeta.so, libtos's Slbopen).
 *     /S: the screen is not the display but the named shared memory, W x H
 *     pixels of XRGB, a row after a row: a remote desktop's (N9).
 *     /M: the screen's size where ASSIGN.SYS names none.
 *
 * NetBSD edition: the display's size is GEM.PRG's (N6b); ASSIGN.SYS's MODE (or
 * /M) is the size of a screen shown nowhere (GEM_MODE).  Without GEMVDI
 * the VDI has the same table built in (vdi.c), so GEM.PRG runs without it.
 *
 * ASSIGN.SYS, a line each, ';' starting a comment:
 *   PATH = /System/Fonts/        vst_load_fonts' folders, ';' between
 *   MODE = 1280x720                      the size of a screen shown nowhere
 *   01 SCREEN                            a device's id and its driver:
 *   31 META.SLB                          SCREEN and PRINTER the VDI's own
 */
#include <ctype.h>
#include <limits.h>
#include <osbind.h>
#include <mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <threads.h>
#include <errno.h>
#include <spawn.h>
#include <sys/wait.h>
#include "gemvdi.h"
#include "../lib/sys/gemsys.h"

static struct gemvdi_state *st;

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1]))
        *--e = 0;
    return s;
}

/* ASSIGN.SYS into st; -1 if it cannot be read. */
static int read_assign(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f)
        return -1;
    char line[300];
    while (fgets(line, sizeof(line), f)) {
        /* a comment: ';' at the line's start or after a blank (PATH's
         * own ';'s separate directories) */
        for (char *p = line; (p = strchr(p, ';')); p++)
            if (p == line || isspace((unsigned char)p[-1])) {
                *p = 0;
                break;
            }
        char *s = trim(line);
        if (!*s)
            continue;
        if (!strncasecmp(s, "PATH", 4) && strchr(s, '=')) {
            snprintf(st->font_path, sizeof(st->font_path), "%s", trim(strchr(s, '=') + 1));
        } else if (!strncasecmp(s, "MODE", 4) && strchr(s, '=')) {
            unsigned w = 0, h = 0;
            if (sscanf(trim(strchr(s, '=') + 1), "%ux%u", &w, &h) == 2)
                st->width = w, st->height = h;
        } else if (isdigit((unsigned char)*s) && st->ndrivers < GEMVDI_DRIVERS) {
            char *e;
            long id = strtol(s, &e, 10);
            char *name = trim(e);
            if (id > 0 && id < 100 && *name) {
                st->driver[st->ndrivers].id = (int16_t)id;
                snprintf(st->driver[st->ndrivers].name, sizeof(st->driver[0].name), "%.13s", name);
                for (char *q = st->driver[st->ndrivers].name; *q; q++)
                    *q = (char)toupper((unsigned char)*q);
                st->ndrivers++;
            }
        }
    }
    fclose(f);
    return 0;
}

static int unload(void)
{
    printf("GEMVDI: not resident\n");
    return 1;
}

#define ASSIGN_SYS  "/System/GEM/share/vdi/ASSIGN.SYS"   /* NetBSD edition (N6e) */
#define GEM_PRG     "/System/GEM/libexec/GEM.PRG"

int main(int argc, char **argv)
{
    const char *assign = NULL, *screen = NULL;
    unsigned dflt_w = 0, dflt_h = 0;        /* /M: */
    char *gargv[64];                        /* GEM.PRG's: its path, the arguments left */
    int gargc = 0;
    gargv[gargc++] = GEM_PRG;
    for (int i = 1; i < argc; i++) {
        if (!strcasecmp(argv[i], "/U"))
            return unload();
        if (!strncasecmp(argv[i], "/A:", 3))
            assign = argv[i] + 3;
        else if (!strncasecmp(argv[i], "/M:", 3))
            sscanf(argv[i] + 3, "%ux%u", &dflt_w, &dflt_h);
        else if (!strncasecmp(argv[i], "/S:", 3))
            screen = argv[i] + 3;
        else if (gargc < 63)
            gargv[gargc++] = argv[i];
    }
    gargv[gargc] = NULL;
    gemsys_shm_remove(GEMVDI_SHM);          /* one left by a GEMVDI that was killed */
    st = gemsys_shm_create(GEMVDI_SHM, sizeof(*st));
    if (!st) {
        printf("GEMVDI: its state not made\n");
        return 1;
    }
    memset(st, 0, sizeof(*st));
    memcpy(st->magic, GEMVDI_MAGIC, sizeof(st->magic));
    st->size = sizeof(*st);
    /* ASSIGN.SYS's folder: the drivers' (META.SLB: libmeta.so) */
    const char *as = assign ? assign : ASSIGN_SYS;
    snprintf(st->driver_dir, sizeof(st->driver_dir), "%s", as);
    char *slash = strrchr(st->driver_dir, '/');
    if (slash)
        slash[1] = 0;
    else
        st->driver_dir[0] = 0;
    if (read_assign(as)) {
        printf("GEMVDI: no %s\n", as);
        gemsys_shm_close(st);
        gemsys_shm_remove(GEMVDI_SHM);
        return 1;
    }
    if (!st->width && !st->height && dflt_w >= 64 && dflt_h >= 64)
        st->width = dflt_w, st->height = dflt_h;      /* /M: ASSIGN.SYS had none */
    if (screen) {                           /* a memory screen: "name,WxH" (a remote desktop's, N9) */
        const char *comma = strchr(screen, ',');
        unsigned w = 0, h = 0;
        size_t n = comma ? (size_t)(comma - screen) : 0;
        if (!comma || n == 0 || n >= sizeof(st->screen) || sscanf(comma + 1, "%ux%u", &w, &h) != 2 ||
            w < 64 || h < 64) {
            printf("GEMVDI: /S:name,WxH\n");
            gemsys_shm_close(st);
            gemsys_shm_remove(GEMVDI_SHM);
            return 1;
        }
        memcpy(st->screen, screen, n);
        st->screen[n] = 0;
        st->width = w;
        st->height = h;
    }
    /* NetBSD edition: the screen is the display's size (GEM.PRG's); a MODE is a screen shown nowhere's,
     * GEM_MODE's */
    if (st->width && st->height && !getenv("GEM_MODE")) {
        char m[32];
        snprintf(m, sizeof(m), "%ux%u", st->width, st->height);
        setenv("GEM_MODE", m, 1);
    }
    printf("GEMVDI: %u drivers, fonts %s; GEM.PRG\n", st->ndrivers, st->font_path[0] ? st->font_path : "(the VDI's)");
    fflush(stdout);
    pid_t pid;
    extern char **environ;
    int code = 1;
    if (posix_spawn(&pid, GEM_PRG, NULL, NULL, gargv, environ) == 0) {
        int status = 0;
        while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
            ;
        code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
        printf("GEMVDI: GEM.PRG ended (%d)\n", code);
    } else
        printf("GEMVDI: no %s\n", GEM_PRG);
    gemsys_shm_close(st);
    gemsys_shm_remove(GEMVDI_SHM);
    return code;
}
