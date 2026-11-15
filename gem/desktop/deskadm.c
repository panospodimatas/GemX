/* deskadm.c - the Desktop's admin password: the machine's settings and installs through admind (N11c, D22)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The machine's settings (/var/db/gem), applications (/usr/local/apps) and accounts are root's: the
 * Desktop's Settings pages, its installs and its Users page ask an admin's name and password here -- a
 * small dialog, the person's own name first, the password shown as stars -- and send the change to
 * admind (gem/desktop/appinst/adminreq.c).  What was typed is kept until admin_forget() (the Settings
 * dialog closed), so that one change of several lines asks once; a refusal forgets it.  The same
 * dialog without a name asks a new person's password (the Users page).
 */
#include <pwd.h>
#include "desktop_i.h"
#include "adminreq.h"

static char a_name[32], a_pw[128];
static int a_known;

void admin_forget(void)
{
    explicit_memset(a_pw, 0, sizeof(a_pw));
    a_known = 0;
}

enum { A_ROOT, A_TITLE, A_WHY, A_NLABEL, A_NAME, A_PLABEL, A_PW, A_OK, A_CANCEL, A_N };

/* the dialog: a title, why, a name (none: name NULL) and a password; 1 given, 0 cancelled */
static int dialog(const char *title, const char *why, char *name, size_t nn, char *pw, size_t pn)
{
    static OBJECT t[A_N];
    static TEDINFO te_name, te_pw;
    static char shown_name[34], stars[40], why_s[64], title_s[64];
    snprintf(why_s, sizeof(why_s), "%.63s", why);
    snprintf(title_s, sizeof(title_s), "%.63s", title);
    pw[0] = 0;
    short w = 320, ch = 16;
    t[A_ROOT] = (OBJECT){ -1, A_TITLE, A_CANCEL, G_BOX, 0, 0, { .index = 0x00021170L }, 0, 0, w, 168 };
    t[A_TITLE] = (OBJECT){ A_WHY, -1, -1, G_STRING, 0, 0, { .free_string = title_s }, 16, 10, 288, ch };
    t[A_WHY] = (OBJECT){ A_NLABEL, -1, -1, G_STRING, 0, 0, { .free_string = why_s }, 16, 30, 288, ch };
    t[A_NLABEL] = (OBJECT){ A_NAME, -1, -1, G_STRING, name ? 0 : OF_HIDETREE, 0,
                            { .free_string = (char *)_("Name:") }, 16, 60, 90, ch };
    te_name = (TEDINFO){ shown_name, (char *)"", (char *)"", IBM, 0, TE_LEFT, 0x1180, 0, -1, sizeof(shown_name), 1 };
    t[A_NAME] = (OBJECT){ A_PLABEL, -1, -1, G_BOXTEXT, name ? 0 : OF_HIDETREE, 0, { .tedinfo = &te_name }, 110, 58,
                          194, ch + 4 };
    t[A_PLABEL] = (OBJECT){ A_PW, -1, -1, G_STRING, 0, 0, { .free_string = (char *)_("Password:") }, 16, 90, 90, ch };
    te_pw = (TEDINFO){ stars, (char *)"", (char *)"", IBM, 0, TE_LEFT, 0x1180, 0, -1, sizeof(stars), 1 };
    t[A_PW] = (OBJECT){ A_OK, -1, -1, G_BOXTEXT, 0, 0, { .tedinfo = &te_pw }, 110, 88, 194, ch + 4 };
    t[A_OK] = (OBJECT){ A_CANCEL, -1, -1, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, 0,
                        { .free_string = (char *)_("OK") }, 184, 128, 120, ch + 6 };
    t[A_CANCEL] = (OBJECT){ A_ROOT, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, 0,
                            { .free_string = (char *)_("Cancel") }, 16, 128, 120, ch + 6 };
    short x, y, ww, hh;
    form_center(t, &x, &y, &ww, &hh);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, ww, hh);
    int field = A_PW, done = 0, said = 0;
    for (;;) {
        snprintf(shown_name, sizeof(shown_name), "%s%s", name ? name : "", field == A_NAME ? "_" : "");
        size_t n = strlen(pw), m = n < sizeof(stars) - 2 ? n : sizeof(stars) - 2;
        memset(stars, '*', m);
        stars[m] = 0;
        if (field == A_PW)
            strcat(stars, "_");
        objc_draw(t, A_ROOT, 8, x, y, ww, hh);
        if (done)
            break;
        if (!said++) {
            printf("DESKTOP: password asked (%s) at %d,%d, OK at %d,%d\n", why, x + t[A_PW].ob_x + 20,
                   y + t[A_PW].ob_y + 10, x + t[A_OK].ob_x + 60, y + t[A_OK].ob_y + 11);
            fflush(stdout);
        }
        short msgb[8], mx, my, bt, ks, key, cl;
        int ev = evnt_multi(MU_KEYBD | MU_BUTTON, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msgb, 0, &mx, &my, &bt, &ks,
                            &key, &cl);
        char *buf = field == A_NAME ? name : pw;
        size_t cap = field == A_NAME ? nn : pn;
        if (ev & MU_KEYBD) {
            int ascii = key & 0xFF;
            if (ascii == '\r' || ascii == '\n')
                done = 1;
            else if (ascii == 27)
                done = -1;
            else if (ascii == '\t' && name)
                field = field == A_PW ? A_NAME : A_PW;
            else if (ascii == 8 && buf[0])
                buf[strlen(buf) - 1] = 0;
            else if (ascii >= 0x20 && ascii < 0x7F && strlen(buf) + 1 < cap) {
                size_t l = strlen(buf);
                buf[l] = (char)ascii;
                buf[l + 1] = 0;
            }
        }
        if (ev & MU_BUTTON) {
            short o = objc_find(t, A_ROOT, 8, mx, my);
            if (o == A_OK)
                done = 1;
            else if (o == A_CANCEL)
                done = -1;
            else if ((o == A_NAME && name) || o == A_PW)
                field = o;
        }
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, ww, hh);
    if (done < 0)
        explicit_memset(pw, 0, pn);
    return done > 0;
}

/* a new password asked (no name: the Users page's): 1 given, 0 cancelled */
int password_ask(const char *why, char *pw, size_t pn)
{
    return dialog(_("A password"), why, NULL, 0, pw, pn);
}

/* action asked of admind as an admin (asked for once): its code, -1 refused or cancelled (said), -2 no helper */
int admin_do(const char *why, const char *action, const void *data, size_t len, char *out, size_t on)
{
    char reason[16384];
    if (!a_known) {
        char name[32], pw[128];
        snprintf(name, sizeof(name), "%s", a_name[0] ? a_name : getenv("USER") ? getenv("USER") : "");
        if (!dialog(_("An admin's password"), why, name, sizeof(name), pw, sizeof(pw)))
            return -1;
        snprintf(a_name, sizeof(a_name), "%s", name);
        snprintf(a_pw, sizeof(a_pw), "%s", pw);
        explicit_memset(pw, 0, sizeof(pw));
        a_known = 1;
    }
    int r = admin_request(a_name, a_pw, action, data, len, out ? out : reason, out ? on : sizeof(reason));
    printf("DESKTOP: admin %s: %d\n", action, r);
    fflush(stdout);
    if (r < 0) {
        char a[300];
        admin_forget();
        snprintf(a, sizeof(a), _("[1][Not changed:|%.120s][ OK ]"), out ? out : reason);
        form_alert(1, a);
    }
    return r;
}
