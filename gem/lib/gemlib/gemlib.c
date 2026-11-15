/* OpenTOS -- GEMLIB.SLB: gemlib's calls beyond <aes.h> and <vdi.h> (D86).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What <gem.h> declares and AES.SLB and VDI.SLB do not have, written over
 * them: the GRECT forms, wind_get and wind_set by kind, the event
 * structures, rectangles, the GDOS answers, the VDI's text helpers, and
 * the print dialog's "no printer".  mt.c holds the mt_ forms of the AES's
 * own calls.
 */
#include <gem.h>
#include <stdio.h>
#include <string.h>

/* ---- rectangles ---------------------------------------------------------- */

void rc_copy(const GRECT *src, GRECT *dst)
{
    *dst = *src;
}

short rc_equal(const GRECT *a, const GRECT *b)
{
    return a->g_x == b->g_x && a->g_y == b->g_y && a->g_w == b->g_w && a->g_h == b->g_h;
}

/* dst becomes its overlap with src; 0 if they do not overlap */
short rc_intersect(const GRECT *src, GRECT *dst)
{
    int x1 = src->g_x > dst->g_x ? src->g_x : dst->g_x;
    int y1 = src->g_y > dst->g_y ? src->g_y : dst->g_y;
    int x2 = src->g_x + src->g_w < dst->g_x + dst->g_w ? src->g_x + src->g_w : dst->g_x + dst->g_w;
    int y2 = src->g_y + src->g_h < dst->g_y + dst->g_h ? src->g_y + src->g_h : dst->g_y + dst->g_h;
    dst->g_x = (short)x1;
    dst->g_y = (short)y1;
    dst->g_w = (short)(x2 - x1);
    dst->g_h = (short)(y2 - y1);
    return x2 > x1 && y2 > y1;
}

GRECT *array_to_grect(const short *array, GRECT *area)
{
    area->g_x = array[0];
    area->g_y = array[1];
    area->g_w = (short)(array[2] - array[0] + 1);
    area->g_h = (short)(array[3] - array[1] + 1);
    return area;
}

short *grect_to_array(const GRECT *area, short *array)
{
    array[0] = area->g_x;
    array[1] = area->g_y;
    array[2] = (short)(area->g_x + area->g_w - 1);
    array[3] = (short)(area->g_y + area->g_h - 1);
    return array;
}

/* ---- the AES ---------------------------------------------------------------- */

short form_center_grect(OBJECT *tree, GRECT *r)
{
    return form_center(tree, &r->g_x, &r->g_y, &r->g_w, &r->g_h);
}

short form_dial_grect(short flag, const GRECT *l, const GRECT *b)
{
    return form_dial(flag, l->g_x, l->g_y, l->g_w, l->g_h, b->g_x, b->g_y, b->g_w, b->g_h);
}

short graf_growbox_grect(const GRECT *in, const GRECT *out)
{
    return graf_growbox(in->g_x, in->g_y, in->g_w, in->g_h, out->g_x, out->g_y, out->g_w, out->g_h);
}

short graf_shrinkbox_grect(const GRECT *in, const GRECT *out)
{
    return graf_shrinkbox(in->g_x, in->g_y, in->g_w, in->g_h, out->g_x, out->g_y, out->g_w, out->g_h);
}

short objc_change_grect(OBJECT *tree, short obj, short depth, const GRECT *c, short newstate, short redraw)
{
    return objc_change(tree, obj, depth, c->g_x, c->g_y, c->g_w, c->g_h, newstate, redraw);
}

short objc_draw_grect(OBJECT *tree, short start, short depth, const GRECT *c)
{
    return objc_draw(tree, start, depth, c->g_x, c->g_y, c->g_w, c->g_h);
}

short wind_calc_grect(short type, short kind, const GRECT *in, GRECT *out)
{
    return wind_calc(type, kind, in->g_x, in->g_y, in->g_w, in->g_h, &out->g_x, &out->g_y, &out->g_w, &out->g_h);
}

