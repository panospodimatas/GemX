/* GemX -- the Desktop: Options: installing, the desktop's file (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

/* a dialog of the Desktop's: shown system-modal, as the alerts are; the object it ended with */
static short dialog_do(short edit)
{
    short x, y, bw, bh;
    form_center(dlg, &x, &y, &bw, &bh);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    short exit = (short)(form_do(dlg, edit) & 0x7FFF);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    return exit;
}

/* the gates' view of a dialog object: where it is, by a name */
static void note_obj(const char *dialog, const char *what, short o)
{
    if (!T)
        return;
    short x, y, w, h;
    form_center(dlg, &x, &y, &w, &h);       /* where form_do will have it: centred again, the same */
    objc_offset(dlg, o, &x, &y);
    printf("DESKTOP: %s: %s at %d,%d %dx%d\n", dialog, what, x, y, dlg[o].ob_width, dlg[o].ob_height);
    fflush(stdout);
}

/* an editable field: its text in buf (n bytes, n - 1 shown) */
static TEDINFO f_ted[4];
static char f_tmpl[4][64], f_valid[4][64];
static short field(short parent, int k, char *buf, int chars, char valid, short x, short y)
{
    memset(f_tmpl[k], '_', (size_t)chars);
    f_tmpl[k][chars] = 0;
    memset(f_valid[k], valid, (size_t)chars);
    f_valid[k][chars] = 0;
    f_ted[k] = (TEDINFO){ buf, f_tmpl[k], f_valid[k], 3, 0, 0, 0x1180, 0, 1, (short)(chars + 1), (short)(chars + 1) };
    return dl_add(parent, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &f_ted[k] }, x, y, (short)(chars * 8 + 8), 20);
}

/* a pair of radio buttons, the first or the second chosen */
static void radio2(short parent, const char *a, const char *b, int first, short x, short y, short *oa, short *ob)
{
    short g = dl_add(parent, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, x, y, 300, 24);
    *oa = dl_add(g, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, first ? OS_SELECTED : 0, (OBSPEC){ .free_string = (char *)a },
                 0, 0, 140, 22);
    *ob = dl_add(g, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, first ? 0 : OS_SELECTED, (OBSPEC){ .free_string = (char *)b },
                 152, 0, 140, 22);
}

/* the program selected: in the top window, else a desktop shortcut's; 1 found */
static int selected_prog(char *path, size_t n)
{
    struct fwin *w = top_fw();
    for (int k = 0; w && k < w->n; k++)
        if (w->it[k].sel && !w->it[k].folder && w->it[k].kind == ICON_PROGRAM) {
            bare(path, n, w->it[k].path);
            return 1;
        } else if (w->it[k].sel && bundle_prog(&w->it[k], path, n))
            return 1;                               /* a bundle: its program (C12) */
    for (int k = 0; k < nd; k++)
        if (dicons[k].sel && !dicons[k].folder && dicons[k].kind == ICON_PROGRAM) {
            bare(path, n, dicons[k].path);
            return 1;
        } else if (dicons[k].sel && bundle_prog(&dicons[k], path, n))
            return 1;
    return 0;
}

/* Options > Install application: a program's arguments, document types, function key, folder, what a
 * document is given as, whether it starts with the Desktop, whether it is the default viewer -- the Desktop's */
