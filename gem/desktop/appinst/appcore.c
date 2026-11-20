/* GemX (the NetBSD edition's) -- installing applications in /Applications: what APPINST (appinst.c) and the Desktop share
 * (appinst.h says what an application is).  First written for the bare-metal edition (its C12); the NetBSD edition's paths (N9b).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A bundle is a folder NAME.gbx (the type in any case) holding NAME.PRG; NAME may be long, in mixed case,
 * with spaces ("My big application.gbx/My big application.prg"), short of NAME_MAX by ".NEW.gbx" (the
 * swap's).  There are no packages (the user, 2026-11-13: .OTZ dropped): an application arrives as a bundle,
 * a folder or a program -- from a stick, or unpacked from an ordinary archive.
 *
 * Since the NetBSD edition: /Applications is the Data volume's (admind installs into it); the bundle's program is made
 * executable, as a NetBSD program must be; a NetBSD executable (ELF) is a program whatever its name; the
 * Trash is the Desktop's, ~/.local/share/Trash; an application's data is ~/.local/share/NAME.
 */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "appinst.h"

#define PBUF    (PATH_MAX + 16)


static const char *const prog_types[] = { ".PRG", ".TOS", ".TTP", ".APP", ".GTP" };

/* ---- names and paths ---------------------------------------------------------------------- */

static int ends_with(const char *s, const char *tail)
{
    size_t a = strlen(s), b = strlen(tail);
    return a >= b && !strcasecmp(s + a - b, tail);
}

int ai_is_program(const char *src)
{
    for (size_t k = 0; k < sizeof(prog_types) / sizeof(prog_types[0]); k++)
        if (ends_with(src, prog_types[k]))
            return 1;
    struct stat st;                         /* a NetBSD program, whatever its name */
    char magic[4] = { 0 };
    FILE *f;
    if (stat(src, &st) || !S_ISREG(st.st_mode) || access(src, X_OK) || !(f = fopen(src, "rb")))
        return 0;
    size_t n = fread(magic, 1, 4, f);
    fclose(f);
    return n == 4 && !memcmp(magic, "\x7f" "ELF", 4);
}

static void join(char *out, size_t n, const char *a, const char *b)
{
    size_t la = strlen(a);
    snprintf(out, n, "%s%s%s", a, la && a[la - 1] == '/' ? "" : "/", b);
}

/* path's last name (a folder's trailing '/' left out) into out */
static void last_name(char *out, size_t n, const char *path)
{
    size_t end = strlen(path);
    while (end > 0 && (path[end - 1] == '\\' || path[end - 1] == '/'))
        end--;
    size_t start = end;
    while (start > 0 && path[start - 1] != '\\' && path[start - 1] != '/' && path[start - 1] != ':')
        start--;
    size_t len = end - start < n - 1 ? end - start : n - 1;
    memcpy(out, path + start, len);
    out[len] = 0;
}

/* a name without its type */
static void stem(char *name)
{
    char *dot = strrchr(name, '.');
    if (dot && dot != name)
        *dot = 0;
}

/* name ends with .gbx (any case), and has more before it */
static int gbx_name(const char *name)
{
    size_t l = strlen(name);
    return l > 4 && !strcasecmp(name + l - 4, AI_TYPE);
}

/* the bundle's folder name for NAME st into out: NAME.GBX for a name in capitals (an 8.3 one from TOS),
 * else NAME.gbx */
static void bundle_name(char *out, size_t n, const char *st)
{
    int upper = 1;
    for (const char *c = st; *c; c++)
        if (*c >= 'a' && *c <= 'z')
            upper = 0;
    snprintf(out, n, "%s%s", st, upper ? ".GBX" : AI_TYPE);
}

void ai_bundle_stem(const char *bundle, char *stem, size_t n)
{
    last_name(stem, n, bundle);
    if (gbx_name(stem))
        stem[strlen(stem) - 4] = 0;
}

/* what an application's NAME may be */
static int good_name(const char *name)
{
    if (!name[0] || !strcmp(name, ".") || !strcmp(name, ".."))
        return 0;
    if (strlen(name) > NAME_MAX - 8)                /* room for ".NEW.gbx" */
        return 0;
    for (const char *s = name; *s; s++)
        if (strchr("\\/:*?\"<>|", *s))
            return 0;
    return 1;
}

static int is_dir(const char *p)
{
    DIR *d = opendir(p);
    if (d)
        closedir(d);
    return d != NULL;
}

static int exists(const char *p)
{
    return is_dir(p) || !access(p, F_OK);
}