short wind_create_grect(short kind, const GRECT *r)
{
    return wind_create(kind, r->g_x, r->g_y, r->g_w, r->g_h);
}

short wind_open_grect(short handle, const GRECT *r)
{
    return wind_open(handle, r->g_x, r->g_y, r->g_w, r->g_h);
}

/* XaAES's: the window's place as asked (no other place is offered here) */
short wind_xcreate_grect(short kind, const GRECT *r, GRECT *ret)
{
    if (ret)
        *ret = *r;
    return wind_create_grect(kind, r);
}

short wind_get_int(short handle, short field, short *w1)
{
    short d;
    return wind_get(handle, field, w1, &d, &d, &d);
}

/* a pointer through wind_get and wind_set: four words, low first (abi.md §8) */
short wind_get_ptr(short handle, short field, void **v)
{
    short w[4];
    short r = wind_get(handle, field, &w[0], &w[1], &w[2], &w[3]);
    uint64_t p = 0;
    for (int i = 3; i >= 0; i--)
        p = p << 16 | (uint16_t)w[i];
    *v = (void *)(uintptr_t)p;
    return r;
}

short wind_set_int(short handle, short field, short w1)
{
    return wind_set(handle, field, w1, 0, 0, 0);
}

short wind_set_ptr(short handle, short field, void *v)
{
    return wind_set_str(handle, field, (const char *)v);
}

/* WF_NEWDESK's tree and root: OpenTOS's desktop is drawn by its owner, so
 * the tree says only that the program takes the desktop (or, NULL, gives
 * it up) */
short wind_set_ptr_int(short handle, short field, void *v, short w)
{
    (void)w;
    return wind_set_ptr(handle, field, v);
}

short wind_xget_grect(short handle, short field, const GRECT *clip, GRECT *r)
{
    (void)handle, (void)field, (void)clip, (void)r;
    return 0;
}

short wind_xset_grect(short handle, short field, const GRECT *s, GRECT *r)
{
    (void)handle, (void)field, (void)s, (void)r;
    return 0;
}

/* MagiC's: the window's parts drawn again -- the AES draws them itself */
short wind_draw(short handle, short start)
{
    (void)handle, (void)start;
    return 1;
}

short evnt_multi_fast(const EVMULT_IN *in, short msg[], EVMULT_OUT *out)
{
    unsigned long ms = (unsigned long)(uint16_t)in->emi_thigh << 16 | (uint16_t)in->emi_tlow;
    out->emo_events = evnt_multi(in->emi_flags, in->emi_bclicks, in->emi_bmask, in->emi_bstate, in->emi_m1leave,
                                 in->emi_m1.g_x, in->emi_m1.g_y, in->emi_m1.g_w, in->emi_m1.g_h, in->emi_m2leave,
                                 in->emi_m2.g_x, in->emi_m2.g_y, in->emi_m2.g_w, in->emi_m2.g_h, msg, ms,
                                 &out->emo_mouse.p_x, &out->emo_mouse.p_y, &out->emo_mbutton, &out->emo_kmeta,
                                 &out->emo_kreturn, &out->emo_mclicks);
    return out->emo_events;
}

/* MagiC's: evnt_multi's answer in an EVNT */
short EVNT_multi(short evtypes, short nclicks, short bmask, short bstate, const MOBLK *m1, const MOBLK *m2,
                 unsigned long ms, EVNT *e)
{
    static const MOBLK none;
    if (!m1)
        m1 = &none;
    if (!m2)
        m2 = &none;
    e->mwhich = evnt_multi(evtypes, nclicks, bmask, bstate, m1->m_out, m1->m_x, m1->m_y, m1->m_w, m1->m_h,
                           m2->m_out, m2->m_x, m2->m_y, m2->m_w, m2->m_h, e->msg, ms, &e->mx, &e->my,
                           &e->mbutton, &e->kstate, &e->key, &e->mclicks);
    return e->mwhich;
}

short _appl_yield(void)
{
    return appl_yield();
}

