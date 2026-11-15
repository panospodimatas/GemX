/* OpenTOS -- META.SLB: the VDI's metafile driver, devices 31-40 (G4f,
 * design.md D41, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A VDI driver is an .SLB that ASSIGN.SYS names for a device id; VDI.SLB
 * opens it at v_opnwk and hands it every call on that workstation:
 *   void *vdi_drv_open(const short *work_in, short *work_out)  NULL: refused
 *   void vdi_drv_call(void *drv, VDIPB *pb)
 *   void vdi_drv_close(void *drv)
 *
 * This one writes a GEM metafile: a header, then a record a call --
 * its opcode, its vertices' and intin's counts, its sub-function, its
 * ptsin, its intin, each a 16-bit word, little-endian as GEM's own --
 * and 0xFFFF at the end.  The inquiries are not recorded; the escapes
 * that shape the file (v_meta_extents, vm_filename, v_write_meta's
 * vm_pagesize and vm_coords) go into its header.  The file is written
 * at v_clswk: GEMFILE.GEM in the current directory, or vm_filename's.
 *
 * The header's 24 words: 0xFFFF, 24, 101 (version 1.01), 2 (raster
 * coordinates), the extents (x, y least, x, y most: v_meta_extents', else
 * those of every point recorded), the page's width and height in tenths
 * of a millimetre (vm_pagesize), the coordinate window (vm_coords), then
 * zeros.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vdi.h>

struct meta {
    char      name[128];
    uint16_t *w;                    /* the records */
    size_t    n, room;
    int       extents_set, any;
    short     ext[4], pts[4], page[2], window[4];
};

static void put(struct meta *m, uint16_t v)
{
    if (m->n == m->room) {
        size_t r = m->room ? m->room * 2 : 1024;
        uint16_t *w = realloc(m->w, r * sizeof(*w));
        if (!w)
            return;
        m->w = w;
        m->room = r;
    }
    m->w[m->n++] = v;
}

void *vdi_drv_open(const short *work_in, short *work_out);
void vdi_drv_call(void *drv, VDIPB *pb);
void vdi_drv_close(void *drv);

void *vdi_drv_open(const short *work_in, short *work_out)
{
    (void)work_in;
    struct meta *m = calloc(1, sizeof(*m));
    if (!m)
        return NULL;
    strcpy(m->name, "GEMFILE.GEM");
    memset(work_out, 0, 57 * sizeof(short));
    work_out[0] = work_out[1] = 32767;      /* raster coordinates, 0-32767 */
    work_out[3] = work_out[4] = 85;         /* a unit: 85 um, 300 dpi */
    work_out[6] = 7;
    work_out[8] = 6;
    work_out[10] = 1;
    work_out[11] = 24;
    work_out[12] = 12;
    work_out[13] = 256;
    work_out[14] = 10;
    work_out[35] = 1;
    work_out[44] = 0;                       /* output only */
    return m;
}

/* What is asked, not drawn: not recorded. */
static int inquiry(short op)
{
    switch (op) {
    case 26: case 27: case 35: case 36: case 37: case 38: case 102: case 105:
    case 115: case 116: case 117: case 124: case 128: case 130: case 131:
        return 1;
    }
    return 0;
}

void vdi_drv_call(void *drv, VDIPB *pb)
{
    struct meta *m = drv;
    short *c = pb->contrl, *in = pb->intin, *pt = pb->ptsin, *io = pb->intout;
    short op = c[0], npt = c[1], nin = c[3], sub = c[5];
    c[2] = c[4] = 0;
    if (op == 5) {
        switch (sub) {
        case 98:                                    /* v_meta_extents */
            memcpy(m->ext, pt, sizeof(m->ext));
            m->extents_set = 1;
            return;
        case 100: {                                 /* vm_filename: intin's characters */
            int k;
            for (k = 0; k < nin && k < (int)sizeof(m->name) - 1; k++)
                m->name[k] = (char)in[k];
            m->name[k] = 0;
            return;
        }
        case 99:                                    /* v_write_meta */
            if (nin >= 3 && in[0] == 0) {           /* vm_pagesize(width, height) */
                m->page[0] = in[1];
                m->page[1] = in[2];
                return;
            }
            if (nin >= 5 && in[0] == 1) {           /* vm_coords(llx, lly, urx, ury) */
                memcpy(m->window, in + 1, sizeof(m->window));
                return;
            }
            break;                                  /* a program's own record */
        }
    }
    if (inquiry(op))
        return;
    put(m, (uint16_t)op);
    put(m, (uint16_t)npt);
    put(m, (uint16_t)nin);
    put(m, (uint16_t)sub);
    for (int k = 0; k < 2 * npt; k++) {
        put(m, (uint16_t)pt[k]);
        short v = pt[k];
        int axis = k & 1;
        if (!m->any || v < m->pts[axis])
            m->pts[axis] = v;
        if (!m->any || v > m->pts[2 + axis])
            m->pts[2 + axis] = v;
        if (axis)
            m->any = 1;
    }
    for (int k = 0; k < nin; k++)
        put(m, (uint16_t)in[k]);
    /* the attributes' answers: what was asked for */
    switch (op) {
    case 13: case 15: case 17: case 18: case 20: case 21: case 22: case 23: case 24:
    case 25: case 32: case 104: case 106:
        io[0] = in[0];
        c[4] = 1;
        break;
    }
}

void vdi_drv_close(void *drv)
{
    struct meta *m = drv;
    uint16_t h[24] = { 0xFFFF, 24, 101, 2 };
    for (int k = 0; k < 4; k++) {
        h[4 + k] = (uint16_t)(m->extents_set ? m->ext[k] : m->pts[k]);
        h[10 + k] = (uint16_t)m->window[k];
    }
    h[8] = (uint16_t)m->page[0];
    h[9] = (uint16_t)m->page[1];
    FILE *f = fopen(m->name, "wb");
    if (f) {
        uint16_t end = 0xFFFF;
        fwrite(h, sizeof(h), 1, f);
        if (m->n)
            fwrite(m->w, sizeof(uint16_t), m->n, f);
        fwrite(&end, sizeof(end), 1, f);
        fclose(f);
    }
    free(m->w);
    free(m);
}