static void install_app(void)
{
    char prog[PBUF];
    if (!selected_prog(prog, sizeof(prog))) {
        form_alert(1, _("[1][Select a program first.][ OK ]"));
        return;
    }
    struct anode *a = app_node(prog), was;
    int fresh = !a;
    memset(&was, 0, sizeof(was));
    was.appdir = !(prefs.defdir_window), was.isfull = prefs.defpass_full;     /* Desktop configuration's */
    if (a)
        was = *a;
    static char title[96], l_prog[PBUF + 16], l_args[64], l_docs[64], l_fkey[64], l_boot[64], l_dir[64], l_par[64];
    static char s_auto[48], s_normal[48], s_app[48], s_win[48], s_full[48], s_name[48], s_viewer[64];
    static char s_install[48], s_remove[48], s_cancel[48];
    static char t_args[41], t_docs[41], t_fkey[3];
    title_of(I_IAPP, title, sizeof(title));
    snprintf(l_prog, sizeof(l_prog), "%s", prog);
    label_of(_("Arguments: ___________"), l_args, sizeof(l_args));
    label_of(_("Document type: ___"), l_docs, sizeof(l_docs));
    label_of(_("Install as: F__"), l_fkey, sizeof(l_fkey));
    snprintf(l_boot, sizeof(l_boot), "%s", _("Boot status:"));
    snprintf(l_dir, sizeof(l_dir), "%s", _("Default dir:"));
    snprintf(l_par, sizeof(l_par), "%s", _("Parameter:"));
    snprintf(s_auto, sizeof(s_auto), "%s", _("Auto"));
    snprintf(s_normal, sizeof(s_normal), "%s", _("Normal"));
    snprintf(s_app, sizeof(s_app), "%s", _("Application"));
    snprintf(s_win, sizeof(s_win), "%s", _("Window"));
    snprintf(s_full, sizeof(s_full), "%s", _("Full path"));
    snprintf(s_name, sizeof(s_name), "%s", _("File name"));
    snprintf(s_viewer, sizeof(s_viewer), "%s", _("Default viewer"));
    snprintf(s_install, sizeof(s_install), "%s", _("Install"));
    snprintf(s_remove, sizeof(s_remove), "%s", _("Remove"));
    snprintf(s_cancel, sizeof(s_cancel), "%s", _("Cancel"));
    memset(t_args, 0, sizeof(t_args));
    memset(t_docs, 0, sizeof(t_docs));
    memset(t_fkey, 0, sizeof(t_fkey));
    snprintf(t_args, sizeof(t_args), "%s", was.args);
    snprintf(t_docs, sizeof(t_docs), "%s", all_wild(was.data) ? "" : was.data);
    if (was.funkey)
        snprintf(t_fkey, sizeof(t_fkey), "%d", was.funkey);
    int viewer = all_wild(was.data), boot = autorun[0] && !strcasecmp(autorun, prog);

    ndlg = 0;
    const short w = 560, h = 330, lx = 16, fx = 200;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, lx, 10, (short)(w - 32), 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_prog }, lx, 34, (short)(w - 32), 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_args }, lx, 66, 180, 18);
    short o_args = field(root, 0, t_args, 40, 'X', fx, 64);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_docs }, lx, 96, 180, 18);
    field(root, 1, t_docs, 40, 'X', fx, 94);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_fkey }, lx, 126, 180, 18);
    short o_fkey = field(root, 2, t_fkey, 2, '9', fx, 124);
    short o_auto, o_normal, o_app, o_win, o_full, o_name;
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_boot }, lx, 158, 180, 18);
    radio2(root, s_auto, s_normal, boot, fx, 156, &o_auto, &o_normal);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_dir }, lx, 188, 180, 18);
    radio2(root, s_app, s_win, was.appdir, fx, 186, &o_app, &o_win);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_par }, lx, 218, 180, 18);
    radio2(root, s_full, s_name, was.isfull, fx, 216, &o_full, &o_name);
    short o_viewer = dl_add(root, G_BUTTON, OF_SELECTABLE, viewer ? OS_SELECTED : 0,
                            (OBSPEC){ .free_string = s_viewer }, fx, 248, 292, 22);
    short o_remove = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | (fresh ? 0 : 0), fresh ? OS_DISABLED : 0,
                            (OBSPEC){ .free_string = s_remove }, lx, (short)(h - 38), 100, 24);
    dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_cancel }, (short)(w - 216), (short)(h - 38),
           96, 24);
    short o_ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                        (OBSPEC){ .free_string = s_install }, (short)(w - 108), (short)(h - 38), 92, 24);
    note_obj("install application", "the function key", o_fkey);
    note_obj("install application", "Install", o_ok);
    short exit = dialog_do(o_args);
    if (exit == o_remove && a) {
        if (autorun[0] && !strcasecmp(autorun, prog))
            autorun[0] = 0;
        node_free((int)(a - nodes));
        printf("DESKTOP: removed application %s\n", prog);
        fflush(stdout);
        return;
    }
    if (exit != o_ok)
        return;
    if (!a && !(a = node_new('G')))
        return;
    int gem = appinfo_gem(prog) == 1;
    snprintf(a->appl, sizeof(a->appl), "%s", prog);
    snprintf(a->args, sizeof(a->args), "%s", t_args);
    while (strlen(a->args) && a->args[strlen(a->args) - 1] == ' ')
        a->args[strlen(a->args) - 1] = 0;
    snprintf(a->data, sizeof(a->data), "%s", (dlg[o_viewer].ob_state & OS_SELECTED) ? "*.*" : t_docs);
    while (strlen(a->data) && a->data[strlen(a->data) - 1] == ' ')
        a->data[strlen(a->data) - 1] = 0;
    a->type = gem ? (a->args[0] ? 'Y' : 'G') : (a->args[0] ? 'P' : 'F');
    a->aicon = a->aicon >= 0 ? a->aicon : IG_APPL;
    a->dicon = a->dicon >= 0 ? a->dicon : IG_DOCU;
    int fk = atoi(t_fkey);
    a->funkey = (unsigned char)(fk >= 1 && fk <= 20 ? fk : 0);
    for (int k = 0; k < nnodes && a->funkey; k++)      /* a key is one program's */
        if (&nodes[k] != a && nodes[k].funkey == a->funkey)
            nodes[k].funkey = 0;
    a->appdir = (dlg[o_app].ob_state & OS_SELECTED) != 0;
    a->isfull = (dlg[o_full].ob_state & OS_SELECTED) != 0;
    if (dlg[o_auto].ob_state & OS_SELECTED)
        snprintf(autorun, sizeof(autorun), "%s", prog);
    else if (autorun[0] && !strcasecmp(autorun, prog))
        autorun[0] = 0;
    (void)o_normal, (void)o_win, (void)o_name;
    printf("DESKTOP: installed application %s, F%d, documents %s%s%s%s\n", prog, a->funkey, a->data[0] ? a->data : "none",
           dlg[o_auto].ob_state & OS_SELECTED ? ", at the start" : "", a->args[0] ? ", arguments " : "", a->args);
    fflush(stdout);
    refresh_all();
}

/* the icon chosen from the theme's: a popup of their names under obj; -1 none */
static int icon_popup(short o, int cur)
{
    static OBJECT pop[NINF_ICONS + 1];
    static char lines[NINF_ICONS][64];
    short x, y, ih = 18, w = 200;
    objc_offset(dlg, o, &x, &y);
    pop[0] = (OBJECT){ -1, 1, NINF_ICONS, G_BOX, 0, 0, { .index = 0xFF1100L }, 0, 0, w, (short)(NINF_ICONS * ih) };
    for (int k = 0; k < NINF_ICONS; k++) {
        snprintf(lines[k], sizeof(lines[k]), "  %s", _(inf_icon[k].name));
        pop[1 + k] = (OBJECT){ (short)(k + 1 < NINF_ICONS ? k + 2 : 0), -1, -1, G_STRING,
                               (unsigned short)(OF_SELECTABLE | (k + 1 == NINF_ICONS ? OF_LASTOB : 0)),
                               (unsigned short)(k == cur ? OS_CHECKED : 0), { .free_string = lines[k] }, 0,
                               (short)(k * ih), w, ih };
    }
    short py = (short)(y + dlg[o].ob_height);
    if (py + NINF_ICONS * ih > sh - 4)
        py = (short)(sh - 4 - NINF_ICONS * ih);
    if (T) {
        printf("DESKTOP: popup at %d,%d %dx%d, %d rows of %d\n", x, py, w, NINF_ICONS * ih, NINF_ICONS, ih);
        fflush(stdout);
    }
    short r = form_popup(pop, x, py);
    return r >= 1 && r <= NINF_ICONS ? r - 1 : -1;
}

/* Options > Install icon: a desktop icon's picture and label; a window's file or folder: the picture of
 * every one its mask names (#I, #N, #D) -- the pictures the icon theme in use has */