short appl_getinfo_str(short type, char *out1, char *out2, char *out3, char *out4)
{
    (void)type, (void)out1, (void)out2, (void)out3, (void)out4;
    return 0;
}

/* Let 'em Fly's and FlyDials' forms: the AES's own, which move already */
short form_xdial(short flag, short lx, short ly, short lw, short lh, short bx, short by, short bw, short bh,
                 void **flydial)
{
    if (flydial)
        *flydial = NULL;
    return form_dial(flag, lx, ly, lw, lh, bx, by, bw, bh);
}

short form_xdial_grect(short flag, const GRECT *l, const GRECT *b, void **flydial)
{
    return form_xdial(flag, l->g_x, l->g_y, l->g_w, l->g_h, b->g_x, b->g_y, b->g_w, b->g_h, flydial);
}

short form_xdo(OBJECT *tree, short start, short *lastcrsr, XDO_INF *tabs, void *flydial)
{
    (void)tabs, (void)flydial;
    short r = form_do(tree, start);
    if (lastcrsr)
        *lastcrsr = 0;
    return r;
}

short fsel_boxinput(char *path, char *file, short *button, const char *title, FSEL_CALLBACK cb)
{
    (void)cb;
    return fsel_exinput(path, file, button, title);
}

short graf_mbox(short w, short h, short sx, short sy, short dx, short dy)
{
    return graf_movebox(w, h, sx, sy, dx, dy);
}

/* the VDI's device: the screen, 1 */
short graf_xhandle(short *wchar, short *hchar, short *wbox, short *hbox, short *device)
{
    if (device)
        *device = 1;
    return graf_handle(wchar, hchar, wbox, hbox);
}

short menu_click(short click, short setit)
{
    (void)click, (void)setit;
    return 0;                                   /* menus drop down when pointed at */
}

short menu_unregister(short ap_id)
{
    (void)ap_id;
    return 1;
}

short objc_xedit(OBJECT *tree, short obj, short key, short *idx, short kind, GRECT *r)
{
    (void)r;
    return objc_edit(tree, obj, key, idx, kind);
}

short shel_help(short mode, const char *file, const char *key)
{
    (void)mode, (void)file, (void)key;
    return 0;
}

/* MagiC's print dialog and NVDI's printers are AES.SLB's and VDI.SLB's (D117) */

/* ---- the VDI ----------------------------------------------------------------- */

void vs_clip_off(short handle)
{
    short pxy[4] = { 0 };
    vs_clip(handle, 0, pxy);
}

void vs_clip_pxy(short handle, PXY pxy[])
{
    vs_clip(handle, 1, (short *)pxy);
}

/* OpenTOS's VDI draws its fonts at any size: FONTGDOS's answer */
short vq_gdos(void)
{
    return 1;
}

long vq_vgdos(void)
{
    return GDOS_FNT;
}

void v_gtextn(short handle, short x, short y, const char *str, short num)
{
    char buf[512];
    size_t n = num < 0 ? 0 : (size_t)num;
    if (n >= sizeof buf)
        n = sizeof buf - 1;
    memcpy(buf, str, n);
    buf[n] = 0;
    v_gtext(handle, x, y, buf);
}

void v_ftext(short handle, short x, short y, const char *str)
{
    v_gtext(handle, x, y, (char *)str);
}

void v_ftext_offset(short handle, short x, short y, const char *str, const short *offset)
{
    (void)offset;
    v_gtext(handle, x, y, (char *)str);
}

/* the size as points; the cell's sizes from the text's attributes */
short vst_arbpt(short handle, short point, short *wchar, short *hchar, short *wcell, short *hcell)
{
    return vst_point(handle, point, wchar, hchar, wcell, hcell);
}

long vst_arbpt32(short handle, long point, short *wchar, short *hchar, short *wcell, short *hcell)
{
    return (long)vst_point(handle, (short)(point >> 16), wchar, hchar, wcell, hcell) << 16;
}

/* the width as asked: the VDI keeps a font's own proportions */
short vst_setsize(short handle, short width, short *wchar, short *hchar, short *wcell, short *hcell)
{
    short a[10];
    vqt_attributes(handle, a);
    *wchar = a[6];
    *hchar = a[7];
    *wcell = a[8];
    *hcell = a[9];
    return width;
}

