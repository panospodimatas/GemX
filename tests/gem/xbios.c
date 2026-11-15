/* xbios.c - the gem0e gate's XBIOS program: the screen's calls, a shim over GEM's screen (N6e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Under GEM.PRG: Physbase and Logbase give GEM's screen, mapped here
 * (libtos's shim, libvdi's gemsys_screen); Vsetscreen's SCREENINFO its
 * form, the VDI's size.  A block written straight into the screen's
 * memory (red, x 600-699, y 500-549, as an old program draws) must reach
 * the display though nothing marks it: the gate's screendump checks.  It
 * waits for /tmp/xbios.done.  "XBIOS ok: ..." or "XBIOS FAIL: ...".
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <osbind.h>
#include <aes.h>
#include <vdi.h>

struct screeninfo {
    long size, devID;
    char name[64];
    long scrFlags, frameadr, scrHeight, scrWidth, virtHeight, virtWidth, scrPlanes, scrColors;
    long lineWrap, planeWarp, scrFormat, scrClut, redBits, greenBits, blueBits, alphaBits;
    long genlockBits, unusedBits, bitFlags, maxmem, pagemem, max_x, max_y;
};

static int failed;

static void check(int ok, const char *what)
{
    printf("XBIOS %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

int main(void)
{
    if (appl_init() <= 0)
        return 1;
    short wc, hc, wb, hb, h = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57];
    v_opnvwk(in, &h, out);
    uint8_t *phys = Physbase(), *log = Logbase();
    struct screeninfo si;
    memset(&si, 0, sizeof(si));
    long r = Vsetscreen(-1, &si, 0x564E, 2);
    printf("XBIOS = Physbase %p, Logbase %p; SCREENINFO %ldx%ld, %ld bits, %ld a line; the VDI's %dx%d\n",
           (void *)phys, (void *)log, si.scrWidth, si.scrHeight, si.scrPlanes, si.lineWrap, out[0] + 1, out[1] + 1);
    check(phys && phys == log, "Physbase and Logbase: GEM's screen, mapped here");
    check(r == 0 && si.frameadr == (long)phys && si.scrWidth == out[0] + 1 && si.scrHeight == out[1] + 1 &&
              si.scrPlanes == 32 && si.lineWrap == si.scrWidth * 4,
          "Vsetscreen(-1, &info, 'VN', CMD_GETINFO): the screen's form, the VDI's size, XRGB");
    if (phys) {
        for (int y = 500; y < 550; y++)
            for (int x = 600; x < 700; x++)
                *(uint32_t *)(void *)(phys + (size_t)y * (size_t)si.lineWrap + (size_t)x * 4) = 0xFF0000;
    }
    printf("XBIOS: drawn\n");
    fflush(stdout);
    for (int k = 0; k < 600 && access("/tmp/xbios.done", F_OK) != 0; k++)
        evnt_timer(100);
    v_clsvwk(h);
    appl_exit();
    printf("XBIOS: %d failed\n", failed);
    return failed;
}