static void install_icon(void)
{
    struct item *it = NULL;
    int on_desk = 0;
    for (int k = 0; k < nd && !it; k++)
        if (dicons[k].sel)
            it = &dicons[k], on_desk = 1;
    struct fwin *w = top_fw();
    for (int k = 0; w && k < w->n && !it; k++)
        if (w->it[k].sel)
            it = &w->it[k];
    if (!it) {
        form_alert(1, _("[1][Select an icon first.][ OK ]"));
        return;
    }
    struct anode *a = on_desk && it->node >= 0 ? &nodes[it->node] : NULL;
    static char title[96], l_label[64], l_icon[64], l_mask[64], s_ok[48], s_cancel[48], s_icon[64];
    static char t_label[33], t_mask[33];
    title_of(I_IICON, title, sizeof(title));
    snprintf(l_label, sizeof(l_label), "%s", _("Icon label:"));
    snprintf(l_icon, sizeof(l_icon), "%s", _("Icon:"));
    snprintf(l_mask, sizeof(l_mask), "%s", _("Files named:"));
    snprintf(s_ok, sizeof(s_ok), "%s", _("Install"));
    snprintf(s_cancel, sizeof(s_cancel), "%s", _("Cancel"));
    memset(t_label, 0, sizeof(t_label));
    memset(t_mask, 0, sizeof(t_mask));
    int cur = it->img >= 0 ? it->img : it->folder ? IG_FOLDER : it->kind == ICON_PROGRAM ? IG_APPL : IG_DOCU;
    if (a)
        snprintf(t_label, sizeof(t_label), "%s", a->type == 'X' || a->type == 'V' ? a->data : a->appl);
    else if (it->folder)
        snprintf(t_mask, sizeof(t_mask), "%s", it->name);
    else
        snprintf(t_mask, sizeof(t_mask), "*.%s", ext_of(it->name)[0] ? ext_of(it->name) : "*");
    for (;;) {
        snprintf(s_icon, sizeof(s_icon), "%s", _(inf_icon[cur].name));
        ndlg = 0;
        const short w0 = 460, h0 = 170;
        short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w0, h0);
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, 16, 10, (short)(w0 - 32), 18);
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = a ? l_label : l_mask }, 16, 44, 140, 18);
        short o_text = field(root, 0, a ? t_label : t_mask, 32, 'X', 160, 42);
        dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_icon }, 16, 80, 140, 18);
        short o_icon = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_icon }, 160, 78,
                              200, 22);
        dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_cancel }, (short)(w0 - 216),
               (short)(h0 - 38), 96, 24);
        short o_ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                            (OBSPEC){ .free_string = s_ok }, (short)(w0 - 108), (short)(h0 - 38), 92, 24);
        note_obj("install icon", "the icon", o_icon);
        note_obj("install icon", "Install", o_ok);
        short exit = dialog_do(o_text);
        if (exit == o_icon) {
            int k = icon_popup(o_icon, cur);
            if (k >= 0)
                cur = k;
            continue;
        }
        if (exit != o_ok)
            return;
        break;
    }
    if (a) {
        a->aicon = (short)cur;
        char *s = a->type == 'X' || a->type == 'V' ? a->data : a->appl;
        snprintf(s, PBUF, "%s", t_label);
        while (strlen(s) && s[strlen(s) - 1] == ' ')
            s[strlen(s) - 1] = 0;
    } else {
        char type = it->folder ? 'D' : it->kind == ICON_PROGRAM ? 'I' : 'N';
        while (strlen(t_mask) && t_mask[strlen(t_mask) - 1] == ' ')
            t_mask[strlen(t_mask) - 1] = 0;
        struct anode *m = NULL;
        for (int k = 0; k < nnodes && !m; k++)
            if (nodes[k].type == type && !strcasecmp(nodes[k].data, t_mask))
                m = &nodes[k];
        if (!m && !(m = node_new(type)))
            return;
        snprintf(m->data, sizeof(m->data), "%s", t_mask);
        m->aicon = (short)(type == 'I' ? cur : IG_APPL);
        m->dicon = (short)cur;
    }
    printf("DESKTOP: icon %s installed: %s\n", a ? t_label : t_mask, inf_icon[cur].file);
    fflush(stdout);
    refresh_all();
}

/* Options > Install devices: every drive the system has, an icon each (the ones there kept) */
static void install_devices(void)
{
    struct volume v[16];                            /* the volumes (deskvol.c), not the drives */
    int nv = volumes(v, 16);
    int n = 0, gone = 0;
    for (int k = nnodes - 1; k >= 0; k--)         /* a volume the system no longer has: its icon gone */
        if (nodes[k].type == 'M' && !is_volume_path(nodes[k].data)) {
            node_free(k);
            gone++;
        }
    for (int d = 0; d < nv; d++) {
        int have = 0;
        for (int k = 0; k < nnodes; k++)
            have |= nodes[k].type == 'M' && volume_of(nodes[k].data, NULL) == d;
        if (have)
            continue;
        short col = 0, row = 0;
        free_cell(&col, &row);
        struct anode *a = node_new('M');
        if (!a)
            break;
        a->x = col, a->y = row;
        a->aicon = v[d].icon;
        a->letter = 0;
        snprintf(a->appl, sizeof(a->appl), "%s", v[d].label);
        snprintf(a->data, sizeof(a->data), "%s", v[d].path);
        n++;
    }
    printf("DESKTOP: %d devices installed, %d gone\n", n, gone);
    fflush(stdout);
    refresh_all();
}

/* N10, GemX: /Media's volumes followed, every two seconds -- one MEDIAD mounted: its icon on the desktop; one
 * gone (taken out, ejected): its icon gone */
static char media_seen[1024];
static int media_first = 1;

/* X15c: the volumes looked at now (a disk put in A: by the Desktop itself) */
void media_refresh(void)
{
    media_seen[0] = 0;
    media_first = 1;
    media_tick();
}

