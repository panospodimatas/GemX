/* metat.c - the gem0e gate's metafile program: a VDI driver opened as a library (N6e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Opens device 31, the metafile (META.SLB: libmeta.so in
 * /System/GEM/share/vdi, Slbopen over dlopen), draws a bar and a line,
 * names the file (vm_filename), closes it; the file must be a GEM
 * metafile: its header 0xFFFF, 24 words, version 101, and the end mark.
 * "META ok: ..." or "META FAIL: ...".
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <aes.h>
#include <vdi.h>

int main(void)
{
    appl_init();
    short in[16] = { 31, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57], h = 0;
    v_opnwk(in, &h, out);
    int failed = 0;
    printf("META = v_opnwk(31): handle %d\n", h);
    if (h > 0) {
        unlink("/tmp/meta-test.gem");
        vm_filename(h, "/tmp/meta-test.gem");
        short bar[4] = { 10, 10, 200, 100 }, line[4] = { 0, 0, 300, 300 };
        v_bar(h, bar);
        v_pline(h, 2, line);
        v_clswk(h);
    }
    uint16_t w[64] = { 0 };
    FILE *f = fopen("/tmp/meta-test.gem", "rb");
    size_t n = f ? fread(w, 2, 64, f) : 0;
    if (f)
        fclose(f);
    int end = 0;
    for (size_t k = 24; k < n; k++)
        end |= w[k] == 0xFFFF;
    int ok = h > 0 && n > 24 && w[0] == 0xFFFF && w[1] == 24 && w[2] == 101 && end;
    printf("META %s: device 31 opened through libmeta.so, a GEM metafile written (header %04x %d %d, %zu words)\n",
           ok ? "ok" : "FAIL", w[0], w[1], w[2], n);
    failed += !ok;
    appl_exit();
    return failed;
}