long vst_setsize32(short handle, long width, short *wchar, short *hchar, short *wcell, short *hcell)
{
    return (long)vst_setsize(handle, (short)(width >> 16), wchar, hchar, wcell, hcell) << 16;
}

void vqt_extentn(short handle, const char *str, short num, short extent[])
{
    char buf[512];
    size_t n = num < 0 ? 0 : (size_t)num;
    if (n >= sizeof buf)
        n = sizeof buf - 1;
    memcpy(buf, str, n);
    buf[n] = 0;
    vqt_extent(handle, buf, extent);
}

void vqt_f_extent(short handle, const char *str, short extent[])
{
    vqt_extent(handle, (char *)str, extent);
}

/* the text's box where v_gtext at (x, y) would draw it: its left on x,
 * its base line on y */
void vqt_real_extent(short handle, short x, short y, const char *str, short extent[])
{
    short e[8];
    vqt_extent(handle, (char *)str, e);
    short w = 0, h = 0;
    for (int i = 0; i < 8; i += 2) {
        if (e[i] > w)
            w = e[i];
        if (e[i + 1] > h)
            h = e[i + 1];
    }
    short p[8] = { x, y, (short)(x + w), y, (short)(x + w), (short)(y - h), x, (short)(y - h) };
    memcpy(extent, p, sizeof p);
}

/* the outline fonts TrueType's and OpenType's (4), GDOS's .FNT files bitmaps (1); flags bit 0 monospaced */
short vqt_ext_name(short handle, short index, char *name, short *font_format, short *flags)
{
    short id = vqt_name(handle, index, name), mono = 0;
    vqt_xname(handle, index, NULL, NULL, NULL, NULL, NULL, &mono);
    if (font_format)
        *font_format = mono < 0 ? 1 : 4;
    if (flags)
        *flags = mono > 0;
    return id;
}

/* the number of fonts: the workstation's own and those vst_load_fonts loaded (vq_extnd's work_out[10], D118) */
static short font_count(short handle)
{
    short wo[57];
    vq_extnd(handle, 0, wo);
    return wo[10];
}

short vqt_xfntinfo(short handle, short flags, short id, short index, XFNT_INFO *info)
{
    (void)flags;
    char name[64];
    short n = font_count(handle);
    if (!index)
        for (short i = 1; i <= n && !index; i++)
            if (vqt_name(handle, i, name) == id)
                index = i;
    if (!index || index > n)
        return 0;
    memset(info, 0, sizeof *info);
    info->size = sizeof *info;
    info->id = vqt_name(handle, index, name);
    info->index = index;
    info->format = 4;
    /* the family and the style as the font has them (D99); the full name "Family Style" */
    vqt_xname(handle, index, info->family_name, info->style_name, NULL, NULL, NULL, NULL);
    if (strcmp(info->style_name, "Regular"))
        snprintf(info->font_name, sizeof(info->font_name), "%.24s %.24s", info->family_name, info->style_name);
    else
        snprintf(info->font_name, sizeof(info->font_name), "%s", info->family_name);
    return info->id;
}

short vqt_name_and_id(short handle, short font_format, char *font_name, char *ret_name)
{
    (void)font_format;
    char name[64];
    short n = font_count(handle);
    for (short i = 1; i <= n; i++) {
        short id = vqt_name(handle, i, name);
        name[32] = 0;
        if (!strncmp(name, font_name, 32)) {
            if (ret_name)
                strcpy(ret_name, name);
            return id;
        }
    }
    return -1;
}

void vqt_fontheader(short handle, char *buffer, char *pathname)
{
    (void)handle;
    if (buffer)
        memset(buffer, 0, 88);
    if (pathname)
        pathname[0] = 0;
}