void media_tick(void)
{
    static int ticks;
    if (++ticks % 4 && !media_first)
        return;
    char now[1024] = "";
    struct volume v[16];
    int nv = volumes(v, 16);
    for (int k = 0; k < nv; k++)
        if (!strncmp(v[k].path, "/Media/", 7) && strlen(now) + strlen(v[k].path) + 2 < sizeof(now)) {
            strcat(now, v[k].path);
            strcat(now, "|");
        }
    if (!media_first && !strcmp(now, media_seen))
        return;
    media_first = 0;
    snprintf(media_seen, sizeof(media_seen), "%s", now);
    int changed = 0;
    for (int k = nnodes - 1; k >= 0; k--)
        if (nodes[k].type == 'M' && !strncmp(nodes[k].data, "/Media/", 7) && !is_volume_path(nodes[k].data)) {
            printf("DESKTOP: volume %s gone\n", nodes[k].appl);
            node_free(k);
            changed++;
        }
    for (int d = 0; d < nv; d++) {
        if (strncmp(v[d].path, "/Media/", 7))
            continue;
        int have = 0;
        for (int k = 0; k < nnodes; k++)
            have |= nodes[k].type == 'M' && volume_of(nodes[k].data, NULL) == d;
        if (have)
            continue;
        short col = 0, row = 0;
        free_cell(&col, &row);
        struct anode *a = node_new('M');
        if (!a)
            break;
        a->x = col, a->y = row;
        a->aicon = v[d].icon;
        a->letter = 0;
        snprintf(a->appl, sizeof(a->appl), "%s", v[d].label);
        snprintf(a->data, sizeof(a->data), "%s", v[d].path);
        printf("DESKTOP: volume %s on the desktop\n", v[d].label);
        changed++;
    }
    fflush(stdout);
    if (changed)
        refresh_all();
}

/* N10: a /Media volume ejected -- MEDIAD asked (/run/mediad.sock); 1 done, else said why not */
int media_eject(const char *path, const char *label)
{
    struct sockaddr_un sa;
    char ans[96] = "";
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/run/mediad.sock");
    if (s >= 0 && connect(s, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
        char req[PBUF + 16];
        size_t l = strlen(path);
        snprintf(req, sizeof(req), "eject %.*s\n", (int)(l > 1 && path[l - 1] == '/' ? l - 1 : l), path);
        if (write(s, req, strlen(req)) > 0) {
            ssize_t n = read(s, ans, sizeof(ans) - 1);
            ans[n > 0 ? n : 0] = 0;
            ans[strcspn(ans, "\r\n")] = 0;
        }
    } else {
        snprintf(ans, sizeof(ans), "no mount server");
    }
    if (s >= 0)
        close(s);
    printf("DESKTOP: eject %s: %s\n", label, ans);
    fflush(stdout);
    if (!strcmp(ans, "ok")) {
        media_seen[0] = 0;
        media_first = 1;                            /* its icon gone at the next tick */
        if (!strncmp(path, "/Media/A", 8) && (!path[8] || (path[8] == '/' && !path[9])))
            floppy_ejected();                       /* X15c: an .MSA's disk packed again */
        return 1;
    }
    char a[200];
    snprintf(a, sizeof(a), _("[1][%.30s was not ejected:|%.40s][ OK ]"), label, ans);
    form_alert(1, a);
    return 0;
}

/* Options > Remove desktop icon: the selected ones, but the trash */
static void remove_icons(void)
{
    int n = 0;
    for (int k = nd - 1; k >= 0; k--)
        if (dicons[k].sel && dicons[k].node >= 0 && nodes[dicons[k].node].type != 'T') {
            node_free(dicons[k].node);
            n++;
        }
    if (!n) {
        form_alert(1, _("[1][Select an icon first.][ OK ]"));
        return;
    }
    printf("DESKTOP: %d desktop icons removed\n", n);
    fflush(stdout);
    refresh_all();
}

/* Options > Desktop configuration: what Install application starts with -- the default folder and how a
 * document is given (the Desktop's, #E's) */
static void desk_config(void)
{
    static char title[96], l_dir[64], l_par[64], s_app[48], s_win[48], s_full[48], s_name[48], s_ok[48], s_cancel[48];
    title_of(I_CONFIG, title, sizeof(title));
    snprintf(l_dir, sizeof(l_dir), "%s", _("Default dir:"));
    snprintf(l_par, sizeof(l_par), "%s", _("Parameter:"));
    snprintf(s_app, sizeof(s_app), "%s", _("Application"));
    snprintf(s_win, sizeof(s_win), "%s", _("Window"));
    snprintf(s_full, sizeof(s_full), "%s", _("Full path"));
    snprintf(s_name, sizeof(s_name), "%s", _("File name"));
    snprintf(s_ok, sizeof(s_ok), "%s", _("OK"));
    snprintf(s_cancel, sizeof(s_cancel), "%s", _("Cancel"));
    ndlg = 0;
    const short w = 520, h = 150;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, 16, 10, (short)(w - 32), 18);
    short o_app, o_win, o_full, o_name;
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_dir }, 16, 46, 180, 18);
    radio2(root, s_app, s_win, !prefs.defdir_window, 200, 44, &o_app, &o_win);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l_par }, 16, 78, 180, 18);
    radio2(root, s_full, s_name, prefs.defpass_full, 200, 76, &o_full, &o_name);
    dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_cancel }, (short)(w - 216),
           (short)(h - 38), 96, 24);
    short o_ok = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                        (OBSPEC){ .free_string = s_ok }, (short)(w - 108), (short)(h - 38), 92, 24);
    if (dialog_do(0) != o_ok)
        return;
    prefs.defdir_window = (dlg[o_win].ob_state & OS_SELECTED) != 0;
    prefs.defpass_full = (dlg[o_full].ob_state & OS_SELECTED) != 0;
    (void)o_app, (void)o_name;
    deskinf_write();
    printf("DESKTOP: configuration: default dir %s, parameter %s\n", prefs.defdir_window ? "window" : "application",
           prefs.defpass_full ? "full path" : "file name");
    fflush(stdout);
}