/* path's last name as its folder holds it (its case on the disk, not as typed) into out */
static void stored_name(char *out, size_t n, const char *path)
{
    char dir[PBUF];
    last_name(out, n, path);
    size_t end = strlen(path);
    while (end > 0 && (path[end - 1] == '\\' || path[end - 1] == '/'))
        end--;
    while (end > 0 && path[end - 1] != '\\' && path[end - 1] != '/' && path[end - 1] != ':')
        end--;
    if (end >= sizeof(dir))
        return;
    memcpy(dir, path, end);
    dir[end] = 0;
    if (!end)
        strcpy(dir, ".");
    DIR *d = opendir(dir);
    struct dirent *e;
    while (d && (e = readdir(d)))
        if (!strcasecmp(e->d_name, out)) {
            snprintf(out, n, "%s", e->d_name);
            break;
        }
    if (d)
        closedir(d);
}

/* folder dir holds NAME.<a program's type> at its top: its path into prg (n bytes), if prg */
static int find_main(const char *dir, const char *name, char *prg, size_t pn)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    size_t n = strlen(name);
    int found = 0;
    while (d && !found && (e = readdir(d)))
        if (!strncasecmp(e->d_name, name, n) && e->d_name[n] == '.' && ai_is_program(e->d_name)
            && !strchr(e->d_name + n + 1, '.')) {
            char p[PBUF];
            join(p, sizeof(p), dir, e->d_name);
            if ((found = !is_dir(p)) && prg)
                snprintf(prg, pn, "%s", p);
        }
    if (d)
        closedir(d);
    return found;
}

static int has_main(const char *dir, const char *name)
{
    return find_main(dir, name, NULL, 0);
}

int ai_is_bundle(const char *path, char *prg, size_t n)
{
    char nm[NAME_MAX + 1];
    last_name(nm, sizeof(nm), path);
    if (!gbx_name(nm) || !is_dir(path))
        return 0;
    nm[strlen(nm) - 4] = 0;
    return find_main(path, nm, prg, n);
}

/* ---- copying and deleting ----------------------------------------------------------------- */

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    static char buf[16384];
    size_t n;
    int bad = !in || !out;
    while (!bad && (n = fread(buf, 1, sizeof(buf), in)) > 0)
        bad = fwrite(buf, 1, n, out) != n;
    if (in)
        fclose(in);
    if (out && fclose(out))
        bad = 1;
    struct stat st;                                 /* its mode kept -- a program's x bits */
    if (!bad && !stat(from, &st))
        chmod(to, st.st_mode & 07777);
    return bad ? -1 : 0;
}

/* what folder from holds, into the folder to (there already) */
static int copy_into(const char *from, const char *to)
{
    DIR *d = opendir(from);
    struct dirent *e;
    int bad = !d;
    while (!bad && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        char a[PBUF], b[PBUF];
        join(a, sizeof(a), from, e->d_name);
        join(b, sizeof(b), to, e->d_name);
        if (is_dir(a))
            bad = (mkdir(b, 0777) && !is_dir(b)) || copy_into(a, b);
        else
            bad = copy_file(a, b) != 0;
    }
    if (d)
        closedir(d);
    return bad ? -1 : 0;
}

/* a file or a folder and all it holds, deleted: its names read first, then
 * each deleted (a deletion disturbs a search, as the Desktop knows) */
static int remove_tree(const char *path)
{
    if (!is_dir(path))
        return remove(path) ? -1 : 0;
    DIR *d = opendir(path);
    struct dirent *e;
    int bad = !d, n = 0, cap = 0;
    char **names = NULL;
    while (!bad && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (n == cap) {
            cap = cap ? 2 * cap : 16;
            char **more = realloc(names, (size_t)cap * sizeof(*names));
            if (!more) {
                bad = 1;
                break;
            }
            names = more;
        }
        size_t len = strlen(path) + strlen(e->d_name) + 2;
        if (!(names[n] = malloc(len))) {
            bad = 1;
            break;
        }
        join(names[n], len, path, e->d_name);
        n++;
    }
    if (d)
        closedir(d);
    for (int k = 0; k < n; k++) {
        if (!bad)
            bad = remove_tree(names[k]) != 0;
        free(names[k]);
    }
    free(names);
    return bad || rmdir(path) ? -1 : 0;
}

/* ---- installing -------------------------------------------------------------------------------- */

static char detail[PBUF + 32];

const char *ai_detail(void)
{
    return detail;
}

/* what src would install as: its NAME (the bundle's, without .gbx) into stem; AI_OK or why not */
static int check_stem(const char *src, char *out, size_t n)
{
    if (!exists(src))
        return AI_E_NOSRC;
    if (is_dir(src)) {
        stored_name(out, n, src);
        if (gbx_name(out))
            out[strlen(out) - 4] = 0;
        if (!good_name(out))
            return AI_E_NAME;
        return has_main(src, out) ? AI_OK : AI_E_SHAPE;
    }
    if (ai_is_program(src)) {
        stored_name(out, n, src);
        stem(out);
        return good_name(out) ? AI_OK : AI_E_NAME;
    }
    return AI_E_KIND;
}

