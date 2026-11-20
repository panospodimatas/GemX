/* login.c - GemX's login form, LOGIN.PRG (X5; the NetBSD edition's N11c, D22)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Run by sessiond as GEM.PRG /X LOGIN.PRG, as _gem (no rights of its own): the people of the machine
 * (the accounts from uid 1000, their real names) as buttons, one chosen; a password typed into the
 * field, shown as stars; Log in (Return) asks sessiond on /run/session.sock ("LOGIN name",
 * the password, a line each) and ends when it answers OK -- GEM.PRG /X ends with it and sessiond
 * starts the person's session.  Restart and Shut down ask sessiond too.  The keys: Tab and the
 * arrows choose the person, Backspace and Esc edit the field.  Its lines on its output (LOGIN: ...)
 * say where things are, for the gates.
 */
#include <errno.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "aes.h"

#define SOCK    "/run/session.sock"
#define MAXP    8
#define BW      280                         /* a person's button's width */

enum { O_ROOT, O_TITLE, O_HINT, O_P0 };     /* then the people, the field's label, the field, the message,
                                             * Log in, Restart, Shut down */
static OBJECT tree[O_P0 + MAXP + 6];
static TEDINFO te_title, te_field, te_msg;
static char names[MAXP][32], labels[MAXP][64], stars[40], msg[80], title[] = "GemX";
static char pw[128];
static int npeople, chosen, o_label, o_field, o_msg, o_login, o_restart, o_shut, last;

static void people(void)
{
    struct passwd *p;
    setpwent();
    while ((p = getpwent()) != NULL && npeople < MAXP) {
        if (p->pw_uid < 1000 || p->pw_uid > 29999)
            continue;
        snprintf(names[npeople], sizeof(names[0]), "%s", p->pw_name);
        snprintf(labels[npeople], sizeof(labels[0]), "%s", p->pw_gecos && *p->pw_gecos ? p->pw_gecos : p->pw_name);
        char *comma = strchr(labels[npeople], ',');
        if (comma)
            *comma = 0;
        npeople++;
    }
    endpwent();
}

static void build(short sw, short sh)
{
    short ch = 16, y = 12;
    int k = 0;
    short w = BW + 40;
    tree[O_ROOT] = (OBJECT){ -1, O_TITLE, 0, G_BOX, 0, 0, { .index = 0x00021170L }, 0, 0, w, 0 };
    te_title = (TEDINFO){ title, (char *)"", (char *)"", IBM, 0, TE_CNTR, 0x1180, 0, 0, sizeof(title), 1 };
    tree[O_TITLE] = (OBJECT){ O_HINT, -1, -1, G_TEXT, 0, 0, { .tedinfo = &te_title }, 20, y, BW, ch };
    y += ch + 6;
    tree[O_HINT] = (OBJECT){ O_P0, -1, -1, G_STRING, 0, 0, { .free_string = (char *)"Who are you?" }, 20, y, BW, ch };
    y += ch + 6;
    for (k = 0; k < npeople; k++) {
        tree[O_P0 + k] = (OBJECT){ (short)(O_P0 + k + 1), -1, -1, G_BUTTON, OF_SELECTABLE | OF_RBUTTON,
                                   k == chosen ? OS_SELECTED : 0, { .free_string = labels[k] }, 20, y, BW, ch + 4 };
        y += ch + 10;
    }
    k = O_P0 + npeople;
    o_label = k++;
    o_field = k++;
    o_msg = k++;
    o_login = k++;
    o_restart = k++;
    o_shut = k++;
    last = o_shut;
    y += 4;
    tree[o_label] = (OBJECT){ (short)o_field, -1, -1, G_STRING, 0, 0, { .free_string = (char *)"Password:" }, 20, y,
                              90, ch };
    te_field = (TEDINFO){ stars, (char *)"", (char *)"", IBM, 0, TE_LEFT, 0x1180, 0, -1, sizeof(stars), 1 };
    tree[o_field] = (OBJECT){ (short)o_msg, -1, -1, G_BOXTEXT, 0, 0, { .tedinfo = &te_field }, 112, (short)(y - 2),
                              (short)(BW - 92), ch + 4 };
    y += ch + 12;
    te_msg = (TEDINFO){ msg, (char *)"", (char *)"", SMALL, 0, TE_CNTR, 0x1180, 0, 0, sizeof(msg), 1 };
    tree[o_msg] = (OBJECT){ (short)o_login, -1, -1, G_TEXT, 0, 0, { .tedinfo = &te_msg }, 20, y, BW, ch };
    y += ch + 8;
    short bw = (BW - 20) / 3;
    tree[o_login] = (OBJECT){ (short)o_restart, -1, -1, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, 0,
                              { .free_string = (char *)"Log in" }, 20, y, bw, ch + 6 };
    tree[o_restart] = (OBJECT){ (short)o_shut, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0,
                                { .free_string = (char *)"Restart" }, (short)(30 + bw), y, bw, ch + 6 };
    tree[o_shut] = (OBJECT){ O_ROOT, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, 0,
                             { .free_string = (char *)"Shut down" }, (short)(40 + 2 * bw), y, bw, ch + 6 };
    y += ch + 18;
    tree[O_ROOT].ob_tail = (short)last;
    tree[O_ROOT].ob_height = y;
    tree[O_ROOT].ob_x = (short)((sw - w) / 2);
    tree[O_ROOT].ob_y = (short)((sh - y) / 2);
}