/* Options > Save desktop: DESKTOP.INF written whole */
static void save_desktop(void)
{
    int ok = inf_write(DESK_INF) == 0, icons = 0, apps = 0;
    for (int k = 0; k < nnodes; k++)
        icons += is_desk_node(&nodes[k]), apps += is_app_node(&nodes[k]) && nodes[k].appl[0] != '*';
    printf("DESKTOP: desktop %s: %d icons, %d applications\n", ok ? "saved" : "not saved", icons, apps);
    fflush(stdout);
    if (!ok)
        form_alert(1, _("[1][The desktop could not|be saved.][ OK ]"));
}

/* Options > Read .INF file: another one -- a real ST's too -- read in, its desktop shown; kept by Save desktop */
static void read_inf(void)
{
    char path[PBUF], file[NAME_MAX + 1] = "DESKTOP.INF", title[96];
    short button = 0;
    snprintf(path, sizeof(path), "%s", pref_path("*.INF"));     /* ~/.config/gemx */
    title_of(I_READINF, title, sizeof(title));
    if (!fsel_exinput(path, file, &button, title) || !button)
        return;
    char *s = strrchr(path, '/');
    if (s)
        s[1] = 0;
    char full[PBUF];
    join(full, sizeof(full), path, file, "");
    if (inf_read(full)) {
        form_alert(1, _("[1][That file could not be read.][ OK ]"));
        return;
    }
    deskinf_read_from(full);
    view_marks();
    printf("DESKTOP: read %s: %d nodes\n", full, nnodes);
    fflush(stdout);
    refresh_all();
}

/* File > Cycle windows: the bottom one on top */
static void cycle_windows(void)
{
    if (norder < 2)
        return;
    short h = order[norder - 1];
    wind_set(h, WF_TOP, 0, 0, 0, 0);
    topped(h);
    note_win(fw_of(h));
    printf("DESKTOP: window %d on top\n", h);
    fflush(stdout);
}

/* File > Select all items: the top window's, else the desktop's */
static void select_all(void)
{
    struct fwin *w = top_fw();
    int n = 0;
    if (w) {
        for (int k = 0; k < w->n; k++)
            w->it[k].sel = 1, n++;
        fw_redraw_all(w);
        note_win(w);
    } else {
        for (int k = 0; k < nd; k++)
            dicons[k].sel = 1, n++;
        note_desk();
        desk_all();
    }
    printf("DESKTOP: %d items selected\n", n);
    fflush(stdout);
}

/* File > Set file mask: the files the top window shows, folders always */
static void set_mask(void)
{
    struct fwin *w = top_fw();
    if (!w) {
        form_alert(1, _("[1][Open a folder's window|first.][ OK ]"));
        return;
    }
    char title[96], mask[sizeof(w->mask)];
    title_of(I_MASK, title, sizeof(title));
    snprintf(mask, sizeof(mask), "%s", w->mask);
    if (!name_dialog(title, NULL, 0, _("Show the files named (* and ? stand for any):"), mask, sizeof(mask), 1))
        return;
    snprintf(w->mask, sizeof(w->mask), "%s", mask[0] ? mask : "*");
    char p[PBUF];
    join(p, sizeof(p), w->path, "", "");
    fw_load(w, p);
    fw_redraw_all(w);
    note_win(w);
    printf("DESKTOP: mask %s: %d items\n", w->mask, w->n);
    fflush(stdout);
}

/* File > Delete: the selected items into the recoverable Trash -- asked first if the preferences say so */
static void delete_items(void)
{
    struct fwin *w = top_fw();
    int sel = 0;
    for (int k = 0; w && k < w->n; k++)
        sel += w->it[k].sel;
    if (!sel) {
        w = NULL;                                   /* none there: the desktop's */
        int shortcuts = 0;
        for (int k = 0; k < nd; k++)
            shortcuts += dicons[k].sel && dicons[k].node >= 0 && strchr("XV", nodes[dicons[k].node].type);
        if (shortcuts) {                            /* its shortcuts: the icons gone, their files kept (C9b5d3) */
            remove_shortcuts();
            return;
        }
    }
    int n = w ? w->n : nd, want = 0;
    for (int k = 0; k < n; k++) {
        struct item *it = w ? &w->it[k] : &dicons[k];
        want += it->sel && it->kind != ICON_TRASH && it->kind != ICON_TRASHFUL && !IS_VOL(it);
    }
    if (!want) {
        form_alert(1, _("[1][Select a file or a folder|first.][ OK ]"));
        return;
    }
    if (prefs.confdel && !confirm_delete(want))
        return;
    char d[PBUF];
    bare(d, sizeof(d), trash_dir);
    mkdir(d, 0777);
    int done = 0;
    for (int k = 0; k < n; k++) {
        struct item *it = w ? &w->it[k] : &dicons[k];
        if (!it->sel || it->kind == ICON_TRASH || it->kind == ICON_TRASHFUL || IS_VOL(it))
            continue;
        int r = put_item(it, trash_dir, PUT_MOVE);
        if (r < 0)
            break;
        done += r > 0;
    }
    if (T)
        T->trashed += done;
    printf("DESKTOP: deleted %d into the trash\n", done);
    fflush(stdout);
    if (done)
        refresh_all();
}

/* File > Compress: the top window's selected items into a .zip in that folder -- NAME.zip for one, Archive.zip for
 * several, " 2", " 3" ... before .zip when it is there -- by bsdtar (libarchive's, X11f4; Archives opens it) */
#define BSDTAR          "/System/bin/bsdtar"