int ai_check(const char *src, char *name, size_t n)
{
    char st[NAME_MAX + 1];
    int rc = check_stem(src, st, sizeof(st));
    if (rc == AI_OK)
        bundle_name(name, n, st);
    return rc;
}

/* src's contents into the empty folder tmp, as its kind says */
static int fill(const char *src, const char *tmp)
{
    if (is_dir(src))
        return copy_into(src, tmp) ? AI_E_WRITE : AI_OK;
    char file[NAME_MAX + 1], to[PBUF];
    stored_name(file, sizeof(file), src);
    join(to, sizeof(to), tmp, file);
    return copy_file(src, to) ? AI_E_WRITE : AI_OK;
}

/* the bundle put together in tmp, NAME st, checked: its signature, then its NAME.INF */
static int check_bundle(const char *tmp, const char *st, int flags)
{
    int rc = ai_verify(tmp, detail, sizeof(detail));
    if ((rc == AI_UNSIGNED || rc == AI_UNTRUSTED) && (flags & AI_UNSIGNED_OK))
        rc = AI_OK;
    if (rc != AI_OK)
        return rc;
    struct ai_inf inf;
    int line = ai_inf_load(tmp, st, NULL, &inf);
    if (line > 0) {
        snprintf(detail, sizeof(detail), "%s.INF, line %d", st, line);
        return AI_E_INF;
    }
    if (inf.min_os[0] && ai_version_cmp(inf.min_os, ai_os_version()) > 0) {
        snprintf(detail, sizeof(detail), "%s", inf.min_os);
        return AI_E_OS;
    }
    return AI_OK;
}

/* /Applications holds NAME st's bundle (st.gbx, the name and its type in any case): its path into out */
static int installed(const char *st, char *out, size_t n)
{
    DIR *d = opendir(AI_APPS);
    struct dirent *e;
    size_t l = strlen(st);
    int found = 0;
    while (d && !found && (e = readdir(d)))
        if (strlen(e->d_name) == l + 4 && !strncasecmp(e->d_name, st, l) && gbx_name(e->d_name)) {
            join(out, n, AI_APPS, e->d_name);
            found = is_dir(out);
        }
    if (d)
        closedir(d);
    return found;
}

static int ai_install_do(const char *src, int flags, char *name, size_t n)
{
    char st[NAME_MAX + 1];
    detail[0] = 0;
    int rc = check_stem(src, st, sizeof(st));
    if (rc != AI_OK)
        return rc;
    char bn[NAME_MAX + 1];
    bundle_name(bn, sizeof(bn), st);
    snprintf(name, n, "%s", bn);
    char dest[PBUF], tmp[PBUF], old[PBUF], full[PBUF];
    snprintf(dest, sizeof(dest), "%s/%s", AI_APPS, bn);
    snprintf(tmp, sizeof(tmp), "%s/%s.NEW%s", AI_APPS, st, AI_TYPE);
    snprintf(old, sizeof(old), "%s/%s.OLD%s", AI_APPS, st, AI_TYPE);
    if (installed(st, dest, sizeof(dest)))          /* the one there already, in whatever case it has */
        snprintf(name, n, "%s", strrchr(dest, '/') + 1);
    if (!realpath(src, full))
        snprintf(full, sizeof(full), "%s", src);
    size_t fl = strlen(full);
    while (fl > 1 && full[fl - 1] == '/')
        full[--fl] = 0;
    if (!strcasecmp(full, dest) || (!strncasecmp(dest, full, fl) && dest[fl] == '/'))
        return AI_E_SAME;                           /* itself, or a folder /Applications is in */
    int there = is_dir(dest);
    if (there && !(flags & AI_REPLACE))
        return AI_EXISTS;
    if (mkdir(AI_APPS, 0777) && !is_dir(AI_APPS))
        return AI_E_WRITE;
    if (exists(tmp) && remove_tree(tmp))
        return AI_E_WRITE;
    if (mkdir(tmp, 0777))
        return AI_E_WRITE;
    rc = fill(src, tmp);
    if (rc == AI_OK)
        rc = check_bundle(tmp, st, flags);
    if (rc == AI_OK) {                              /* its program runs, whatever its mode was */
        char prg[PBUF];
        if (find_main(tmp, st, prg, sizeof(prg)))
            chmod(prg, 0755);
    }
    if (rc != AI_OK) {
        remove_tree(tmp);
        return rc;
    }
    if (there) {
        if (exists(old) && remove_tree(old)) {
            remove_tree(tmp);
            return AI_E_WRITE;
        }
        if (rename(dest, old)) {
            remove_tree(tmp);
            return AI_E_WRITE;
        }
    }
    if (rename(tmp, dest)) {
        if (there)
            rename(old, dest);
        remove_tree(tmp);
        return AI_E_WRITE;
    }
    if (there)
        remove_tree(old);                           /* the old one gone; a failure here leaves NAME.OLD.gbx */
    return AI_OK;
}

