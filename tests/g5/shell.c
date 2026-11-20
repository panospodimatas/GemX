/* GemX -- G5g1's test: the scrap, the file selector, the shell calls
 * (SHELL.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it (GEMVDI /X SHELL.PRG).  The
 * gate's QMP script types into the file selector and clicks in it when it
 * asks ("G5G: ..."), each click's and each key's next step after AES.SLB
 * has said it was taken (AESTRACE).  scrp_read's default and scrp_write's
 * directory; scrp_clear deleting SCRAP.* there and nothing else;
 * fsel_exinput, a name typed, then a name clicked in its list, its
 * directory listed and sorted;
 * shel_read's own name; shel_put and shel_get; shel_find in the program's
 * folder and on PATH; shel_envrn; shel_wdef and shel_rdef; shel_write
 * starting CHILD.PRG with a tail, and SHW_BROADCAST answered by it;
 * appl_control topping, hiding and showing windows; appl_bvset;
 * objc_xfind.  Each check prints "G5G ok: ..." or "G5G FAIL: ...".
 *
 * GemX (X5d; the NetBSD edition's N6f): its folder G5DIR, where the gate copies the programs (without .PRG), the
 * folders it makes in /tmp (the system is read-only), PATH ':' between
 * folders and EmuCon (/System/GEM/bin/EmuCon, PATH's) on it, the scrap's first folder the
 * user's ~/.local/share/gemx/clipboard/.
 */
#ifndef G5DIR
#define G5DIR "/home/gate/g5"     /* where tests/qemu/gem0d.py copies the programs */
#endif
#include "g5screen.h"     /* the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <aes.h>
#include <vdi.h>

static int failed;
static short me;