void vqt_devinfo(short handle, short device, short *dev_busy, char *file_name, char *device_name)
{
    (void)handle;
    if (dev_busy)
        *dev_busy = device == 1;
    if (file_name)
        strcpy(file_name, device == 1 ? "SCREEN" : "");
    if (device_name)
        strcpy(device_name, device == 1 ? "Screen" : "");
}

/* the screen's pixels: packed and direct above 8 planes */
void vq_scrninfo(short handle, short *work_out)
{
    short wo[57];
    vq_extnd(handle, 1, wo);
    short planes = wo[4];
    memset(work_out, 0, 272 * sizeof(short));
    work_out[0] = planes > 8 ? 2 : 0;
    work_out[1] = planes > 8 ? 2 : 1;
    work_out[2] = planes;
    long colours = planes >= 32 ? 1L << 24 : 1L << planes;
    work_out[3] = (short)(colours >> 16);
    work_out[4] = (short)colours;
    if (planes >= 24) {
        work_out[8] = work_out[9] = work_out[10] = 8;
    }
}

/* the VDI's text as words: gemlib's own helpers, byte for byte */
short vdi_str2array(const char *src, short *des)
{
    short n = 0;
    while (*src)
        *des++ = (unsigned char)*src++, n++;
    return n;
}

short vdi_str2array_n(const char *src, short *des, int nmax)
{
    short n = 0;
    while (*src && n < nmax)
        *des++ = (unsigned char)*src++, n++;
    return n;
}

short vdi_array2str(const short *src, char *des, short len)
{
    short n = 0;
    while (n < len && src[n])
        des[n] = (char)src[n], n++;
    des[n] = 0;
    return n;
}

short vdi_wstrlen(const short *wstr)
{
    short n = 0;
    while (wstr[n])
        n++;
    return n;
}

/* ---- the mt_ forms of the calls above ---------------------------------------- */

#define MT(ret, name, params, args)         \
    ret mt_##name params                    \
    {                                       \
        (void)global_aes;                   \
        return name args;                   \
    }

MT(short, form_center_grect, (OBJECT *t, GRECT *r, short *global_aes), (t, r))
MT(short, form_dial_grect, (short f, const GRECT *l, const GRECT *b, short *global_aes), (f, l, b))
MT(short, graf_growbox_grect, (const GRECT *i, const GRECT *o, short *global_aes), (i, o))
MT(short, graf_shrinkbox_grect, (const GRECT *i, const GRECT *o, short *global_aes), (i, o))
MT(short, objc_change_grect, (OBJECT *t, short o, short d, const GRECT *c, short n, short r, short *global_aes),
   (t, o, d, c, n, r))
MT(short, objc_draw_grect, (OBJECT *t, short s, short d, const GRECT *c, short *global_aes), (t, s, d, c))
MT(short, wind_calc_grect, (short t, short k, const GRECT *i, GRECT *o, short *global_aes), (t, k, i, o))
MT(short, wind_create_grect, (short k, const GRECT *r, short *global_aes), (k, r))
MT(short, wind_open_grect, (short h, const GRECT *r, short *global_aes), (h, r))
MT(short, wind_xcreate_grect, (short k, const GRECT *r, GRECT *o, short *global_aes), (k, r, o))
MT(short, wind_get_int, (short h, short f, short *w, short *global_aes), (h, f, w))
MT(short, wind_get_ptr, (short h, short f, void **v, short *global_aes), (h, f, v))
MT(short, wind_set_int, (short h, short f, short w, short *global_aes), (h, f, w))
MT(short, wind_set_ptr, (short h, short f, void *v, short *global_aes), (h, f, v))
MT(short, wind_set_ptr_int, (short h, short f, void *v, short w, short *global_aes), (h, f, v, w))
MT(short, wind_xget_grect, (short h, short f, const GRECT *c, GRECT *r, short *global_aes), (h, f, c, r))
MT(short, wind_xset_grect, (short h, short f, const GRECT *s, GRECT *r, short *global_aes), (h, f, s, r))
MT(short, wind_draw, (short h, short s, short *global_aes), (h, s))
MT(short, evnt_multi_fast, (const EVMULT_IN *i, short m[], EVMULT_OUT *o, short *global_aes), (i, m, o))
MT(short, EVNT_multi,
   (short t, short n, short m, short s, const MOBLK *a, const MOBLK *b, unsigned long ms, EVNT *e, short *global_aes),
   (t, n, m, s, a, b, ms, e))
