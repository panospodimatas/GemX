/* GemX -- the Desktop: files moved and copied, the trash, installing applications (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"

/* a path without the \ a folder's item ends with (a root's kept) */
void bare(char *out, size_t n, const char *path)
{
    join(out, n, path, "", "");
    size_t l = strlen(out);
    if (l > 1 && out[l - 1] == '/')
        out[l - 1] = 0;
}

static int is_dir_path(const char *p)
{
    DIR *d = opendir(p);
    if (d)
        closedir(d);
    return d != NULL;
}

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb"), *out = in ? fopen(to, "wb") : NULL;
    char buf[8192];
    size_t n;
    int bad = !in || !out;
    while (!bad && (n = fread(buf, 1, sizeof(buf), in)) > 0)
        bad = fwrite(buf, 1, n, out) != n;
    if (in)
        fclose(in);
    if (out && fclose(out))
        bad = 1;
    return bad ? -1 : 0;
}

/* a file or a folder and all it holds, copied: 0, or -1 */
static int copy_tree(const char *from, const char *to)
{
    if (!is_dir_path(from))
        return copy_file(from, to);
    if (mkdir(to, 0777) && !is_dir_path(to))
        return -1;
    DIR *d = opendir(from);
    struct dirent *e;
    int bad = !d;
    while (!bad && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        char a[PBUF], b[PBUF];
        join(a, sizeof(a), from, "/", e->d_name);
        join(b, sizeof(b), to, "/", e->d_name);
        bad = copy_tree(a, b) != 0;
    }
    if (d)
        closedir(d);
    return bad ? -1 : 0;
}

/* a file or a folder and all it holds, deleted: 0, or -1 */
static int remove_tree(const char *path)
{
    if (!is_dir_path(path)) {
        if (!remove(path))
            return 0;
        if (T)
            printf("DESKTOP: %s not deleted (%d)\n", path, errno);
        return -1;
    }
    /* its names first, then each deleted: a search a deletion disturbs
     * skips names (a long name's entries gone), as COMMAND.PRG's DEL knows */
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
        names[n] = malloc(strlen(path) + strlen(e->d_name) + 2);
        if (!names[n]) {
            bad = 1;
            break;
        }
        join(names[n], strlen(path) + strlen(e->d_name) + 2, path, "/", e->d_name);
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
    if (bad)
        return -1;
    if (rmdir(path)) {
        if (T)
            printf("DESKTOP: %s not removed (%d)\n", path, errno);
        return -1;
    }
    return 0;
}

/* XDG's trash (N11b): beside Trash/files/NAME, Trash/info/NAME.trashinfo saying where it was and when, so that
 * GTK's and GLib's programs (GIO) see the same Trash and can put it back */
static void trash_info(const char *to, const char *from)
{
    char info[PBUF], when[32];
    const char *name = strrchr(to, '/');
    size_t tl = strlen(trash_dir);
    if (!name || tl < 7)
        return;
    snprintf(info, sizeof(info), "%.*sinfo/%s.trashinfo", (int)(tl - 6), trash_dir, name + 1);  /* "files/" -> "info/" */
    FILE *f = fopen(info, "w");
    if (!f)
        return;
    time_t now = time(NULL);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S", localtime(&now));
    fprintf(f, "[Trash Info]\nPath=");
    for (const unsigned char *c = (const unsigned char *)from; *c; c++)   /* the path, %-escaped as a URI's */
        if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("/-_.~", *c))
            fputc(*c, f);
        else
            fprintf(f, "%%%02X", *c);
    fprintf(f, "\nDeletionDate=%s\n", when);
    fclose(f);
}

/* an item's file or folder into the folder dir (ending with \), as how
 * says; 1 done, 0 nothing to do, -1 failed (said) */
