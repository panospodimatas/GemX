/* GemBSD -- the Desktop's Settings, Users (N11c, D22): included by deskset.c after printers.inc.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The machine's people (the accounts from uid 1000, as getpwent and /etc/group say), the admins
 * marked; one chosen.  Add makes a person of the name typed (their password asked, shown as stars),
 * an admin when Admin is ticked; Remove ends a person's account and their home (asked first);
 * Password sets a new one; Admin yes / no puts the person in wheel or out.  Each is the account
 * tool's, run by admind as root, asked of an admin (deskadm.c).
 */
#include <grp.h>
#include <pwd.h>

#define USR_ROWS 6

static short st_usr[USR_ROWS], st_usr_name, st_usr_add, st_usr_rm, st_usr_pw, st_usr_adm, st_usr_noadm;
static TEDINFO st_usr_ted[USR_ROWS], st_usr_name_ted;
static char st_usr_s[USR_ROWS][80], st_usr_n[USR_ROWS][32], st_usr_text[17], st_usr_tmpl[17], st_usr_valid[17];
static char st_usr_note[160];
static int usr_n, usr_sel;

static int usr_is_admin(const char *name)
{
    struct group *g = getgrnam("wheel");
    for (char **m = g ? g->gr_mem : NULL; m && *m; m++)
        if (!strcmp(*m, name))
            return 1;
    return 0;
}

static void usr_texts(void)
{
    struct passwd *p;
    usr_n = 0;
    setpwent();
    while ((p = getpwent()) != NULL && usr_n < USR_ROWS) {
        if (p->pw_uid < 1000 || p->pw_uid > 29999)
            continue;
        snprintf(st_usr_n[usr_n], sizeof(st_usr_n[0]), "%s", p->pw_name);
        char real[48];
        snprintf(real, sizeof(real), "%s", p->pw_gecos ? p->pw_gecos : "");
        char *comma = strchr(real, ',');
        if (comma)
            *comma = 0;
        snprintf(st_usr_s[usr_n], sizeof(st_usr_s[0]), " %-16s %-24s %s", p->pw_name, real,
                 usr_is_admin(p->pw_name) ? _("admin") : "");
        usr_n++;
    }
    endpwent();
    for (int k = usr_n; k < USR_ROWS; k++)
        st_usr_s[k][0] = st_usr_n[k][0] = 0;
    if (usr_sel >= usr_n)
        usr_sel = 0;
    for (int k = 0; k < USR_ROWS; k++)
        if (k == usr_sel && k < usr_n)
            st[st_usr[k]].ob_state |= OS_SELECTED;
        else
            st[st_usr[k]].ob_state &= (unsigned short)~OS_SELECTED;
}

static void usr_page(short pg, short pw)
{
    static char s_head[96], s_name[32], s_add[32], s_rm[32], s_pw[32], s_adm[32], s_noadm[32];
    snprintf(s_head, sizeof(s_head), "%s", _("The people of this machine"));
    snprintf(s_name, sizeof(s_name), "%s", _("Name:"));
    snprintf(s_add, sizeof(s_add), "%s", _("Add\xE2\x80\xA6"));
    snprintf(s_rm, sizeof(s_rm), "%s", _("Remove"));
    snprintf(s_pw, sizeof(s_pw), "%s", _("Password\xE2\x80\xA6"));
    snprintf(s_adm, sizeof(s_adm), "%s", _("Make admin"));
    snprintf(s_noadm, sizeof(s_noadm), "%s", _("Not admin"));
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = s_head }, 0, 2, pw, 18);
    short list = st_add(pg, G_BOX, 0, 0, (OBSPEC){ .index = (1L << 16) | 0x1170 }, 0, 22, pw, USR_ROWS * 18 + 2);
    for (int k = 0; k < USR_ROWS; k++) {
        ted(&st_usr_ted[k], st_usr_s[k], 0x01F0, 0);
        st_usr[k] = st_add(list, G_BOXTEXT, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, 0,
                           (OBSPEC){ .tedinfo = &st_usr_ted[k] }, 1, (short)(1 + k * 18), (short)(pw - 2), 18);
    }
    short by = (short)(30 + USR_ROWS * 18);
    st_usr_rm = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_rm }, 0, by, 96, 24);
    st_usr_pw = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_pw }, 104, by, 112, 24);
    st_usr_adm = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_adm }, 224, by, 112,
                        24);
    st_usr_noadm = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_noadm }, 344, by,
                          104, 24);
    by += 36;
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = s_name }, 0, (short)(by + 2), 64, 18);
    memset(st_usr_text, 0, sizeof(st_usr_text));
    memset(st_usr_tmpl, '_', 16);
    st_usr_tmpl[16] = 0;
    memset(st_usr_valid, 'X', 16);
    st_usr_valid[16] = 0;
    st_usr_name_ted = (TEDINFO){ st_usr_text, st_usr_tmpl, st_usr_valid, 3, 0, 0, 0x1180, 0, 1, 17, 17 };
    st_usr_name = st_add(pg, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_usr_name_ted }, 72, by, 170, 20);
    st_usr_add = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_add }, 252, (short)(by - 2),
                        96, 24);
    by += 32;
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = st_usr_note }, 0, by, pw, 18);
    usr_texts();
}

