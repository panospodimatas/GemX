/* input.c - the gem0c gate's program: the keys and the mouse (X5c; the NetBSD edition's N6c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Under GEM.PRG, which reads evdev's keyboard and pointer.  It says what it waits
 * for ("INPUT: want ..."), the gate (tests/qemu/gem0c.py) types or moves
 * QEMU's virtio keyboard and tablet over QMP, and it checks what came:
 * GEM's key words in the US layout (a letter, Shift, Control, F1, an
 * arrow, the keypad), the German layout after it puts DE in force (_AKP,
 * the Y key a z), the mouse's position after moves and a click there.
 * Each check prints "GEM0C ok: ..." or "GEM0C FAIL: ..."; it ends with
 * the number failed.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <aes.h>
#include <vdi.h>
#include <mintbind.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("GEM0C %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

static short key(const char *want)
{
    short m[8], mx, my, mb, ks, k = 0, cl;
    printf("INPUT: want %s\n", want);
    fflush(stdout);
    short which = evnt_multi(MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 30000, &mx, &my, &mb,
                             &ks, &k, &cl);
    printf("INPUT = %s: key %04X, shift %d\n", want, which & MU_KEYBD ? (unsigned)(unsigned short)k : 0, ks);
    return which & MU_KEYBD ? k : 0;
}

int main(void)
{
    if (appl_init() <= 0) {
        printf("INPUT: no GEM\n");
        return 1;
    }
    check(key("a") == 0x1E61, "a: 1E61 (the scan code over the character)");
    check(key("shift a") == 0x1E41, "Shift+a: 1E41");
    check(key("ctrl c") == 0x2E03, "Control+c: 2E03");
    check(key("f1") == 0x3B00, "F1: 3B00");
    check(key("up") == 0x4800, "Up: 4800");
    check(key("kp_7") == 0x6737, "the keypad's 7: the ST's keypad, 6737");
    check(key("end") == 0x6100, "End: the ST's Undo, 6100");
    long r = Ssystem(S_SETCOOKIE, 0x5F414B50L, 1);   /* '_AKP': DE (EmuTOS's country 1) */
    check(r == 0, "Ssystem: the German layout in force (_AKP)");
    check(key("y") == 0x157A, "the Y key in the German layout: z, 157A (DE.KBD)");
    Ssystem(S_SETCOOKIE, 0x5F414B50L, 0);            /* US again */
    check(key("y") == 0x1579, "and US again: y, 1579");

    short m[8], mx, my, mb, ks, k, cl;
    printf("INPUT: want mouse to 0 0\n");
    fflush(stdout);
    for (int k = 0; k < 600 && access("/tmp/corner.done", F_OK) != 0; k++)
        evnt_timer(100);                            /* the gate moves it to the corner, then says so */
    graf_mkstate(&mx, &my, &mb, &ks);
    printf("INPUT = mouse at %d %d\n", mx, my);
    check(mx == 0 && my == 0, "the mouse moved to the top left corner");
    printf("INPUT: want mouse to 200 100, click\n");
    fflush(stdout);
    short which = evnt_multi(MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 30000, &mx, &my, &mb,
                             &ks, &k, &cl);
    printf("INPUT = click: which %d, at %d %d, clicks %d\n", which, mx, my, cl);
    check((which & MU_BUTTON) && cl == 1 && mx >= 196 && mx <= 204 && my >= 96 && my <= 104,
          "a left click where the mouse was moved to (200, 100)");
    check(key("esc") == 0x011B, "Esc: 011B");
    appl_exit();
    printf("GEM0C: %d failed\n", failed);
    return failed;
}