/* path into the user's Trash (HOME's Trash folder), "name (2)" beside one there, as the Desktop's */
static int to_trash(const char *path)
{
    char trash[PBUF], to[PBUF];
    const char *home = getenv("HOME");
    join(trash, sizeof(trash), home && home[0] ? home : "/", ".local/share/Trash/files");   /* XDG's, the Desktop's */
    size_t hl = strlen(home && home[0] ? home : "/");
    for (char *p = trash + hl + 1; *p; p++)                /* N11b: its parents made too (.local/share/Trash) */
        if (*p == '/') {
            *p = 0;
            mkdir(trash, 0700);
            *p = '/';
        }
    if (mkdir(trash, 0700) && !is_dir(trash))
        return AI_E_WRITE;
    char real[NAME_MAX + 1];
    stored_name(real, sizeof(real), path);                  /* the folder's own name, not as typed */
    join(to, sizeof(to), trash, real);
    for (int k = 2; k < 1000 && exists(to); k++) {
        char nm[NAME_MAX + 1];
        snprintf(nm, sizeof(nm), "%.*s (%d)", NAME_MAX - 8, real, k);
        join(to, sizeof(to), trash, nm);
    }
    if (!rename(path, to))
        return AI_OK;
    /* the drive moves some folders only by copying (as the Desktop finds) */
    if (mkdir(to, 0777) || copy_into(path, to) || remove_tree(path))
        return AI_E_WRITE;
    return AI_OK;
}

static int ai_remove_do(const char *name, int data)
{
    char st[NAME_MAX + 1], dest[PBUF];
    snprintf(st, sizeof(st), "%s", name);
    if (gbx_name(st))
        st[strlen(st) - 4] = 0;
    if (!good_name(st))
        return AI_E_NAME;
    if (!installed(st, dest, sizeof(dest))) {
        join(dest, sizeof(dest), AI_APPS, st);              /* one installed before C12: /Applications/NAME */
        if (!is_dir(dest))
            return AI_E_NOTINST;
    }
    int rc = to_trash(dest);
    if (rc == AI_OK && data) {
        char ad[PBUF], base[PBUF];
        const char *home = getenv("HOME");
        join(base, sizeof(base), home && home[0] ? home : "/", AI_APPDATA);   /* in HOME */
        join(ad, sizeof(ad), base, st);
        if (is_dir(ad))
            rc = to_trash(ad);
    }
    return rc;
}

int ai_install(const char *src, int flags, char *name, size_t n)
{
    return ai_install_do(src, flags, name, n);
}

int ai_remove(const char *name, int data)
{
    return ai_remove_do(name, data);
}

/* inbound services (the bare-metal edition's SERVICES.INF): here services are INIT's and sshd's, not the
 * installer's -- none here */
int ai_service(const char *name, int on)
{
    (void)name;
    (void)on;
    return AI_E_NOSRC;
}

const char *ai_text(int result)
{
    switch (result) {
    case AI_OK:         return "done";
    case AI_EXISTS:     return "it is installed already (-y replaces it)";
    case AI_E_NOSRC:    return "not found";
    case AI_E_KIND:     return "not a bundle (.gbx), a folder or a program";
    case AI_E_SHAPE:    return "no NAME.PRG at its top: an application is a bundle NAME.gbx holding NAME.PRG";
    case AI_E_NAME:     return "not a name an application can have";
    case AI_E_SAME:     return "that is the installed application itself";
    case AI_E_WRITE:    return "/Applications could not be written";
    case AI_E_NOTINST:  return "no such application in /Applications";
    case AI_E_MEM:      return "out of memory";
    case AI_UNSIGNED:   return "it is not signed (-y installs it all the same)";
    case AI_UNTRUSTED:  return "it is signed by a key that is not trusted (-y installs it all the same)";
    case AI_E_SIGN:     return "its files do not match its signature: refused";
    case AI_E_INF:      return "its NAME.INF is not right: a line not key = value, or a kind not gem, console or accessory";
    case AI_E_OS:       return "it needs a later system (its NAME.INF's min_os)";
    }
    return "?";
}