static void compress_items(void)
{
    struct fwin *w = top_fw();
    int want = 0, first = -1;
    for (int k = 0; w && k < w->n; k++)
        if (w->it[k].sel && w->it[k].kind != ICON_TRASH && w->it[k].kind != ICON_TRASHFUL && !IS_VOL(&w->it[k])) {
            want++;
            if (first < 0)
                first = k;
        }
    if (!want) {
        form_alert(1, _("[1][Select files or folders|in a window first.][ OK ]"));
        return;
    }
    if (access(BSDTAR, X_OK)) {
        form_alert(1, _("[1][No archiver (bsdtar)|on this machine.][ OK ]"));
        return;
    }
    char dir[PBUF], stem[NAME_MAX + 1], zip[PBUF + NAME_MAX + 16];
    bare(dir, sizeof(dir), w->path);
    snprintf(stem, sizeof(stem), "%s", want == 1 ? w->it[first].name : _("Archive"));
    snprintf(zip, sizeof(zip), "%s/%s.zip", dir, stem);
    for (int n = 2; !access(zip, F_OK) && n < 1000; n++)
        snprintf(zip, sizeof(zip), "%s/%s %d.zip", dir, stem, n);
    const char **argv = calloc((size_t)want + 10, sizeof(*argv));
    if (!argv)
        return;
    int a = 0;
    argv[a++] = "bsdtar";
    argv[a++] = "-a";                               /* the format the name says: zip */
    argv[a++] = "-c";
    argv[a++] = "-f";
    argv[a++] = zip;
    argv[a++] = "-C";
    argv[a++] = dir;
    argv[a++] = "--";
    for (int k = 0; k < w->n; k++)
        if (w->it[k].sel && w->it[k].kind != ICON_TRASH && w->it[k].kind != ICON_TRASHFUL && !IS_VOL(&w->it[k]))
            argv[a++] = w->it[k].name;
    argv[a] = NULL;
    graf_mouse(BUSYBEE, NULL);
    int st = -1;
    pid_t pid = fork();
    if (pid == 0) {
        int fd = open("/dev/null", O_RDWR);
        if (fd >= 0)
            dup2(fd, 0);
        execv(BSDTAR, (char *const *)argv);
        _exit(127);
    }
    if (pid > 0)
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
            ;
    graf_mouse(ARROW, NULL);
    free(argv);
    int ok = pid > 0 && WIFEXITED(st) && WEXITSTATUS(st) == 0;
    printf("DESKTOP: compressed %d into %s: %s\n", want, zip, ok ? "ok" : "failed");
    fflush(stdout);
    if (!ok) {
        unlink(zip);
        form_alert(1, _("[1][The archive was not made.][ OK ]"));
        return;
    }
    refresh_all();
}

/* File > Shut down: every program ended by GEM.PRG, then the computer switched off (MultiTOS's complete shutdown;
 * gem/server/gem.c: Shutdown(SHUT_POWER)) */
/* N11c (D22): File > Log out -- every program ended, GEM.PRG too (shel_write's partial shutdown); sessiond shows
 * the login form again */
static void log_out(void)
{
    if (form_alert(1, _("[2][Log out?|Every program is ended.][Cancel|Log out]")) != 2)
        return;
    printf("DESKTOP: log out\n");
    fflush(stdout);
    shel_write(SHW_SHUTDOWN, 1, 0, "", "");
}

static void shut_down(void)
{
    if (form_alert(1, _("[2][Shut down?|Every program is ended,|then the computer is|switched off.][Cancel|Shut down]")) != 2)
        return;
    printf("DESKTOP: shut down\n");
    fflush(stdout);
    shel_write(SHW_SHUTDOWN, 2, 0, "", "");
}

/* View: the windows' files as icons or as text, sorted by name, type, size or date, or not; sized to fit */
static void set_view(int text)
{
    view_text = text;
    view_marks();
    refresh_all();
    deskinf_write();
    if (T && top_fw())
        note_win(top_fw());                         /* the shared block is the top window's, as the gate reads it */
    printf("DESKTOP: view %s\n", text ? "text" : "icons");
    fflush(stdout);
}

static void set_sort(int key, int none)
{
    sort_key = key;
    prefs.nosort = none;
    view_marks();
    refresh_all();
    deskinf_write();
    if (T && top_fw())
        note_win(top_fw());
    printf("DESKTOP: sorted by %s\n", none ? "nothing" : key == SORT_NAME ? "name" : key == SORT_TYPE ? "type"
                                             : key == SORT_SIZE ? "size" : "date");
    fflush(stdout);
}

static void set_fit(void)
{
    prefs.fit = !prefs.fit;
    view_marks();
    refresh_all();
    deskinf_write();
    printf("DESKTOP: size to fit %s\n", prefs.fit ? "on" : "off");
    fflush(stdout);
}

static void menu_chosen(short title, short item)
{
    struct fwin *w = top_fw();
    if (T) {
        printf("DESKTOP: menu item %d chosen\n", item);
        fflush(stdout);
    }
    if (title >= 0)
        menu_tnormal(menu, title, 1);               /* the title normal before a dialog draws over it */
    switch (item) {
    case I_ABOUT:
        about();
        break;
    case I_SYSINFO:
        system_info();
        break;
    case I_OPEN:
    case I_SHOWC:                                   /* a bundle opened as a folder (C12) */
        for (int k = 0; k < nd; k++)
            if (dicons[k].sel) {
                open_item(NULL, &dicons[k], item == I_SHOWC);
                break;
            }
        if (w)
            for (int k = 0; k < w->n; k++)
                if (w->it[k].sel) {
                    open_item(w, &w->it[k], item == I_SHOWC);
                    break;
                }
        break;
    case I_INFO:
        item_info();
        break;
    case I_SEARCH:
        search_files();
        break;
    case I_FINDALL:                                 /* X25b: Find.gbx, libpim's one search (apps/find) */
        start_prog("/Applications/Find.gbx/Find.prg", "");
        break;
    case I_COMPRESS:
        compress_items();
        break;
    case I_HATARI: {                                /* X15c: the selected Atari disk or program, in Hatari */
        const struct item *sel = NULL;
        for (int k = 0; k < nd && !sel; k++)
            if (dicons[k].sel)
                sel = &dicons[k];
        for (int k = 0; w && k < w->n && !sel; k++)
            if (w->it[k].sel)
                sel = &w->it[k];
        if (sel)
            hatari_run(sel);
        else
            form_alert(1, _("[1][Select an Atari disk or|program first.][ OK ]"));
        break;
    }
    case I_NEWF:
        new_folder();
        break;
    case I_CLOSE:
        if (w)
            fw_up(w);
        break;
    case I_CLOSEW:
        if (w)
            fw_close(w);
        break;
    case I_CYCLE:
        cycle_windows();
        break;
    case I_SELALL:
        select_all();
        break;
    case I_MASK:
        set_mask();
        break;
    case I_DELETE:
        delete_items();
        break;
    case I_COMMANDS:
        open_console();
        break;
    case I_LOGOUT:
        log_out();
        break;
    case I_SHUTDOWN:
        shut_down();
        break;
    case I_EMPTY:
        empty_trash();
        break;
    case I_VICONS:
        set_view(0);
        break;
    case I_VTEXT:
        set_view(1);
        break;
    case I_BYNAME:
        set_sort(SORT_NAME, 0);
        break;
    case I_BYTYPE:
        set_sort(SORT_TYPE, 0);
        break;
    case I_BYSIZE:
        set_sort(SORT_SIZE, 0);
        break;
    case I_BYDATE:
        set_sort(SORT_DATE, 0);
        break;
    case I_NOSORT:
        set_sort(sort_key, 1);
        break;
    case I_FIT:
        set_fit();
        break;
    case I_BACKGRND:
        appearance();
        break;
    case I_PREFS:
        settings_page(SC_DESKTOP);
        break;
    case I_IICON:
        install_icon();
        break;
    case I_IAPP:
        install_app();
        break;
    case I_IDEV:
        install_devices();
        break;
    case I_RICON:
        remove_icons();
        break;
    case I_CONFIG:
        desk_config();
        break;
    case I_READINF:
        read_inf();
        break;
    case I_SAVE:
        save_desktop();
        break;
    case I_RES:
        settings_page(SC_SCREEN);
        break;
    }
}