MT(short, appl_getinfo_str, (short t, char *a, char *b, char *c, char *d, short *global_aes), (t, a, b, c, d))
MT(short, form_xdial,
   (short f, short a, short b, short c, short d, short e, short g, short h, short i, void **y, short *global_aes),
   (f, a, b, c, d, e, g, h, i, y))
MT(short, form_xdial_grect, (short f, const GRECT *l, const GRECT *b, void **y, short *global_aes), (f, l, b, y))
MT(short, form_xdo, (OBJECT *t, short s, short *l, XDO_INF *x, void *y, short *global_aes), (t, s, l, x, y))
MT(short, fsel_boxinput, (char *p, char *f, short *b, const char *t, FSEL_CALLBACK c, short *global_aes),
   (p, f, b, t, c))
MT(short, graf_mbox, (short w, short h, short a, short b, short c, short d, short *global_aes), (w, h, a, b, c, d))
MT(short, graf_xhandle, (short *a, short *b, short *c, short *d, short *e, short *global_aes), (a, b, c, d, e))
MT(short, menu_click, (short c, short s, short *global_aes), (c, s))
MT(short, menu_unregister, (short a, short *global_aes), (a))
MT(short, objc_xedit, (OBJECT *t, short o, short k, short *i, short n, GRECT *r, short *global_aes),
   (t, o, k, i, n, r))
MT(short, shel_help, (short m, const char *f, const char *k, short *global_aes), (m, f, k))
MT(PRN_DIALOG *, pdlg_create, (short f, short *global_aes), (f))
MT(short, pdlg_delete, (PRN_DIALOG *d, short *global_aes), (d))
MT(short, pdlg_open,
   (PRN_DIALOG *d, PRN_SETTINGS *s, const char *n, short f, short x, short y, short *global_aes),
   (d, s, n, f, x, y))
MT(short, pdlg_close, (PRN_DIALOG *d, short *x, short *y, short *global_aes), (d, x, y))
MT(long, pdlg_get_setsize, (short *global_aes), ())
MT(short, pdlg_add_printers, (PRN_DIALOG *d, DRV_INFO *i, short *global_aes), (d, i))
MT(short, pdlg_remove_printers, (PRN_DIALOG *d, short *global_aes), (d))
MT(short, pdlg_update, (PRN_DIALOG *d, const char *n, short *global_aes), (d, n))
MT(short, pdlg_add_sub_dialogs, (PRN_DIALOG *d, PDLG_SUB *s, short *global_aes), (d, s))
MT(short, pdlg_remove_sub_dialogs, (PRN_DIALOG *d, short *global_aes), (d))
MT(PRN_SETTINGS *, pdlg_new_settings, (PRN_DIALOG *d, short *global_aes), (d))
MT(short, pdlg_free_settings, (PRN_SETTINGS *s, short *global_aes), (s))
MT(short, pdlg_dflt_settings, (PRN_DIALOG *d, PRN_SETTINGS *s, short *global_aes), (d, s))
MT(short, pdlg_validate_settings, (PRN_DIALOG *d, PRN_SETTINGS *s, short *global_aes), (d, s))
MT(short, pdlg_use_settings, (PRN_DIALOG *d, PRN_SETTINGS *s, short *global_aes), (d, s))
MT(short, pdlg_save_default_settings, (PRN_DIALOG *d, PRN_SETTINGS *s, short *global_aes), (d, s))
MT(short, pdlg_evnt, (PRN_DIALOG *d, PRN_SETTINGS *s, EVNT *e, short *b, short *global_aes), (d, s, e, b))
MT(short, pdlg_do, (PRN_DIALOG *d, PRN_SETTINGS *s, const char *n, short f, short *global_aes), (d, s, n, f))