int put_item(const struct item *it, const char *dir, int how)
{
    char from[PBUF], fdir[PBUF], to[PBUF];
    bare(from, sizeof(from), it->path);
    join(fdir, sizeof(fdir), from, "", "");
    char *slash = strrchr(fdir, '/');
    if (!slash)
        return 0;
    slash[1] = 0;                                   /* the folder it is in, with its \ */
    const char *name = slash + 1 - fdir + from;
    if (!strcasecmp(fdir, dir))
        return 0;                                   /* where it is already */
    if (it->folder && !strncasecmp(dir, it->path, strlen(it->path))) {
        form_alert(1, _("[1][A folder cannot be put|into itself.][ OK ]"));
        return -1;
    }
    if (it->folder && how != PUT_COPY && is_volume_path(from)) {    /* a drive's folder, the Atari's C: (~/Atari) */
        form_alert(1, _("[1][That folder is a drive:|it stays where it is.|(Its files can go.)][ OK ]"));
        return -1;
    }
    join(to, sizeof(to), dir, name, "");
    if (!access(to, F_OK) || is_dir_path(to)) {
        if (!strcasecmp(dir, trash_dir)) {          /* the trash keeps both: "name (2)" (C9b5d) */
            for (int k = 2; k < 1000 && (!access(to, F_OK) || is_dir_path(to)); k++) {
                char nm[NAME_MAX + 1];
                snprintf(nm, sizeof(nm), "%.*s (%d)", NAME_MAX - 8, name, k);
                join(to, sizeof(to), dir, nm, "");
            }
        } else {
            /* the Desktop's: replaced, asked first if the preferences say so (C9b5d) */
            char a[200];
            snprintf(a, sizeof(a), _("[2][%.30s is there already.|Replace it?][Skip|Replace]"), name);
            if (prefs.confovwr && form_alert(1, a) != 2)
                return 0;
            if (remove_tree(to)) {
                form_alert(1, _("[1][It could not be moved|or copied there.][ OK ]"));
                return -1;
            }
        }
    }
    int same = same_volume(from, dir);              /* one file system, not one letter */
    int copy = how == PUT_COPY || (how == PUT_AS_DRIVES && !same);
    graf_mouse(BUSYBEE, NULL);
    int bad;
    if (!copy && same) {
        bad = rename(from, to) != 0;                /* the same drive: moved where it is */
        if (bad) {                                  /* C9b5d2: a folder the drive cannot move so: copied, then gone */
            if (T)
                printf("DESKTOP: rename %s to %s: %d; copied instead\n", from, to, errno);
            bad = copy_tree(from, to) != 0 || remove_tree(from) != 0;
        }
    } else
        bad = copy_tree(from, to) != 0 || (!copy && remove_tree(from) != 0);
    graf_mouse(ARROW, NULL);
    if (bad) {
        form_alert(1, _("[1][It could not be moved|or copied there.][ OK ]"));
        return -1;
    }
    if (!strcasecmp(dir, trash_dir))
        trash_info(to, from);                       /* N11b: XDG's trash, where it came from */
    if (T)
        copy ? T->copied++ : T->moved++;
    return 1;
}

/* the whole desktop drawn again, its ground too */
void desk_all(void)
{
    desk_draw((GRECT){ 0, work.g_y, sw, (short)(sh - work.g_y) }, 1);
}

/* the folders' windows read again, the desktop's icons too: what moved */
void refresh_all(void)
{
    for (int k = 0; k < MAXWIN; k++)
        if (win[k].h) {
            int top = win[k].top;
            char p[PBUF];
            join(p, sizeof(p), win[k].path, "", "");
            fw_load(&win[k], p);
            win[k].top = top;
            fw_layout(&win[k]);
            fw_redraw_all(&win[k]);
            note_win(&win[k]);
            log_items(&win[k]);
        }
    desk_icons();
    note_desk();
    desk_all();
    if (T)
        T->trash_full = trash_items() > 0;
}

/* the trash emptied, when the user says so */
void empty_trash(void)
{
    int n = trash_items();
    char a[160];
    if (!n) {
        form_alert(1, _("[1][The trash is empty.][ OK ]"));
        return;
    }
    snprintf(a, sizeof(a), ngettext("[2][Empty the trash?|Its %d item will be|deleted.][Cancel|Delete]",
                                    "[2][Empty the trash?|Its %d items will be|deleted.][Cancel|Delete]", (unsigned long)n), n);
    if (form_alert(2, a) != 2)
        return;
    char d[PBUF];
    bare(d, sizeof(d), trash_dir);
    DIR *dd = opendir(d);
    struct dirent *e;
    while (dd && (e = readdir(dd))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        char p[PBUF];
        join(p, sizeof(p), d, "/", e->d_name);
        remove_tree(p);
        snprintf(p, sizeof(p), "%.*s/info/%s.trashinfo", (int)(strlen(d) - 6), d, e->d_name);   /* N11b: XDG's */
        unlink(p);
    }
    if (dd)
        closedir(dd);
    if (T)
        T->emptied++;
    printf("DESKTOP: the trash emptied\n");
    fflush(stdout);
    refresh_all();
}

/* ---- installing applications in /Applications (the user's, 2026-10-24) ------------------------- */

/* dir (a folder, its '\' last or not) is /Applications */
int is_apps_dir(const char *dir)
{
    size_t n = strlen(dir);
    while (n > 1 && dir[n - 1] == '/')
        n--;
    /* N11b: the Applications volume's window (/Applications: AI_APPS, GemX D26) installs there */
    return (n == strlen(AI_APPS) && !strncasecmp(dir, AI_APPS, n)) || (n == 13 && !strncmp(dir, "/Applications", 13));
}

/* what is installed, rather than copied, when it is dropped on /Applications: a bundle or a folder, a program */
int installable(const struct item *it)
{
    return it->folder || ai_is_program(it->name);
}

/* path installed as /Applications/NAME.gbx, as appinst installs it (gem/desktop/appinst): asked first when it
 * is a program on its own, when NAME.gbx is there already, when it is not signed or signed by a key not
 * trusted; refused when its files do not match its signature.  1 done, 0 not, -1 failed (said) */