/* a key the menus show: ^W, Delete, and Alt with a letter -- the same as choosing the item */
void desk_key(short key, short ks)
{
    unsigned char c = (unsigned char)(key & 0xFF), scan = (unsigned char)((key >> 8) & 0xFF);
    short item = -1;
    if (c == 0x17)
        item = I_CLOSEW;
    else if (scan == 0x53 && !(ks & 8))                 /* Delete */
        item = I_DELETE;
    else if (ks & 8) {                                  /* Alt */
        switch (scan) {
        case 0x17: item = I_INFO; break;                /* I */
        case 0x1F: item = I_VICONS; break;              /* S */
        case 0x2D: item = I_VTEXT; break;               /* X */
        case 0x31: item = I_BYNAME; break;              /* N */
        case 0x14: item = I_BYDATE; break;              /* T */
        case 0x2C: item = I_BYSIZE; break;              /* Z */
        case 0x19: item = I_BYTYPE; break;              /* P */
        case 0x2E: item = I_COMMANDS; break;            /* C */
        }
    }
    if (item >= 0) {
        menu_chosen(-1, item);
        return;
    }
    /* F1-F10, Shift+F1-F10 as F11-F20: the application installed with that key (C9b5d2) */
    int fk = scan >= 0x3B && scan <= 0x44 ? scan - 0x3B + 1 : scan >= 0x54 && scan <= 0x5D ? scan - 0x54 + 11 : 0;
    for (int k = 0; fk && k < nnodes; k++)
        if (is_app_node(&nodes[k]) && nodes[k].funkey == fk) {
            printf("DESKTOP: F%d: %s\n", fk, nodes[k].appl);
            fflush(stdout);
            start_prog(nodes[k].appl, "");
            return;
        }
}

/* the program of a running application whose AES name is aes: a bundle's in /Applications, or
 * /Applications/NAME/NAME.PRG; "" none */
static void prog_of_aes(const char *aes, char *out, size_t n)
{
    static const char *const tops[] = { AI_APPS, "/Applications" };
    out[0] = 0;
    for (int t = 0; t < 2 && !out[0]; t++) {
        DIR *d = opendir(tops[t]);
        struct dirent *e;
        while (d && !out[0] && (e = readdir(d))) {
            char b[PBUF], prg[PBUF], a[9];
            if (e->d_name[0] == '.')
                continue;
            join(b, sizeof(b), tops[t], "/", e->d_name);
            if (!ai_is_bundle(b, prg, sizeof(prg)))
                snprintf(prg, sizeof(prg), "%s/%s.PRG", b, e->d_name);
            aes_name(prg, a);
            if (!strcmp(a, aes) && !access(prg, F_OK))
                snprintf(out, n, "%s", prg);
        }
        if (d)
            closedir(d);
    }
}

/* the applications running looked at (appl_search's: not the Desktop, an accessory or the system's): a dot
 * under each kept one; the others' icons after them, there while they run (a Mac's dock) */
