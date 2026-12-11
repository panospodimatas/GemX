/* system.c - the system's own calls for programs, on GemX: <gemxsys.h> (libtos; X3, from the NetBSD edition's N6f)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The version, the running program's path, name and data folder in
 * GemX's layout (D26); the .INF reader as the bare-metal edition's (its SDK library).
 */
#include <gemxsys.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

const char *ot_version(void)
{
    static char v[32];
    if (!v[0]) {
        char line[32] = "";
        FILE *f = fopen(GEMX_VERSION_FILE, "r");
        if (f) {
            if (!fgets(line, sizeof(line), f))
                line[0] = 0;
            fclose(f);
        }
        line[strcspn(line, "\r\n \t")] = 0;
        snprintf(v, sizeof(v), "%s", line[0] ? line : GEMX_VERSION);
    }
    return v;
}

const char *ot_revision(void)
{
    return GEMX_REVISION;
}

const char *ot_progpath(void)
{
    static char path[1024];
    if (!path[0]) {
        ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
        path[n > 0 ? n : 0] = 0;
    }
    return path;
}

int ot_appname(char *buf, size_t n)
{
    const char *path = ot_progpath(), *s, *e;
    if (!path[0] || !n)
        return -1;
    /* inside a bundle, .../NAME.axf/... (any case): the bundle's NAME */
    for (s = path; (e = strchr(s, '/')); s = e + 1)
        if (e - s > 4 && !strncasecmp(e - 4, ".axf", 4)) {
            snprintf(buf, n, "%.*s", (int)(e - 4 - s), s);
            return 0;
        }
    s = strrchr(path, '/');
    s = s ? s + 1 : path;
    e = strrchr(s, '.');
    if (!e || e == s)
        e = s + strlen(s);
    snprintf(buf, n, "%.*s", (int)(e - s), s);
    return 0;
}

/* a folder and the ones above it */
static void mkdirs(char *p)
{
    for (char *q = p + 1; *q; q++)
        if (*q == '/') {
            *q = 0;
            mkdir(p, 0755);
            *q = '/';
        }
    mkdir(p, 0755);
}

int ot_appdata(char *buf, size_t n)
{
    char name[64];
    struct stat st;
    const char *home = getenv("HOME");
    if (!home || !*home || ot_appname(name, sizeof(name)))
        return -1;
    if (snprintf(buf, n, "%s/.local/share/%s", home, name) >= (int)n)
        return -1;
    mkdirs(buf);
    return !stat(buf, &st) && S_ISDIR(st.st_mode) ? 0 : -1;
}

/* ---- .INF files ------------------------------------------------------------------- */

static int blank(char c)
{
    return c == ' ' || c == '\t';
}

int ot_inf_parse(const char *text, size_t len, ot_inf_fn fn, void *ctx)
{
    const char *s = text, *end = text + len;
    char section[64] = "", *buf = NULL;
    size_t room = 0;
    int line = 0, bad = 0;

    if (len >= 3 && !memcmp(s, "\xef\xbb\xbf", 3))
        s += 3;
    while (s < end)
    {
        const char *e = memchr(s, '\n', (size_t)(end - s)), *next;

        next = e ? e + 1 : end;
        if (!e)
            e = end;
        line++;
        while (s < e && blank(*s))
            s++;
        while (e > s && (e[-1] == '\r' || blank(e[-1])))
            e--;
        if (s == e || *s == '#' || *s == ';')
        {
            s = next;
            continue;
        }
        if (*s == '[')
        {
            const char *c = memchr(s, ']', (size_t)(e - s));
            size_t n = (size_t)((c ? c : e) - (s + 1));

            if (n >= sizeof(section))
                n = sizeof(section) - 1;
            memcpy(section, s + 1, n);
            section[n] = 0;
            int r = fn(ctx, section, NULL, NULL, line);
            if (r)
            {
                free(buf);
                return r;
            }
            s = next;
            continue;
        }
        const char *eq = memchr(s, '=', (size_t)(e - s)), *ke, *v;
        if (!eq)
        {
            if (!bad)
                bad = line;
            s = next;
            continue;
        }
        ke = eq;
        v = eq + 1;
        while (ke > s && blank(ke[-1]))
            ke--;
        while (v < e && blank(*v))
            v++;
        if (e - v >= 2 && *v == '"' && e[-1] == '"')
        {
            v++;
            e--;
        }
        size_t kl = (size_t)(ke - s), vl = (size_t)(e - v);
        if (kl + vl + 2 > room)
        {
            char *nb = realloc(buf, kl + vl + 2);

            if (!nb)
                break;
            buf = nb;
            room = kl + vl + 2;
        }
        memcpy(buf, s, kl);
        buf[kl] = 0;
        memcpy(buf + kl + 1, v, vl);
        buf[kl + 1 + vl] = 0;
        int r = fn(ctx, section, buf, buf + kl + 1, line);
        if (r)
        {
            free(buf);
            return r;
        }
        s = next;
    }
    free(buf);
    return bad ? -bad : 0;
}

int ot_inf_load(const char *path, ot_inf_fn fn, void *ctx)
{
    FILE *f = fopen(path, "rb");
    char *text;
    size_t len;
    int r;

    if (!f)
        return -1;
    text = malloc(65536);
    if (!text)
    {
        fclose(f);
        return -1;
    }
    len = fread(text, 1, 65536, f);
    fclose(f);
    r = ot_inf_parse(text, len, fn, ctx);
    free(text);
    return r;
}
