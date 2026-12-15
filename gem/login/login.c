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
 *
 * X28c: with no one on the machine yet (and not the live system), the Welcome form instead -- see welcome().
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

/* ---- the Welcome form (X28c) ------------------------------------------------------------------------
 * A machine with no one on it yet -- a Pi's card or a PC's disk written from GemX's image, no installer to ask
 * for the first person -- shows this instead: the first person's name and password (an admin), the language,
 * the keyboard and the time zone, and, where Data can grow (sysinstall grow -n, through sessiond), the choice to
 * give it the rest of the disk (on).  Start asks sessiond ("WELCOME name", the password, "locale keyboard zone
 * grow"), which makes the account, their LANG.INF and the machine's time zone, grows Data, and starts their
 * session. */

#define WW      440                         /* the form's width */
#define WL      110                         /* the labels' */

static const struct wloc { const char *loc, *name, *kbd, *zone; } wlocs[] = {
    { "en_US", "English (United States)", "US", "America/New_York" },
    { "en_GB", "English (United Kingdom)", "UK", "Europe/London" },
    { "el_GR", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC (\xCE\x95\xCE\xBB\xCE\xBB\xCE\xAC\xCE\xB4\xCE\xB1)", "GR", "Europe/Athens" },
    { "el_CY", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC (\xCE\x9A\xCF\x8D\xCF\x80\xCF\x81\xCE\xBF\xCF\x82)", "GR", "Asia/Nicosia" },
    { "de_DE", "Deutsch (Deutschland)", "DE", "Europe/Berlin" },
    { "de_AT", "Deutsch (\xC3\x96sterreich)", "DE", "Europe/Vienna" },
    { "de_CH", "Deutsch (Schweiz)", "SG", "Europe/Zurich" },
    { "fr_FR", "Fran\xC3\xA7" "ais (France)", "FR", "Europe/Paris" },
    { "fr_BE", "Fran\xC3\xA7" "ais (Belgique)", "BE", "Europe/Brussels" },
    { "fr_CA", "Fran\xC3\xA7" "ais (Canada)", "CF", "America/Toronto" },
    { "nl_NL", "Nederlands (Nederland)", "NL", "Europe/Amsterdam" },
    { "es_ES", "Espa\xC3\xB1ol (Espa\xC3\xB1" "a)", "ES", "Europe/Madrid" },
    { "es_MX", "Espa\xC3\xB1ol (M\xC3\xA9xico)", "LA", "America/Mexico_City" },
    { "it_IT", "Italiano (Italia)", "IT", "Europe/Rome" },
    { "pt_PT", "Portugu\xC3\xAAs (Portugal)", "PT", "Europe/Lisbon" },
    { "pt_BR", "Portugu\xC3\xAAs (Brasil)", "PT", "America/Sao_Paulo" },
    { "da_DK", "Dansk (Danmark)", "DK", "Europe/Copenhagen" },
    { "sv_SE", "Svenska (Sverige)", "SE", "Europe/Stockholm" },
    { "no_NO", "Norsk bokm\xC3\xA5l (Norge)", "NO", "Europe/Oslo" },
    { "fi_FI", "Suomi (Suomi)", "FI", "Europe/Helsinki" },
    { "pl_PL", "Polski (Polska)", "PL", "Europe/Warsaw" },
    { "cs_CZ", "\xC4\x8C" "e\xC5\xA1tina (\xC4\x8C" "esko)", "CZ", "Europe/Prague" },
    { "hu_HU", "Magyar (Magyarorsz\xC3\xA1g)", "HU", "Europe/Budapest" },
    { "ro_RO", "Rom\xC3\xA2n\xC4\x83 (Rom\xC3\xA2nia)", "RO", "Europe/Bucharest" },
    { "hr_HR", "Hrvatski (Hrvatska)", "HR", "Europe/Zagreb" },
    { "bg_BG", "\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD1\x81\xD0\xBA\xD0\xB8 (\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD0\xB8\xD1\x8F)", "BG", "Europe/Sofia" },
    { "ru_RU", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (\xD0\xA0\xD0\xBE\xD1\x81\xD1\x81\xD0\xB8\xD1\x8F)", "RU", "Europe/Moscow" },
    { "uk_UA", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0 (\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD0\xB0)", "UA", "Europe/Kyiv" },
    { "tr_TR", "T\xC3\xBCrk\xC3\xA7" "e (T\xC3\xBCrkiye)", "TR", "Europe/Istanbul" },
    { "en_CA", "English (Canada)", "US", "America/Toronto" },
    { "en_AU", "English (Australia)", "US", "Australia/Sydney" },
};
#define NWLOCS  (int)(sizeof(wlocs) / sizeof(wlocs[0]))
/* the keyboards (the bare-metal edition's names, the Desktop's) */
static const struct { const char *kbd, *name; } wkbds[] = {
    { "US", "US" }, { "UK", "United Kingdom" }, { "GR", "Greek" }, { "DE", "German" }, { "SG", "Swiss German" },
    { "SF", "Swiss French" }, { "FR", "French" }, { "BE", "Belgian" }, { "CF", "Canadian French" },
    { "NL", "Dutch" }, { "ES", "Spanish" }, { "LA", "Latin American" }, { "IT", "Italian" }, { "PT", "Portuguese" },
    { "DK", "Danish" }, { "SE", "Swedish" }, { "NO", "Norwegian" }, { "FI", "Finnish" }, { "PL", "Polish" },
    { "CZ", "Czech" }, { "HU", "Hungarian" }, { "RO", "Romanian" }, { "HR", "Croatian" }, { "BG", "Bulgarian" },
    { "RU", "Russian" }, { "UA", "Ukrainian" }, { "TR", "Turkish" },
};
#define NWKBDS  (int)(sizeof(wkbds) / sizeof(wkbds[0]))

enum { W_ROOT, W_TITLE, W_HINT, W_LNAME, W_NAME, W_LPW, W_PW, W_LPW2, W_PW2, W_LLANG, W_LPREV, W_LANG, W_LNEXT,
       W_LKBD, W_KPREV, W_KBD, W_KNEXT, W_LZONE, W_ZONE, W_GROW, W_MSG, W_START, W_SHUT, W_N };
static OBJECT wt[W_N];
static TEDINFO wte[W_N];
static char w_name[17], w_pw[128], w_pw2[128], w_zone[48], w_grow_s[80];
static char w_show[4][52];                  /* what the four fields show: the text (stars), the focus's '_' */
static char w_lang_s[80], w_kbd_s[48];
static int w_loc, w_kbd, w_focus, w_grow = -1;  /* w_grow: -1 Data cannot grow, 0 no, 1 yes */
static unsigned long long w_more;           /* how much more Data would have, MB */
static const short w_fields[4] = { W_NAME, W_PW, W_PW2, W_ZONE };

/* an object drawn again: the form from its root, clipped to the object -- a G_TEXT draws no background of its own,
 * so a new text over the old needs the box under it first */
static void wdraw(int obj)
{
    if (obj == W_ROOT) {
        objc_draw(wt, W_ROOT, 8, wt[W_ROOT].ob_x - 4, wt[W_ROOT].ob_y - 4, wt[W_ROOT].ob_width + 8,
                  wt[W_ROOT].ob_height + 8);
        return;
    }
    objc_draw(wt, W_ROOT, 8, (short)(wt[W_ROOT].ob_x + wt[obj].ob_x - 2), (short)(wt[W_ROOT].ob_y + wt[obj].ob_y - 2),
              (short)(wt[obj].ob_width + 4), (short)(wt[obj].ob_height + 4));
}

static void wat(const char *what, int obj)
{
    short x = wt[W_ROOT].ob_x + wt[obj].ob_x, y = wt[W_ROOT].ob_y + wt[obj].ob_y;
    printf("LOGIN: welcome %s at %d,%d\n", what, x + wt[obj].ob_width / 2, y + wt[obj].ob_height / 2);
}

static void wfields(int redraw)
{
    const char *text[4] = { w_name, w_pw, w_pw2, w_zone };
    for (int k = 0; k < 4; k++) {
        size_t n = strlen(text[k]);
        if (n > 48)
            n = 48;
        if (k == 1 || k == 2)
            memset(w_show[k], '*', n);
        else
            memcpy(w_show[k], text[k] + strlen(text[k]) - n, n);
        w_show[k][n] = k == w_focus ? '_' : 0;
        w_show[k][n + 1] = 0;
        if (redraw)
            wdraw(w_fields[k]);
    }
}

static void wchoices(int redraw)
{
    snprintf(w_lang_s, sizeof(w_lang_s), "%s", wlocs[w_loc].name);
    snprintf(w_kbd_s, sizeof(w_kbd_s), "%s (%s)", wkbds[w_kbd].name, wkbds[w_kbd].kbd);
    if (w_grow >= 0)
        snprintf(w_grow_s, sizeof(w_grow_s), "[%c] Give Data the rest of the disk (%llu MB more)", w_grow ? 'x' : ' ',
                 w_more);
    if (redraw) {
        wdraw(W_LANG);
        wdraw(W_KBD);
        wfields(1);
        if (w_grow >= 0)
            wdraw(W_GROW);
    }
    printf("LOGIN: welcome language %s, keyboard %s, zone %s, grow %s\n", wlocs[w_loc].loc, wkbds[w_kbd].kbd, w_zone,
           w_grow < 0 ? "-" : w_grow ? "yes" : "no");
    fflush(stdout);
}

static void wsay(const char *m)
{
    snprintf(msg, sizeof(msg), "%s", m);
    wdraw(W_MSG);
}

static void wlocale(int k)
{
    w_loc = (k + NWLOCS) % NWLOCS;
    for (int j = 0; j < NWKBDS; j++)
        if (!strcmp(wkbds[j].kbd, wlocs[w_loc].kbd))
            w_kbd = j;
    snprintf(w_zone, sizeof(w_zone), "%s", wlocs[w_loc].zone);
}

static void wobj(int i, int next, unsigned short type, unsigned short flags, OBSPEC spec, short x, short y, short w,
                 short h)
{
    wt[i] = (OBJECT){ (short)next, -1, -1, type, flags, 0, spec, x, y, w, h };
}

static OBSPEC wtext(int i, char *s, size_t n, short font, short just)
{
    wte[i] = (TEDINFO){ s, (char *)"", (char *)"", font, 0, just, 0x1180, 0, 0, (short)n, 1 };
    return (OBSPEC){ .tedinfo = &wte[i] };
}

static void wbuild(short sw, short sh)
{
    short ch = 16, y = 12, cx = 20 + WL, cw = WW - 40 - WL, rh = ch + 10;
    static char title[] = "Welcome to GemX", hint[] = "The first person on this machine, an admin:";
    wt[W_ROOT] = (OBJECT){ -1, W_TITLE, W_SHUT, G_BOX, 0, 0, { .index = 0x00021170L }, 0, 0, WW, 0 };
    wobj(W_TITLE, W_HINT, G_TEXT, 0, wtext(W_TITLE, title, sizeof(title), IBM, TE_CNTR), 20, y, WW - 40, ch);
    y += ch + 8;
    wobj(W_HINT, W_LNAME, G_STRING, 0, (OBSPEC){ .free_string = hint }, 20, y, WW - 40, ch);
    y += ch + 10;
    static const char *const labels[] = { "Name:", "Password:", "Again:" };
    for (int k = 0; k < 3; k++) {
        int l = W_LNAME + 2 * k;
        wobj(l, l + 1, G_STRING, 0, (OBSPEC){ .free_string = (char *)labels[k] }, 20, y, WL, ch);
        wobj(l + 1, l + 2, G_BOXTEXT, OF_SELECTABLE, wtext(l + 1, w_show[k], sizeof(w_show[k]), IBM, TE_LEFT), cx,
             (short)(y - 2), cw, ch + 4);
        y += rh;
    }
    wobj(W_LLANG, W_LPREV, G_STRING, 0, (OBSPEC){ .free_string = (char *)"Language:" }, 20, y, WL, ch);
    wobj(W_LPREV, W_LANG, G_BUTTON, OF_SELECTABLE, (OBSPEC){ .free_string = (char *)"<" }, cx, (short)(y - 2), 24, ch + 4);
    wobj(W_LANG, W_LNEXT, G_TEXT, 0, wtext(W_LANG, w_lang_s, sizeof(w_lang_s), IBM, TE_CNTR), (short)(cx + 28),
         y, (short)(cw - 56), ch);
    wobj(W_LNEXT, W_LKBD, G_BUTTON, OF_SELECTABLE, (OBSPEC){ .free_string = (char *)">" }, (short)(cx + cw - 24),
         (short)(y - 2), 24, ch + 4);
    y += rh;
    wobj(W_LKBD, W_KPREV, G_STRING, 0, (OBSPEC){ .free_string = (char *)"Keyboard:" }, 20, y, WL, ch);
    wobj(W_KPREV, W_KBD, G_BUTTON, OF_SELECTABLE, (OBSPEC){ .free_string = (char *)"<" }, cx, (short)(y - 2), 24, ch + 4);
    wobj(W_KBD, W_KNEXT, G_TEXT, 0, wtext(W_KBD, w_kbd_s, sizeof(w_kbd_s), IBM, TE_CNTR), (short)(cx + 28), y,
         (short)(cw - 56), ch);
    wobj(W_KNEXT, W_LZONE, G_BUTTON, OF_SELECTABLE, (OBSPEC){ .free_string = (char *)">" }, (short)(cx + cw - 24),
         (short)(y - 2), 24, ch + 4);
    y += rh;
    wobj(W_LZONE, W_ZONE, G_STRING, 0, (OBSPEC){ .free_string = (char *)"Time zone:" }, 20, y, WL, ch);
    wobj(W_ZONE, W_GROW, G_BOXTEXT, OF_SELECTABLE, wtext(W_ZONE, w_show[3], sizeof(w_show[3]), IBM, TE_LEFT), cx,
         (short)(y - 2), cw, ch + 4);
    y += rh + 4;
    wobj(W_GROW, W_MSG, G_STRING, OF_SELECTABLE | (w_grow < 0 ? OF_HIDETREE : 0), (OBSPEC){ .free_string = w_grow_s },
         20, y, WW - 40, ch);
    if (w_grow >= 0)
        y += rh;
    wobj(W_MSG, W_START, G_TEXT, 0, wtext(W_MSG, msg, sizeof(msg), SMALL, TE_CNTR), 20, y, WW - 40, ch);
    y += ch + 8;
    short bw = (WW - 50) / 2;
    wobj(W_START, W_SHUT, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, (OBSPEC){ .free_string = (char *)"Start" },
         20, y, bw, ch + 6);
    wobj(W_SHUT, W_ROOT, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, (OBSPEC){ .free_string = (char *)"Shut down" },
         (short)(30 + bw), y, bw, ch + 6);
    y += ch + 18;
    wt[W_ROOT].ob_height = y;
    wt[W_ROOT].ob_x = (short)((sw - WW) / 2);
    wt[W_ROOT].ob_y = (short)((sh - y) / 2);
}

/* the form's choices sent; 1 when sessiond made the person (their session next) */
static int wstart(void)
{
    char req[512], ans[96];
    if (!w_name[0] || !w_pw[0]) {
        wsay("A name and a password, please.");
        return 0;
    }
    if (strcmp(w_pw, w_pw2)) {
        wsay("The two passwords are not the same.");
        return 0;
    }
    wsay(w_grow > 0 ? "Making the account, growing Data ..." : "Making the account ...");
    snprintf(req, sizeof(req), "WELCOME %s\n%s\n%s %s %s %s\n", w_name, w_pw, wlocs[w_loc].loc, wkbds[w_kbd].kbd,
             w_zone[0] ? w_zone : "UTC", w_grow > 0 ? "yes" : "no");
    int r = ask(req, ans, sizeof(ans));
    explicit_bzero(req, sizeof(req));
    if (r == 0 && !strcmp(ans, "OK")) {
        explicit_bzero(w_pw, sizeof(w_pw));
        explicit_bzero(w_pw2, sizeof(w_pw2));
        printf("LOGIN: welcome accepted %s\n", w_name);
        fflush(stdout);
        return 1;
    }
    wsay(r ? "The login server does not answer." : !strncmp(ans, "NO ", 3) ? ans + 3 : "Not accepted.");
    printf("LOGIN: welcome refused %s (%s)\n", w_name, ans);
    fflush(stdout);
    return 0;
}

static int welcome(short sw, short sh)
{
    char ans[96];
    unsigned long long now, then;
    if (ask("SPACE\n", ans, sizeof(ans)) == 0 && sscanf(ans, "OK %llu %llu", &now, &then) == 2 && then > now) {
        w_grow = 1;                             /* (on by default, X28d) */
        w_more = (then - now) >> 20;
    }
    wlocale(0);
    wbuild(sw, sh);
    wchoices(0);
    wfields(0);
    graf_mouse(ARROW, NULL);
    form_dial(FMD_START, 0, 0, 0, 0, wt[W_ROOT].ob_x - 4, wt[W_ROOT].ob_y - 4, wt[W_ROOT].ob_width + 8,
              wt[W_ROOT].ob_height + 8);
    wdraw(W_ROOT);
    printf("LOGIN: welcome\n");
    wat("field name", W_NAME);
    wat("field password", W_PW);
    wat("field again", W_PW2);
    wat("field zone", W_ZONE);
    wat("button language-", W_LPREV);
    wat("button language+", W_LNEXT);
    wat("button keyboard-", W_KPREV);
    wat("button keyboard+", W_KNEXT);
    if (w_grow >= 0)
        wat("button grow", W_GROW);
    wat("button start", W_START);
    wat("button shutdown", W_SHUT);
    fflush(stdout);
    fsync(STDOUT_FILENO);       /* (the form's lines on the disk: a test reads them from Data with the machine stopped) */
    int done = 0;
    while (!done) {
        short msgb[8], mx, my, bt, ks, key, cl;
        int ev = evnt_multi(MU_KEYBD | MU_BUTTON, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msgb, 0, &mx, &my, &bt,
                            &ks, &key, &cl);
        if (ev & MU_KEYBD) {
            int ascii = key & 0xFF;
            char *f = w_focus == 0 ? w_name : w_focus == 1 ? w_pw : w_focus == 2 ? w_pw2 : w_zone;
            size_t cap = w_focus == 0 ? sizeof(w_name) : w_focus == 3 ? sizeof(w_zone) : sizeof(w_pw);
            if (ascii == '\r' || ascii == '\n')
                done = wstart();
            else if (ascii == '\t') {
                w_focus = (w_focus + 1) % 4;
                wfields(1);
            } else if (ascii == 8 && f[0]) {
                f[strlen(f) - 1] = 0;
                wfields(1);
            } else if (ascii == 27) {
                f[0] = 0;
                wfields(1);
            } else if (ascii >= 0x20 && ascii < 0x7F && strlen(f) + 1 < cap) {
                size_t n = strlen(f);
                f[n] = (char)(w_focus == 0 && ascii >= 'A' && ascii <= 'Z' ? ascii + 32 : ascii);
                f[n + 1] = 0;
                wfields(1);
            }
        }
        if (ev & MU_BUTTON) {
            short o = objc_find(wt, W_ROOT, 8, mx, my);
            short ux, uy, ub, uk;
            evnt_button(1, 1, 0, &ux, &uy, &ub, &uk);   /* the button let go first: a press held is one click */
            for (int k = 0; k < 4; k++)
                if (o == w_fields[k] && w_focus != k) {
                    w_focus = k;
                    wfields(1);
                }
            if (o == W_LPREV || o == W_LNEXT) {
                wlocale(w_loc + (o == W_LNEXT ? 1 : -1));
                wchoices(1);
            } else if (o == W_KPREV || o == W_KNEXT) {
                w_kbd = (w_kbd + (o == W_KNEXT ? 1 : -1) + NWKBDS) % NWKBDS;
                wchoices(1);
            } else if (o == W_GROW && w_grow >= 0) {
                w_grow = !w_grow;
                wchoices(1);
            } else if (o == W_START)
                done = wstart();
            else if (o == W_SHUT) {
                printf("LOGIN: shut down\n");
                fflush(stdout);
                ask("SHUTDOWN\n", ans, sizeof(ans));
            }
        }
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, wt[W_ROOT].ob_x - 4, wt[W_ROOT].ob_y - 4, wt[W_ROOT].ob_width + 8,
              wt[W_ROOT].ob_height + 8);
    appl_exit();
    return 0;
}

/* the live system (the ISO's slot, X24b): its person is there, never a Welcome form */
static int live(void)
{
    char cmd[2048];
    FILE *f = fopen("/proc/cmdline", "r");
    size_t n = f ? fread(cmd, 1, sizeof(cmd) - 1, f) : 0;
    if (f)
        fclose(f);
    cmd[n] = 0;
    return strstr(cmd, "gemx-live,") != NULL;
}

int main(void)
{
    if (appl_init() < 0)
        return 1;
    short wx, wy, ww, wh;
    wind_get(0, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    people();
    if (!npeople && !live())
        return welcome((short)(wx * 2 + ww), (short)(wy * 2 + wh));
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
    fsync(STDOUT_FILENO);       /* (as the Welcome form's: on the disk at once) */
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