void dock_marks(void)
{
    static char acc[16][9];                     /* the desk accessories found (CALC.PRG): passed over */
    static int nacc;
    char now[MAXDOCK][9];
    int nnow = 0, changed = 0;
    char nm[16];
    short type, id;
    for (short r = appl_search(APP_FIRST, nm, &type, &id); r && nnow < MAXDOCK;
         r = appl_search(APP_NEXT, nm, &type, &id)) {
        nm[8] = 0;
        if (id == ap || (type & (APP_SYSTEM | APP_ACCESSORY)))
            continue;
        int skip = 0;
        for (int j = 0; j < nacc && !skip; j++)
            skip = !strcmp(acc[j], nm);
        if (!skip)
            snprintf(now[nnow++], 9, "%-8.8s", nm);
    }
    for (int k = 1; k < nkept; k++) {
        int r = 0;
        for (int j = 0; j < nnow && !r; j++)
            r = dock[k].aes[0] && !strcmp(now[j], dock[k].aes);
        changed |= r != dock[k].running;
        dock[k].running = r;
    }
    /* the others: those still running in the order they came, then the new */
    int again = 0, nnew = 0;
    static char keep_aes[MAXDOCK][9], keep_prog[MAXDOCK][PBUF];
    for (int j = 0; j < nrun; j++) {
        int still = 0;
        for (int i = 0; i < nnow && !still; i++)
            still = !strcmp(now[i], run[j].aes);
        if (still) {
            snprintf(keep_aes[nnew], 9, "%s", run[j].aes);
            snprintf(keep_prog[nnew], PBUF, "%s", run[j].prog);
            nnew++;
        } else
            again = 1;
    }
    for (int i = 0; i < nnow && nnew < MAXDOCK; i++) {
        int known = 0;
        for (int k = 1; k < nkept && !known; k++)
            known = dock[k].aes[0] && !strcmp(now[i], dock[k].aes);
        for (int j = 0; j < nnew && !known; j++)
            known = !strcmp(now[i], keep_aes[j]);
        if (known)
            continue;
        snprintf(keep_aes[nnew], 9, "%s", now[i]);
        prog_of_aes(now[i], keep_prog[nnew], PBUF);
        char dir[PBUF], prg[PBUF];
        snprintf(dir, sizeof(dir), "%s", keep_prog[nnew]);
        char *cut = strrchr(dir, '/');
        struct ai_inf inf;
        if (cut && (*cut = 0, ai_is_bundle(dir, prg, sizeof(prg))) && ai_inf_read(dir, NULL, &inf) >= 0 &&
            !strcasecmp(inf.kind, "accessory")) {
            if (nacc < 16)                      /* GEM.PRG's, as GEM's desk accessories: not the dock's */
                snprintf(acc[nacc++], 9, "%s", now[i]);
            continue;
        }
        nnew++;
        again = 1;
    }
    if (again) {
        nrun = nnew;
        for (int j = 0; j < nrun; j++) {
            snprintf(run[j].aes, sizeof(run[j].aes), "%s", keep_aes[j]);
            snprintf(run[j].prog, sizeof(run[j].prog), "%s", keep_prog[j]);
        }
        int was = nkept;
        show_label(-1);
        dock_layout();
        for (int k = 1; k < was && k < nkept; k++) {     /* the kept ones' dots, as just found */
            int r = 0;
            for (int j = 0; j < nnow && !r; j++)
                r = dock[k].aes[0] && !strcmp(now[j], dock[k].aes);
            dock[k].running = r;
        }
        desk_draw(dockr, 1);
    } else if (changed)
        desk_draw(panel, 1);
    if (T)
        for (int k = 0; k < ndock && k < 8; k++)
            T->dock_running[k] = dock[k].running;
}

/* ---- the messages -------------------------------------------------------------------- */

void message(short *m)
{
    GRECT r = { m[4], m[5], m[6], m[7] };
    struct fwin *w = fw_of(m[3]);
    switch (m[0]) {
    case MN_SELECTED:
        menu_chosen(m[3], m[4]);
        break;
    case AP_LANG:                       /* the language chosen again (D105): its AES set LANG; its words now */
        menu_words();
        menu_make();
        printf("DESKTOP: language %s: \"%s\", \"%s\"\n", getenv("LANG") ? getenv("LANG") : "C", _("File"),
               dgettext("aes", "Cancel"));      /* its catalogue's word and the AES's (N8d's gate) */
        fflush(stdout);
        refresh_all();                  /* the trash's name */
        dock_layout();                  /* the dock's names: the Desktop's, the console's, the bundles' */
        dock_marks();
        note_desk();
        desk_draw((GRECT){ 0, work.g_y, sw, (short)(sh - work.g_y) }, 1);    /* the ground first: no old label */
        if (set_dlg) {                  /* Settings in it too: made again, where it was */
            settings_close();
            settings();
        }
        printf("DESKTOP: language %s: the menu bar, the desktop and Settings in it\n", getenv("LANG"));
        fflush(stdout);
        if (T)
            T->lang_changes++;
        break;
    case AP_THEME:                      /* the appearance chosen again: its icons too (D100) */
        if (look()->icons[0] && strcmp(icon_theme, look()->icons)) {
            icons_load(look()->icons);
            form_dial(FMD_FINISH, 0, 0, 0, 0, work.g_x, work.g_y, work.g_w, work.g_h);
        }
        break;
    case WM_REDRAW:
        if (m[3] == 0) {
            desk_draw(r, 0);
            if (T)
                T->redraws++;
        } else if (w) {
            fw_redraw(w, r);
        }
        break;
    case WM_TOPPED:
        if (w) {
            wind_set(w->h, WF_TOP, 0, 0, 0, 0);
            topped(w->h);
            note_win(w);
        }
        break;
    case WM_ONTOP:
        if (w) {
            topped(w->h);
            note_win(w);
        }
        break;
    case WM_CLOSED:
        if (w)
            fw_up(w);
        break;
    case WM_FULLED:
        if (w) {
            GRECT c;
            if (w->full)
                wind_get(w->h, WF_PREVXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
            else
                wind_get(w->h, WF_FULLXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
            w->full = !w->full;
            wind_set(w->h, WF_CURRXYWH, c.g_x, c.g_y, c.g_w, c.g_h);
            fw_layout(w);
            fw_redraw_all(w);
            if (T)
                T->fulled++;
            note_win(w);
        }
        break;
    case WM_SIZED:
    case WM_MOVED:
        if (w) {
            if (r.g_w < 120)
                r.g_w = 120;
            if (r.g_h < 100)
                r.g_h = 100;
            wind_set(w->h, WF_CURRXYWH, r.g_x, r.g_y, r.g_w, r.g_h);
            w->full = 0;
            fw_layout(w);
            if (m[0] == WM_SIZED)
                fw_redraw_all(w);
            note_win(w);
        }
        break;
    case WM_ARROWED:
        if (w) {
            GRECT wk;
            wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
            int page = wk.g_h / wcell_h() > 0 ? wk.g_h / wcell_h() : 1;
            fw_scroll(w, m[4] == WA_UPPAGE ? -page : m[4] == WA_DNPAGE ? page : m[4] == WA_UPLINE ? -1 : 1);
        }
        break;
    case WM_VSLID:
        if (w) {
            GRECT wk;
            wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
            int shown = wk.g_h / wcell_h() > 0 ? wk.g_h / wcell_h() : 1;
            int to = w->rows > shown ? (int)((long)m[4] * (w->rows - shown) / 1000) : 0;
            fw_scroll(w, to - w->top);
        }
        break;
    }
}