static void check(int ok, const char *what)
{
    printf("G5G %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;

static uint32_t px(int x, int y)
{
    return g5px(x, y);
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

/* a message of this type, the others passed over (redraws drawn white); 0 if none in ms */
static int wait_msg(short type, short m[8], long ms)
{
    for (long left = ms; left > 0; left -= 100) {
        short mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == type)
            return 1;
    }
    return 0;
}

static int exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

static void touch(const char *p)
{
    FILE *f = fopen(p, "w");
    if (f) {
        fputs("scrap\n", f);
        fclose(f);
    }
}

/* the file selector's first name, where it is: fsel.c's layout (46 by its
 * rows of 8x16 cells), centred on the screen */
static void first_name(int sw, int sh, int *x, int *y)
{
    int w = 46 * 8, h = 272 + 32;
    *x = (sw - w) / 2 + 4 * 8 + 24;
    *y = (sh - h) / 2 + 112 + 8;
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the clicks and keys taken, for the gate to wait on */
    me = appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    int sw = out[0] + 1, sh = out[1] + 1;
    g5_map(&fb, &pitch);         /* Vsetscreen's, DISPLAY$'s on the bare-metal edition */
    short m[8];

    /* the file selector: a name typed */
    char path[200] = G5DIR "/*", file[64] = "";
    short button = -1;
    printf("G5G: type a name\n");
    short ret = fsel_exinput(path, file, &button, "Pick a program");
    printf("G5G = typed: %d, button %d, \"%s\" \"%s\"\n", ret, button, path, file);
    check(ret == 1 && button == 1 && !strcmp(file, "menus") && !strcmp(path, G5DIR "/*"),
          "fsel_exinput: a name typed and Return: OK, the name, the directory as it was");

    /* the file selector: names clicked, on the card, where the DOS lists
     * them as they were made -- ZETA.PRG, ALPHA.PRG, then the folder SUB:
     * sorted, the folder first; clicked, gone into; INNER.PRG in it clicked */
    mkdir("/tmp/g5fsel", 0777);
    touch("/tmp/g5fsel/ZETA.PRG");
    touch("/tmp/g5fsel/ALPHA.PRG");
    mkdir("/tmp/g5fsel/SUB", 0777);
    touch("/tmp/g5fsel/SUB/INNER.PRG");
    int fx, fy;
    first_name(sw, sh, &fx, &fy);
    mouse_to(fx, fy);
    strcpy(path, "/tmp/g5fsel/*.PRG");
    strcpy(file, "");
    button = -1;
    printf("G5G: click a name\n");
    ret = fsel_input(path, file, &button);
    printf("G5G = clicked: %d, button %d, \"%s\" \"%s\"\n", ret, button, path, file);
    check(ret == 1 && button == 1 && !strcmp(path, "/tmp/g5fsel/SUB/*.PRG") && !strcmp(file, "INNER.PRG"),
          "fsel_input: the list sorted, its folder first; clicked, gone into; the name in it clicked, then Return");

    /* the scrap */
    char dir[128] = "";
    short sr = scrp_read(dir);
    printf("G5G = scrap: %d \"%s\"\n", sr, dir);
    mkdir("/tmp/g5scrap", 0777);
    short sw1 = scrp_write("/tmp/g5scrap/");
    char dir2[128] = "", clip[160];
    scrp_read(dir2);
    snprintf(clip, sizeof(clip), "%s/.local/share/gemx/clipboard/", getenv("HOME") ? getenv("HOME") : "");
    check(sr == 1 && !strcmp(dir, clip) && sw1 == 1 && !strcmp(dir2, "/tmp/g5scrap/"),
          "scrp_read: the user's ~/.local/share/gemx/clipboard/ first; scrp_write's directory after");
    touch("/tmp/g5scrap/SCRAP.TXT");
    touch("/tmp/g5scrap/SCRAP.IMG");
    touch("/tmp/g5scrap/OTHER.TXT");
    short cl = scrp_clear();
    printf("G5G = scrp_clear: %d; SCRAP.TXT %d, SCRAP.IMG %d, OTHER.TXT %d\n", cl, exists("/tmp/g5scrap/SCRAP.TXT"),
           exists("/tmp/g5scrap/SCRAP.IMG"), exists("/tmp/g5scrap/OTHER.TXT"));
    check(cl == 1 && !exists("/tmp/g5scrap/SCRAP.TXT") && !exists("/tmp/g5scrap/SCRAP.IMG") &&
              exists("/tmp/g5scrap/OTHER.TXT"),
          "scrp_clear: SCRAP.* deleted, the directory's other files kept");

    /* the shell's own; a PATH of its own (G5's programs start with none):
     * the bare-metal edition's, OpenCon's folder in it (its C:\DOS and C:\G1) */
    setenv("PATH", "/System/GEM/libexec:/System/GEM/bin", 1);  /* GemX: EmuCon in /System/GEM/bin */
    char cmd[128] = "", tail[128] = "";
    shel_read(cmd, tail);
    printf("G5G = shel_read: \"%s\", tail %d\n", cmd, tail[0]);
    check(!strcmp(cmd, G5DIR "/shell") && tail[0] == 0, "shel_read: its own path, its empty tail");
    char buf[300], back[300];
    for (int k = 0; k < 300; k++)
        buf[k] = (char)('A' + k % 26);
    short pu = shel_put(buf, 300);
    memset(back, 0, sizeof(back));
    short ge = shel_get(back, 300), size = shel_get(back + 0, -1);
    check(pu == 1 && ge == 1 && !memcmp(buf, back, 300) && size >= 300,
          "shel_put, shel_get: the shell's buffer, 300 bytes back; its size asked");
    /* on PATH (the bare-metal edition), the console in C:\BIN (its G1's FUNCS.PRG) */
    char f1[128] = "menus", f2[128] = "emucon", f3[128] = "nosuch";
    short fa = shel_find(f1), fb2 = shel_find(f2), fc = shel_find(f3);
    printf("G5G = shel_find: %d \"%s\", %d \"%s\", %d\n", fa, f1, fb2, f2, fc);
    check(fa == 1 && !strcmp(f1, G5DIR "/menus") && fb2 == 1 && !strcmp(f2, "/System/GEM/bin/emucon") && fc == 0,
          "shel_find: in the program's folder, on PATH, and none");
    char *v1 = NULL, *v2 = (char *)1;
    shel_envrn(&v1, "PATH=");
    shel_envrn(&v2, "NOSUCHVAR=");
    const char *path_env = getenv("PATH");
    check(v1 && path_env && !strcmp(v1, path_env) && v2 == NULL, "shel_envrn: PATH='s value, none for another");
    shel_wdef(G5DIR "/menus", G5DIR "/");
    char dc[128] = "", dd[128] = "";
    shel_rdef(dc, dd);
    check(!strcmp(dc, G5DIR "/menus") && !strcmp(dd, G5DIR "/"), "shel_wdef, shel_rdef: the default shell");

    /* a window of its own, then CHILD.PRG started with a tail */
    uint32_t desk_px = px(100, 100);
    short w = wind_create(NAME, 0, 19, sw, sh - 19);
    wind_set_str(w, WF_NAME, "Shell");
    wind_open(w, 100, 100, 200, 120);
    evnt_timer(200);
    char ctail[128] = { 6, ' ', 'h', 'e', 'l', 'l', 'o', '\r' };
    short st = shel_write(SHW_EXEC, 1, 0, G5DIR "/child", ctail);
    int got = wait_msg(0x5A01, m, 10000);
    short child = m[1], cw = m[4];
    printf("G5G = child: started %d, message %d, from %d, its shel_read %d, its window %d\n", st, got, child,
           m[3], cw);
    check(st == 1 && got && m[3] == 1, "shel_write: CHILD.PRG started with its tail, its shel_read right");

    /* appl_control: topped, hidden, shown */
    short top = -1, o2, o3, o4;
    evnt_timer(300);
    wind_get(0, WF_TOP, &top, &o2, &o3, &o4);
    short tc = appl_control(me, APC_TOP, NULL);
    evnt_timer(300);
    short top2 = -1;
    wind_get(0, WF_TOP, &top2, &o2, &o3, &o4);
    printf("G5G = appl_control TOP: top %d, then %d (mine %d, the child's %d)\n", top, top2, w, cw);
    check(top == cw && tc == 1 && top2 == w, "appl_control(APC_TOP): the program's window above the child's");
    short info0 = -1, info1 = -1, info2 = -1;
    appl_control(me, APC_INFO, &info0);
    uint32_t shown = px(100, 100);
    appl_control(me, APC_HIDE, NULL);
    evnt_timer(300);
    uint32_t hidden = px(100, 100);
    appl_control(me, APC_INFO, &info1);
    short top3 = -1;
    wind_get(0, WF_TOP, &top3, &o2, &o3, &o4);
    appl_control(me, APC_SHOW, NULL);
    evnt_timer(300);
    uint32_t again = px(100, 100);
    appl_control(me, APC_INFO, &info2);
    printf("G5G = hide: frame %06x, hidden %06x, again %06x; info %d %d %d; top %d\n", shown, hidden, again,
           info0, info1, info2, top3);
    check(shown == 0 && hidden == desk_px && again == 0 && info0 == 0 && info1 == APCI_HIDDEN && info2 == 0 && top3 == cw,
          "appl_control: APC_HIDE takes its windows off the screen, APC_SHOW back, APC_INFO says so");

    /* SHW_BROADCAST: the child answers */
    short bm[8] = { 0x5A02, me, 0, 42, 0, 0, 0, 0 };
    short sb = shel_write(SHW_BROADCAST, 0, 0, bm, NULL);
    got = wait_msg(0x5A03, m, 5000);
    check(sb == 1 && got && m[1] == child && m[3] == 42, "shel_write(SHW_BROADCAST): the child got it and answered");

    check(appl_bvset(0x0004, 0x0004) == 1, "appl_bvset: PC GEM's drive vectors taken");

    /* objc_xfind: a hidden box's child found */
    static char s_in[] = "in";
    OBJECT t[3] = {
        { -1, 1, 1, G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, 200, 100 },
        { 0, 2, 2, G_BOX, OF_HIDETREE, 0, { .index = 0x1170 }, 10, 10, 100, 50 },
        { 1, -1, -1, G_STRING, OF_LASTOB, 0, { .free_string = s_in }, 10, 10, 40, 16 },
    };
    short f_plain = objc_find(t, 0, MAX_DEPTH, 25, 25), f_x = objc_xfind(t, 0, MAX_DEPTH, 25, 25);
    check(f_plain == 0 && f_x == 2, "objc_xfind: the hidden box's child found, objc_find the root");

    wind_close(w);
    wind_delete(w);
    v_clsvwk(h);
    appl_exit();
    printf("G5G: %d failed\n", failed);
    return failed;
}
