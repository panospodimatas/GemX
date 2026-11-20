/* openurl - GemX's web browser for links (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   /System/GEM/libexec/openurl URL ...
 *
 * Opens the URLs in the web browser the person chose in the Desktop's Settings (its Desktop page, D20):
 * ~/.config/gemx/WEB.INF's "browser = netsurfwpe" (NetsurfWPE, WPE WebKit) or "browser = netsurf" (NetSurf,
 * its own engine); with no choice, NetsurfWPE where it is installed, else NetSurf.  The browser replaces this
 * program (exec), as a GEM client of the session it was started from.  GTK's programs reach it through GIO
 * (/usr/share/applications: gemx-web.desktop, the default for http, https and HTML in mimeapps.list),
 * NAppGUI's through osapp_open_url (gem/nappgui's osapp).  NetSurf is NetSurf.prg, the bare-metal edition's browser over
 * NAppGUI on the AES (apps/netsurf), since 2026-11-17.  Exit 2 if no browser is installed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const struct { const char *name, *path; } browsers[] = {
    { "netsurfwpe", "/System/bin/netsurf-wpe" },
    { "netsurf", "/Applications/NetSurf.gbx/NetSurf.prg" },      /* (NAppGUI's on the AES, apps/netsurf) */
};
#define NB (int)(sizeof(browsers) / sizeof(browsers[0]))

/* WEB.INF's browser: "key = value" lines, # comments */
static int chosen(void)
{
    const char *home = getenv("HOME");
    char path[1024], line[256];
    FILE *f;
    int pick = -1;

    if (!home)
        return -1;
    snprintf(path, sizeof(path), "%s/.config/gemx/WEB.INF", home);
    if (!(f = fopen(path, "r")))
        return -1;
    while (fgets(line, sizeof(line), f)) {
        char *k = line, *v, *e;
        while (*k == ' ' || *k == '\t')
            k++;
        if (*k == '#' || strncmp(k, "browser", 7))
            continue;
        v = strchr(k, '=');
        if (!v)
            continue;
        for (v++; *v == ' ' || *v == '\t'; v++)
            ;
        for (e = v + strlen(v); e > v && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' '); e--)
            ;
        *e = 0;
        for (int i = 0; i < NB; i++)
            if (!strcmp(v, browsers[i].name))
                pick = i;
    }
    fclose(f);
    return pick;
}

int main(int argc, char **argv)
{
    int pick = chosen();
    char **av;

    if (argc < 2) {
        fprintf(stderr, "usage: openurl URL ...\n");
        return 1;
    }
    if (pick < 0 || access(browsers[pick].path, X_OK))
        for (pick = 0; pick < NB && access(browsers[pick].path, X_OK); pick++)
            ;
    if (pick >= NB) {
        fprintf(stderr, "openurl: no web browser is installed\n");
        return 2;
    }
    av = calloc((size_t)argc + 1, sizeof(*av));
    if (!av)
        return 1;
    av[0] = (char *)browsers[pick].path;
    for (int i = 1; i < argc; i++)
        av[i] = argv[i];
    execv(av[0], av);
    perror(av[0]);
    return 1;
}