/* N11c (D22): /Applications root's -- installed by admind (appinst as root), asked of an admin; appinst's code */
static int install_by_admin(const char *path, int yes)
{
    char action[PBUF + 32], out[4096];
    snprintf(action, sizeof(action), "INSTALL %s%s", path, yes ? " -y" : "");
    graf_mouse(BUSYBEE, NULL);
    int rc = admin_do(_("to install an application"), action, NULL, 0, out, sizeof(out));
    graf_mouse(ARROW, NULL);
    printf("DESKTOP: install %s by admind: %d %s\n", path, rc, out);
    fflush(stdout);
    return rc;
}

int install_into_apps(const char *path, const char *shown)
{
    char name[NAME_MAX + 1] = "", a[400];
    int flags = 0;
    int rc = ai_check(path, name, sizeof(name));
    if (rc == AI_OK && access(AI_APPS, W_OK) != 0) {
        int r = install_by_admin(path, 0);
        if (r == AI_EXISTS || r == AI_UNSIGNED || r == AI_UNTRUSTED) {
            snprintf(a, sizeof(a), r == AI_EXISTS ? _("[2][%.30s is installed already.|Replace it?][Cancel|Replace]")
                                                  : _("[3][%.30s is not signed by a key|this computer trusts.|Install it all the same?][Cancel|Install]"),
                     name);
            if (form_alert(1, a) != 2)
                return 0;
            r = install_by_admin(path, 1);
        }
        if (r < 0)
            return -1;
        refresh_all();
        if (r != 0) {
            snprintf(a, sizeof(a), _("[1][%.30s not installed:|%.60s][ OK ]"), name, ai_text(r));
            form_alert(1, a);
            return -1;
        }
        return 1;
    }
    if (rc == AI_OK && ai_is_program(path)) {
        snprintf(a, sizeof(a), _("[2][A program goes in a folder of|its own: /Applications/%.30s.|Install it as an application?][Cancel|Install]"),
                 name);
        if (form_alert(2, a) != 2)
            return 0;
        flags |= AI_UNSIGNED_OK;                    /* a program on its own is signed by no one: asked */
    }
    for (;;) {
        if (rc == AI_OK) {
            graf_mouse(BUSYBEE, NULL);
            rc = ai_install(path, flags, name, sizeof(name));
            graf_mouse(ARROW, NULL);
            if (rc == AI_OK)
                break;
        }
        if (rc == AI_EXISTS && !(flags & AI_REPLACE)) {
            snprintf(a, sizeof(a), _("[2][%.30s is installed already.|Replace it?][Cancel|Replace]"), name);
            if (form_alert(1, a) != 2)
                return 0;
            flags |= AI_REPLACE;
        } else if ((rc == AI_UNSIGNED || rc == AI_UNTRUSTED) && !(flags & AI_UNSIGNED_OK)) {
            printf("DESKTOP: install %s: %s, asked\n", path, rc == AI_UNSIGNED ? "not signed" : "not trusted");
            fflush(stdout);
            if (rc == AI_UNSIGNED)
                snprintf(a, sizeof(a), _("[3][%.30s is not signed:|nothing says who made it, or|that it is as they made it.|Install it all the same?][Cancel|Install]"), name);
            else
                snprintf(a, sizeof(a), _("[3][%.30s is signed by a key|this computer does not trust.|Install it all the same?][Cancel|Install]"), name);
            if (form_alert(1, a) != 2)
                return 0;
            flags |= AI_UNSIGNED_OK;
        } else
            break;
        rc = AI_OK;
    }
    printf("DESKTOP: install %s: %s%s%s\n", path, ai_text(rc), ai_detail()[0] ? ", " : "", ai_detail());
    fflush(stdout);
    switch (rc) {
    case AI_OK:
        nbicon = 0;                                 /* its icon read again, if it had one before */
        bundle_types();
        snprintf(a, sizeof(a), _("[1][/Applications/%.30s|is installed.][ OK ]"), name);
        form_alert(1, a);
        return 1;
    case AI_E_SAME:
        return 0;
    case AI_E_SHAPE:
        snprintf(a, sizeof(a), _("[1][%.30s is no application:|that is a bundle NAME.gbx|holding NAME.PRG, a folder|holding it, or a program.][ OK ]"), shown);
        break;
    case AI_E_SIGN:
        snprintf(a, sizeof(a), _("[3][%.30s does not match|its signature: it was changed|after it was signed. It is|not installed.][ OK ]"), shown);
        break;
    case AI_E_OS:
        snprintf(a, sizeof(a), _("[1][%.30s needs a later|GemX: %.10s.][ OK ]"), shown, ai_detail());
        break;
    case AI_E_NAME:
        snprintf(a, sizeof(a), _("[1][%.30s cannot be|an application's name.][ OK ]"), shown);
        break;
    default:
        snprintf(a, sizeof(a), _("[1][%.30s could not be|installed in /Applications.][ OK ]"), shown);
        break;
    }
    form_alert(1, a);
    return -1;
}

/* ---- selecting and opening ----------------------------------------------------------- */

void desk_icon_redraw(int k)
{
    desk_draw(cell(dicons[k].x, dicons[k].y), 1);
}
