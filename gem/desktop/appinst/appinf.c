/* GemX (the NetBSD edition's) -- a bundle's NAME.INF read (first written for the bare-metal edition, its C12): what appinst and the Desktop
 * share.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NAME.INF is an .INF file, read by the system's one reader (<gemxsys.h>'s
 * ot_inf_parse: UTF-8, "key = value" lines, '#' or ';' comments).  Keys
 * (case not counted): id, name, name.LL (the name in language LL: name.el,
 * name.de ...), version, icon, types, kind, min_os.  Other keys are left for
 * later versions and skipped.
 */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <gemxsys.h>
#include "appinst.h"

static void put(char *dst, size_t n, const char *s)
{
    snprintf(dst, n, "%s", s);
}

struct inf_ctx {
    struct ai_inf *inf;
    const char *lang;
    int named, bad;
};

static int entry(void *c, const char *section, const char *k, const char *v, int line)
{
    struct inf_ctx *x = c;
    struct ai_inf *inf = x->inf;

    (void)section;
    if (!k)
        return 0;                       /* NAME.INF has no sections */
    if (!strcasecmp(k, "id"))
        put(inf->id, sizeof(inf->id), v);
    else if (!strcasecmp(k, "name")) {
        if (!x->named)
            put(inf->name, sizeof(inf->name), v);
    } else if (!strncasecmp(k, "name.", 5) && k[5]) {
        if (x->lang && !strcasecmp(k + 5, x->lang)) {
            put(inf->name, sizeof(inf->name), v);
            x->named = 1;
        }
    } else if (!strcasecmp(k, "version"))
        put(inf->version, sizeof(inf->version), v);
    else if (!strcasecmp(k, "icon"))
        put(inf->icon, sizeof(inf->icon), v);
    else if (!strcasecmp(k, "types"))
        put(inf->types, sizeof(inf->types), v);
    else if (!strcasecmp(k, "kind")) {
        put(inf->kind, sizeof(inf->kind), v);
        if (strcasecmp(inf->kind, "gem") && strcasecmp(inf->kind, "console") && strcasecmp(inf->kind, "accessory")
            && !x->bad)
            x->bad = line;
    } else if (!strcasecmp(k, "min_os"))
        put(inf->min_os, sizeof(inf->min_os), v);
    return 0;
}

/* its entries into inf: 0, or the first line that is not one (or whose kind is none of NAME.INF's) */
int ai_inf_parse(const char *text, size_t len, const char *lang, struct ai_inf *inf)
{
    struct inf_ctx x = { inf, lang, 0, 0 };
    int r = ot_inf_parse(text, len, entry, &x);

    if (r < 0 && (!x.bad || -r < x.bad))
        x.bad = -r;
    return x.bad;
}

/* folder dir's file named stem + ext, the name and its type in any case ("Console.inf", "NOTEPAD.INF"):
 * its path into out (n bytes); 0 found, -1 not */
int ai_find(const char *dir, const char *stem, const char *ext, char *out, size_t n)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    size_t sl = strlen(stem), el = strlen(ext);
    int found = 0;
    while (d && !found && (e = readdir(d)))
        if (strlen(e->d_name) == sl + el && !strncasecmp(e->d_name, stem, sl) &&
            !strcasecmp(e->d_name + sl, ext)) {
            snprintf(out, n, "%s/%s", dir, e->d_name);
            found = 1;
        }
    if (d)
        closedir(d);
    return found ? 0 : -1;
}

int ai_inf_read(const char *bundle, const char *lang, struct ai_inf *inf)
{
    char stem[NAME_MAX + 1];
    ai_bundle_stem(bundle, stem, sizeof(stem));
    return ai_inf_load(bundle, stem, lang, inf);
}

int ai_inf_load(const char *dir, const char *stem, const char *lang, struct ai_inf *inf)
{
    char path[PATH_MAX + 16];
    memset(inf, 0, sizeof(*inf));
    snprintf(inf->name, sizeof(inf->name), "%s", stem);
    if (ai_find(dir, stem, ".INF", path, sizeof(path)))     /* NAME.INF, Console.inf: the name in any case */
        return -1;
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    static char text[8192];
    size_t len = fread(text, 1, sizeof(text), f);
    fclose(f);
    return ai_inf_parse(text, len, lang, inf);
}

/* "1.2.10" against "1.10": each number in turn */
int ai_version_cmp(const char *a, const char *b)
{
    while (*a || *b) {
        char *ea, *eb;
        unsigned long x = strtoul(a, &ea, 10), y = strtoul(b, &eb, 10);
        if (x != y)
            return x < y ? -1 : 1;
        a = *ea == '.' ? ea + 1 : ea + strlen(ea);  /* anything else after a number ends it */
        b = *eb == '.' ? eb + 1 : eb + strlen(eb);
    }
    return 0;
}

const char *ai_os_version(void)
{
    return ot_version();
}