static void draw(int obj)
{
    objc_draw(tree, (short)obj, 8, tree[O_ROOT].ob_x - 4, tree[O_ROOT].ob_y - 4, tree[O_ROOT].ob_width + 8,
              tree[O_ROOT].ob_height + 8);
}

static void at(const char *what, int obj)
{
    short x = tree[O_ROOT].ob_x + tree[obj].ob_x, y = tree[O_ROOT].ob_y + tree[obj].ob_y;
    printf("LOGIN: %s at %d,%d\n", what, x + tree[obj].ob_width / 2, y + tree[obj].ob_height / 2);
}

static void field_show(void)
{
    size_t n = strlen(pw);
    if (n > sizeof(stars) - 1)
        n = sizeof(stars) - 1;
    memset(stars, '*', n);
    stars[n] = 0;
    draw(o_field);
}

static void say(const char *m)
{
    snprintf(msg, sizeof(msg), "%s", m);
    draw(o_msg);
}

static void choose(int k)
{
    if (k < 0 || k >= npeople)
        return;
    tree[O_P0 + chosen].ob_state &= (unsigned short)~OS_SELECTED;
    draw(O_P0 + chosen);
    chosen = k;
    tree[O_P0 + chosen].ob_state |= OS_SELECTED;
    draw(O_P0 + chosen);
    printf("LOGIN: chosen %s\n", names[chosen]);
    fflush(stdout);
}

/* a request to sessiond; its answer's first line into ans */
static int ask(const char *req, char *ans, size_t n)
{
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", SOCK);
    if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        if (s >= 0)
            close(s);
        return -1;
    }
    size_t l = strlen(req);
    int ok = write(s, req, l) == (ssize_t)l;
    size_t k = 0;
    char c;
    while (ok && k + 1 < n && read(s, &c, 1) == 1 && c != '\n')
        ans[k++] = c;
    ans[k] = 0;
    close(s);
    return ok ? 0 : -1;
}

static int log_in(void)
{
    char req[256], ans[16];
    if (!npeople)
        return 0;
    say("Checking ...");
    snprintf(req, sizeof(req), "LOGIN %s\n%s\n", names[chosen], pw);
    int r = ask(req, ans, sizeof(ans));
    explicit_bzero(req, sizeof(req));
    explicit_bzero(pw, sizeof(pw));
    field_show();
    if (r == 0 && !strcmp(ans, "OK")) {
        printf("LOGIN: accepted %s\n", names[chosen]);
        fflush(stdout);
        return 1;
    }
    say(r ? "The login server does not answer." : "That password is not right.");
    printf("LOGIN: refused %s\n", names[chosen]);
    fflush(stdout);
    return 0;
}

int main(void)
{
    if (appl_init() < 0)
        return 1;
    short wx, wy, ww, wh;
    wind_get(0, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    people();
    build((short)(wx * 2 + ww), (short)(wy * 2 + wh));
    graf_mouse(ARROW, NULL);
    form_dial(FMD_START, 0, 0, 0, 0, tree[O_ROOT].ob_x - 4, tree[O_ROOT].ob_y - 4, tree[O_ROOT].ob_width + 8,
              tree[O_ROOT].ob_height + 8);
    draw(O_ROOT);
    printf("LOGIN: %d people\n", npeople);
    for (int k = 0; k < npeople; k++) {
        char w[64];
        snprintf(w, sizeof(w), "person %s", names[k]);
        at(w, O_P0 + k);
    }
    at("field", o_field);
    at("button login", o_login);
    at("button restart", o_restart);
    at("button shutdown", o_shut);
    fflush(stdout);
    if (!npeople)
        say("No one has an account here.");
    int done = 0;
    while (!done) {
        short msgb[8], mx, my, bt, ks, key, cl;
        int ev = evnt_multi(MU_KEYBD | MU_BUTTON, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msgb, 0, &mx, &my, &bt,
                            &ks, &key, &cl);
        if (ev & MU_KEYBD) {
            int ascii = key & 0xFF, scan = (key >> 8) & 0xFF;
            if (ascii == '\r' || ascii == '\n')
                done = log_in();
            else if (ascii == 8 && pw[0]) {
                pw[strlen(pw) - 1] = 0;
                field_show();
            } else if (ascii == 27) {
                explicit_bzero(pw, sizeof(pw));
                field_show();
            } else if (ascii == '\t' || scan == 0x50)
                choose((chosen + 1) % (npeople ? npeople : 1));
            else if (scan == 0x48)
                choose((chosen + npeople - 1) % (npeople ? npeople : 1));
            else if (ascii >= 0x20 && ascii < 0x7F && strlen(pw) + 1 < sizeof(pw)) {
                size_t n = strlen(pw);
                pw[n] = (char)ascii;
                pw[n + 1] = 0;
                field_show();
            }
        }
        if (ev & MU_BUTTON) {
            short o = objc_find(tree, O_ROOT, 8, mx, my);
            if (o >= O_P0 && o < O_P0 + npeople)
                choose(o - O_P0);
            else if (o == o_login)
                done = log_in();
            else if (o == o_restart || o == o_shut) {
                char ans[16];
                printf("LOGIN: %s\n", o == o_shut ? "shut down" : "restart");
                fflush(stdout);
                ask(o == o_shut ? "SHUTDOWN\n" : "RESTART\n", ans, sizeof(ans));
            }
        }
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, tree[O_ROOT].ob_x - 4, tree[O_ROOT].ob_y - 4, tree[O_ROOT].ob_width + 8,
              tree[O_ROOT].ob_height + 8);
    appl_exit();
    return 0;
}
