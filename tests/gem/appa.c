/* appa.c - the gem0a gate's first program: GEM's programs, their messages,
 * events, and a program's end cleaned up (N6a; from the bare-metal edition's tests/g5/appa.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG starts it and APPB (GEM.PRG /X appa appb, tests/qemu/gem0a.py).
 * APPA registers, finds APPB, sends it a message and reads its answer,
 * reads a longer one in two parts; waits with evnt_multi for a time and
 * for a message; starts APPC itself (posix_spawn), finds it registered,
 * kills it and sees the server drop it at once; enters the AES and the
 * VDI by their parameter blocks; tells APPB to end.  Each check prints
 * "GEM0A ok: ..." or "GEM0A FAIL: ...".
 */
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>
#include <aes.h>
#include <vdi.h>

extern char **environ;
static int failed;

static void check(int ok, const char *what)
{
    printf("GEM0A %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

static long ms_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

static short find(const char *name, int want, int tries)
{
    short a = -1;
    for (int i = 0; i < tries; i++) {
        a = appl_find(name);
        if ((a >= 0) == want)
            break;
        usleep(10000);
    }
    return a;
}

int main(int argc, char **argv)
{
    (void)argc;
    short id = appl_init();
    printf("GEM0A = APPA: ap_id %d, AES %04x, %d at once\n", id, gl_apversion, gl_apcount);
    check(id > 0 && gl_apversion == 0x0410 && gl_apcount == -1 && gl_apid == id,
          "appl_init: an ap_id from the server's socket, global[]: AES 4.1, any number of programs");
    check(appl_find(NULL) == id && appl_find("appa") == id, "appl_find: itself, by NULL and by its name");

    short b = find("APPB", 1, 1000);        /* 10 s: a cold first start loads the libraries from disk */
    check(b > 0 && b != id, "appl_find: APPB, started beside it by GEM.PRG");
    if (b <= 0) {                           /* no partner: its messages would be waited for for ever */
        appl_exit();
        printf("GEM0A: APPA, %d failed\n", failed);
        return failed;
    }

    char name[12];
    short type, ap;
    int n = 0, gem = 0, a = 0, bb = 0;
    for (short r = appl_search(APP_FIRST, name, &type, &ap); r; r = appl_search(APP_NEXT, name, &type, &ap)) {
        n++;
        gem |= !strcmp(name, "GEM     ") && type == APP_SYSTEM && ap == 0;
        a |= !strcmp(name, "APPA    ") && type == APP_APPLICATION && ap == id;
        bb |= !strcmp(name, "APPB    ") && ap == b;
    }
    check(n == 3 && gem && a && bb, "appl_search: GEM.PRG (system, 0), APPA and APPB, no more");

    short msg[8] = { 0x4144, id, 0, 1, 2, 3, 4, 5 }, ans[8] = { 0 };
    short w = appl_write(b, 16, msg);
    short rd = appl_read(id, 16, ans);
    check(w == 1 && rd == 1 && ans[0] == 0x4F48 && ans[1] == b && ans[3] == 2 && ans[7] == 6,
          "appl_write, appl_read: a message to APPB, its answer waited for");

    short big[20] = { 0 };
    rd = appl_read(id, 16, big);
    short rd2 = appl_read(id, 24, big + 8);
    int seq = 1;
    for (int k = 0; k < 20; k++)
        seq &= big[k] == 100 + k;
    check(rd == 1 && rd2 == 1 && seq, "appl_read: APPB's 40 bytes in two parts, 16 then 24, in order");

    /* evnt_multi: a time alone (kqueue's wait, no polling), then a message before the time */
    short mx, my, mb, ks, key, clicks, m[8];
    long t0 = ms_now();
    short which = evnt_multi(MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 250, &mx, &my, &mb, &ks, &key,
                             &clicks);
    long dt = ms_now() - t0;
    printf("GEM0A = MU_TIMER 250 ms: after %ld ms\n", dt);
    check(which == MU_TIMER && dt >= 240 && dt < 1000, "evnt_multi: MU_TIMER, 250 ms waited");
    short poke[8] = { 0x4F4A, id, 0, 7, 0, 0, 0, 0 };
    appl_write(b, 16, poke);                /* APPB answers it */
    t0 = ms_now();
    which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 5000, &mx, &my, &mb, &ks,
                       &key, &clicks);
    dt = ms_now() - t0;
    check(which == MU_MESAG && m[0] == 0x4F4B && m[3] == 8 && dt < 2000,
          "evnt_multi: MU_MESAG before MU_TIMER's 5 s, APPB's answer");

    /* a program that dies is cleaned up at once: APPC, started here, killed */
    pid_t pc = -1;
    char path[512];
    snprintf(path, sizeof(path), "%.*sappc", (int)(strrchr(argv[0], '/') ? strrchr(argv[0], '/') - argv[0] + 1 : 0),
             argv[0]);
    char *cargv[] = { path, NULL };
    int sp = posix_spawn(&pc, path, NULL, NULL, cargv, environ);
    short c = sp == 0 ? find("APPC", 1, 1000) : -1;
    check(sp == 0 && c > 0 && c != id && c != b, "APPC started (posix_spawn), registered with the server");
    kill(pc, SIGKILL);
    waitpid(pc, NULL, 0);
    t0 = ms_now();
    short gone = find("APPC", 0, 200);
    dt = ms_now() - t0;
    printf("GEM0A = APPC killed: gone from the server after %ld ms\n", dt);
    check(gone < 0 && dt < 500, "APPC killed: the server dropped it at once (its socket closed)");
    check(appl_write(c, 16, msg) == 0, "appl_write to APPC's old ap_id: 0, no program");

    /* the AES's and the VDI's parameter blocks: plain functions in libaes and libvdi */
    short wc, hc, wb, hb;
    short vh = graf_handle(&wc, &hc, &wb, &hb);
    short ctl[5] = { 13, 0, 1, 1, 0 }, out[4] = { 0 };
    void *ain[1] = { "APPB" }, *aout[1];
    AESPB apb = { ctl, _GemParBlk_global, out, out, ain, aout };
    long r200 = aes(&apb);
    short vc[16] = { 26, 0, 0, 2, 0, 0, vh }, vin[2] = { 2, 0 }, vout[4] = { 0 };
    VDIPB vpb = { vc, vin, vout, vout, vout };
    vdi(&vpb);
    printf("GEM0A = graf_handle %d (cell %dx%d), aes() %ld, vq_color %d\n", vh, wb, hb, r200, vout[0]);
    check(vh > 0 && r200 == b && out[0] == b && vout[0] == 2,
          "graf_handle: the screen's workstation; aes() (appl_find) and vdi() (vq_color) by their blocks");

    short done[8] = { 0x4F49, id, 0, 0, 0, 0, 0, 0 };
    check(appl_write(b, 16, done) == 1 && appl_write(99, 16, done) == 0,
          "appl_write: APPB told to end; to no program: 0");
    check(appl_exit() == 1, "appl_exit");
    printf("GEM0A: APPA, %d failed\n", failed);
    return failed;
}