/* the account tool's ACCOUNT action through admind: 1 done (the list read again), 0 not (said) */
static int usr_account(const char *why, const char *args, const char *pw)
{
    char action[160], out[1024];
    snprintf(action, sizeof(action), "ACCOUNT %s", args);
    char line[130];
    snprintf(line, sizeof(line), "%s\n", pw ? pw : "");           /* the password: the tool's input's first line */
    int r = admin_do(why, action, line, strlen(line), out, sizeof(out));
    explicit_memset(line, 0, sizeof(line));
    if (r == 0)
        snprintf(st_usr_note, sizeof(st_usr_note), "%.150s", out);
    else if (r > 0)
        snprintf(st_usr_note, sizeof(st_usr_note), _("Not done: %.130s"), out[0] ? out : "?");
    char *nl = strchr(st_usr_note, '\n');
    if (nl)
        *nl = 0;
    usr_texts();
    printf("DESKTOP: users: %s: %d\n", args, r);
    fflush(stdout);
    return r == 0;
}

static int usr_click(short obj)
{
    for (int k = 0; k < USR_ROWS; k++)
        if (obj == st_usr[k]) {
            if (k < usr_n)
                usr_sel = k;
            usr_texts();
            set_redraw(st_page[SC_USERS]);
            return 1;
        }
    const char *who = usr_sel < usr_n ? st_usr_n[usr_sel] : "";
    char args[96], pw[128], a[200];
    if (obj == st_usr_add) {
        char name[17];
        snprintf(name, sizeof(name), "%s", st_usr_text);
        for (size_t n = strlen(name); n && name[n - 1] == ' ';)
            name[--n] = 0;
        st[obj].ob_state &= (unsigned short)~OS_SELECTED;
        if (name[0] && password_ask(_("for the new person"), pw, sizeof(pw))) {
            snprintf(args, sizeof(args), "add %s", name);
            if (usr_account(_("to add a person"), args, pw))
                memset(st_usr_text, 0, sizeof(st_usr_text));
            explicit_memset(pw, 0, sizeof(pw));
        }
    } else if (obj == st_usr_rm && who[0]) {
        st[obj].ob_state &= (unsigned short)~OS_SELECTED;
        snprintf(a, sizeof(a), _("[2][Remove %.20s?|Their home and files|are deleted.][Cancel|Remove]"), who);
        if (form_alert(1, a) == 2) {
            snprintf(args, sizeof(args), "remove %s", who);
            usr_account(_("to remove a person"), args, NULL);
        }
    } else if (obj == st_usr_pw && who[0]) {
        st[obj].ob_state &= (unsigned short)~OS_SELECTED;
        if (password_ask(_("the new password"), pw, sizeof(pw))) {
            snprintf(args, sizeof(args), "password %s", who);
            usr_account(_("to set a password"), args, pw);
            explicit_memset(pw, 0, sizeof(pw));
        }
    } else if ((obj == st_usr_adm || obj == st_usr_noadm) && who[0]) {
        st[obj].ob_state &= (unsigned short)~OS_SELECTED;
        snprintf(args, sizeof(args), "admin %s %s", who, obj == st_usr_adm ? "yes" : "no");
        usr_account(_("to change who is an admin"), args, NULL);
    } else
        return 0;
    set_redraw(st_page[SC_USERS]);
    return 1;
}
