/* OpenTOS -- GEMLIB.SLB: gemlib's mt_ forms of <aes.h>'s calls (D86).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each takes the caller's global[] last, as gemlib's do for its threads.
 * OpenTOS's AES keeps the program's own (_GemParBlk_global); after the
 * calls that change it -- appl_init, the resource's -- it is copied into
 * the caller's array, gemlib's AES_GLOBMAX words.  Made from gemlib's
 * declarations and <aes.h>'s by a script, once (doc/gemlib.md).
 */
#include <gem.h>
#include <string.h>

short gl_apid = -1;                     /* gemlib's: set by appl_init */
short gl_ap_version;

static void copy_global(short *g)
{
    if (g && g != _GemParBlk_global)
        memcpy(g, _GemParBlk_global, AES_GLOBMAX * sizeof(short));
}

short mt_appl_bvset(short a0, short a1, short *global_aes)
{
    (void)global_aes;
    return appl_bvset(a0, a1);
}

short mt_appl_control(short a0, short a1, void *a2, short *global_aes)
{
    (void)global_aes;
    return appl_control(a0, a1, a2);
}

short mt_appl_exit(short *global_aes)
{
    (void)global_aes;
    return appl_exit();
}

short mt_appl_find(const char *a0, short *global_aes)
{
    (void)global_aes;
    return appl_find(a0);
}

short mt_appl_getinfo(short a0, short *a1, short *a2, short *a3, short *a4, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    return appl_getinfo(a0, a1, a2, a3, a4);
}

short mt_appl_init(short *global_aes)
{
    short r = (appl_init)();
    gl_apid = r;
    gl_ap_version = _GemParBlk_global[0];
    copy_global(global_aes);
    return r;
}

short mt_appl_read(short a0, short a1, void *a2, short *global_aes)
{
    (void)global_aes;
    return appl_read(a0, a1, a2);
}

short mt_appl_search(short a0, char *a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return appl_search(a0, a1, a2, a3);
}

short mt_appl_tplay(void *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return appl_tplay(a0, a1, a2);
}

short mt_appl_trecord(void *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return appl_trecord(a0, a1);
}

short mt_appl_write(short a0, short a1, void *a2, short *global_aes)
{
    (void)global_aes;
    return appl_write(a0, a1, a2);
}

short mt_appl_yield(short *global_aes)
{
    (void)global_aes;
    return appl_yield();
}

void mt_edit_close(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    edit_close(a0, a1);
}

XEDITINFO * mt_edit_create(short *global_aes)
{
    (void)global_aes;
    return edit_create();
}

short mt_edit_cursor(OBJECT *a0, short a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    return edit_cursor(a0, a1, a2, a3);
}

void mt_edit_delete(XEDITINFO *a0, short *global_aes)
{
    (void)global_aes;
    edit_delete(a0);
}

short mt_edit_evnt(OBJECT *a0, short a1, short a2, EVNT *a3, long *a4, short *global_aes)
{
    (void)global_aes;
    long _d4[16];
    if (!a4)
        a4 = _d4;
    return edit_evnt(a0, a1, a2, a3, a4);
}

short mt_edit_get_buf(OBJECT *a0, short a1, char **a2, long *a3, long *a4, short *global_aes)
{
    (void)global_aes;
    long _d3[16];
    if (!a3)
        a3 = _d3;
    long _d4[16];
    if (!a4)
        a4 = _d4;
    return edit_get_buf(a0, a1, a2, a3, a4);
}

short mt_edit_get_colour(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return edit_get_colour(a0, a1, a2, a3);
}

short mt_edit_get_cursor(OBJECT *a0, short a1, char **a2, short *global_aes)
{
    (void)global_aes;
    return edit_get_cursor(a0, a1, a2);
}

short mt_edit_get_dirty(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return edit_get_dirty(a0, a1);
}

short mt_edit_get_font(OBJECT *a0, short a1, short *a2, short *a3, short *a4, short *a5, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return edit_get_font(a0, a1, a2, a3, a4, a5);
}

short mt_edit_get_format(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return edit_get_format(a0, a1, a2, a3);
}

void mt_edit_get_scrollinfo(OBJECT *a0, short a1, long *a2, long *a3, short *a4, short *a5, short *a6, short *a7, short *a8, short *global_aes)
{
    (void)global_aes;
    long _d2[16];
    if (!a2)
        a2 = _d2;
    long _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    short _d6[16];
    if (!a6)
        a6 = _d6;
    short _d7[16];
    if (!a7)
        a7 = _d7;
    short _d8[16];
    if (!a8)
        a8 = _d8;
    edit_get_scrollinfo(a0, a1, a2, a3, a4, a5, a6, a7, a8);
}

void mt_edit_get_sel(OBJECT *a0, short a1, char **a2, char **a3, short *global_aes)
{
    (void)global_aes;
    edit_get_sel(a0, a1, a2, a3);
}

short mt_edit_open(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return edit_open(a0, a1);
}

void mt_edit_set_buf(OBJECT *a0, short a1, char *a2, long a3, short *global_aes)
{
    (void)global_aes;
    edit_set_buf(a0, a1, a2, a3);
}

void mt_edit_set_colour(OBJECT *a0, short a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    edit_set_colour(a0, a1, a2, a3);
}

void mt_edit_set_cursor(OBJECT *a0, short a1, char *a2, short *global_aes)
{
    (void)global_aes;
    edit_set_cursor(a0, a1, a2);
}

void mt_edit_set_dirty(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    edit_set_dirty(a0, a1, a2);
}

void mt_edit_set_font(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short *global_aes)
{
    (void)global_aes;
    edit_set_font(a0, a1, a2, a3, a4, a5);
}

void mt_edit_set_format(OBJECT *a0, short a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    edit_set_format(a0, a1, a2, a3);
}

short mt_evnt_button(short a0, short a1, short a2, short *a3, short *a4, short *a5, short *a6, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    short _d6[16];
    if (!a6)
        a6 = _d6;
    return evnt_button(a0, a1, a2, a3, a4, a5, a6);
}

short mt_evnt_dclick(short a0, short a1, short *global_aes)
{
    (void)global_aes;
    return evnt_dclick(a0, a1);
}

short mt_evnt_keybd(short *global_aes)
{
    (void)global_aes;
    return evnt_keybd();
}

short mt_evnt_mesag(short *a0, short *global_aes)
{
    (void)global_aes;
    short _d0[16];
    if (!a0)
        a0 = _d0;
    return evnt_mesag(a0);
}

short mt_evnt_mouse(short a0, short a1, short a2, short a3, short a4, short *a5, short *a6, short *a7, short *a8, short *global_aes)
{
    (void)global_aes;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    short _d6[16];
    if (!a6)
        a6 = _d6;
    short _d7[16];
    if (!a7)
        a7 = _d7;
    short _d8[16];
    if (!a8)
        a8 = _d8;
    return evnt_mouse(a0, a1, a2, a3, a4, a5, a6, a7, a8);
}

short mt_evnt_multi(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short a9, short a10, short a11, short a12, short a13, short *a14, unsigned long a15, short *a16, short *a17, short *a18, short *a19, short *a20, short *a21, short *global_aes)
{
    (void)global_aes;
    short _d14[16];
    if (!a14)
        a14 = _d14;
    short _d16[16];
    if (!a16)
        a16 = _d16;
    short _d17[16];
    if (!a17)
        a17 = _d17;
    short _d18[16];
    if (!a18)
        a18 = _d18;
    short _d19[16];
    if (!a19)
        a19 = _d19;
    short _d20[16];
    if (!a20)
        a20 = _d20;
    short _d21[16];
    if (!a21)
        a21 = _d21;
    return evnt_multi(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19, a20, a21);
}

short mt_evnt_timer(unsigned long a0, short *global_aes)
{
    (void)global_aes;
    return evnt_timer(a0);
}

short mt_fnts_add(FNT_DIALOG *a0, FNTS_ITEM *a1, short *global_aes)
{
    (void)global_aes;
    return fnts_add(a0, a1);
}

short mt_fnts_close(FNT_DIALOG *a0, short *a1, short *a2, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    return fnts_close(a0, a1, a2);
}

FNT_DIALOG * mt_fnts_create(short a0, short a1, short a2, short a3, const char *a4, const char *a5, short *global_aes)
{
    (void)global_aes;
    return fnts_create(a0, a1, a2, a3, a4, a5);
}

short mt_fnts_delete(FNT_DIALOG *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return fnts_delete(a0, a1);
}

short mt_fnts_do(FNT_DIALOG *a0, short a1, long a2, long a3, long a4, short *a5, long *a6, long *a7, long *a8, short *global_aes)
{
    (void)global_aes;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    long _d6[16];
    if (!a6)
        a6 = _d6;
    long _d7[16];
    if (!a7)
        a7 = _d7;
    long _d8[16];
    if (!a8)
        a8 = _d8;
    return fnts_do(a0, a1, a2, a3, a4, a5, a6, a7, a8);
}

short mt_fnts_evnt(FNT_DIALOG *a0, EVNT *a1, short *a2, short *a3, long *a4, long *a5, long *a6, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    long _d4[16];
    if (!a4)
        a4 = _d4;
    long _d5[16];
    if (!a5)
        a5 = _d5;
    long _d6[16];
    if (!a6)
        a6 = _d6;
    return fnts_evnt(a0, a1, a2, a3, a4, a5, a6);
}

short mt_fnts_get_info(FNT_DIALOG *a0, long a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return fnts_get_info(a0, a1, a2, a3);
}

short mt_fnts_get_name(FNT_DIALOG *a0, long a1, char *a2, char *a3, char *a4, short *global_aes)
{
    (void)global_aes;
    return fnts_get_name(a0, a1, a2, a3, a4);
}

short mt_fnts_get_no_styles(FNT_DIALOG *a0, long a1, short *global_aes)
{
    (void)global_aes;
    return fnts_get_no_styles(a0, a1);
}

long mt_fnts_get_style(FNT_DIALOG *a0, long a1, short a2, short *global_aes)
{
    (void)global_aes;
    return fnts_get_style(a0, a1, a2);
}

short mt_fnts_open(FNT_DIALOG *a0, short a1, short a2, short a3, long a4, long a5, long a6, short *global_aes)
{
    (void)global_aes;
    return fnts_open(a0, a1, a2, a3, a4, a5, a6);
}

void mt_fnts_remove(FNT_DIALOG *a0, short *global_aes)
{
    (void)global_aes;
    fnts_remove(a0);
}

short mt_fnts_update(FNT_DIALOG *a0, short a1, long a2, long a3, long a4, short *global_aes)
{
    (void)global_aes;
    return fnts_update(a0, a1, a2, a3, a4);
}

short mt_form_alert(short a0, const char *a1, short *global_aes)
{
    (void)global_aes;
    return form_alert(a0, a1);
}

short mt_form_button(OBJECT *a0, short a1, short a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return form_button(a0, a1, a2, a3);
}

short mt_form_center(OBJECT *a0, short *a1, short *a2, short *a3, short *a4, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    return form_center(a0, a1, a2, a3, a4);
}

short mt_form_dial(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short *global_aes)
{
    (void)global_aes;
    return form_dial(a0, a1, a2, a3, a4, a5, a6, a7, a8);
}

short mt_form_do(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return form_do(a0, a1);
}

short mt_form_error(short a0, short *global_aes)
{
    (void)global_aes;
    return form_error(a0);
}

short mt_form_keybd(OBJECT *a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes)
{
    (void)global_aes;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return form_keybd(a0, a1, a2, a3, a4, a5);
}

short mt_form_popup(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return form_popup(a0, a1, a2);
}

short mt_form_wbutton(OBJECT *a0, short a1, short a2, short *a3, short a4, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return form_wbutton(a0, a1, a2, a3, a4);
}

short mt_form_wkeybd(OBJECT *a0, short a1, short a2, short a3, short *a4, short *a5, short a6, short *global_aes)
{
    (void)global_aes;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return form_wkeybd(a0, a1, a2, a3, a4, a5, a6);
}

short mt_form_xerr(long a0, const char *a1, short *global_aes)
{
    (void)global_aes;
    return form_xerr(a0, a1);
}

short mt_fsel_exinput(char *a0, char *a1, short *a2, const char *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    return fsel_exinput(a0, a1, a2, a3);
}

short mt_fsel_input(char *a0, char *a1, short *a2, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    return fsel_input(a0, a1, a2);
}

short mt_fslx_close(XFSL_DIALOG *a0, short *global_aes)
{
    (void)global_aes;
    return fslx_close((void *)a0);
}

XFSL_DIALOG * mt_fslx_do(const char *a0, char *a1, short a2, char *a3, short a4, const char *a5, XFSL_FILTER a6, char *a7, short *a8, short a9, short *a10, short *a11, char **a12, short *global_aes)
{
    (void)global_aes;
    short _d8[16];
    if (!a8)
        a8 = _d8;
    short _d10[16];
    if (!a10)
        a10 = _d10;
    short _d11[16];
    if (!a11)
        a11 = _d11;
    return (XFSL_DIALOG *)fslx_do(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12);
}

short mt_fslx_evnt(XFSL_DIALOG *a0, EVNT *a1, char *a2, char *a3, short *a4, short *a5, short *a6, char **a7, short *global_aes)
{
    (void)global_aes;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    short _d6[16];
    if (!a6)
        a6 = _d6;
    return fslx_evnt((void *)a0, a1, a2, a3, a4, a5, a6, a7);
}

short mt_fslx_getnxtfile(XFSL_DIALOG *a0, char *a1, short *global_aes)
{
    (void)global_aes;
    return fslx_getnxtfile((void *)a0, a1);
}

XFSL_DIALOG * mt_fslx_open(const char *a0, short a1, short a2, short *a3, char *a4, short a5, char *a6, short a7, const char *a8, XFSL_FILTER a9, char *a10, short a11, short a12, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return (XFSL_DIALOG *)fslx_open(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12);
}

short mt_fslx_set_flags(short a0, short *a1, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    return fslx_set_flags(a0, a1);
}

short mt_graf_dragbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *a8, short *a9, short *global_aes)
{
    (void)global_aes;
    short _d8[16];
    if (!a8)
        a8 = _d8;
    short _d9[16];
    if (!a9)
        a9 = _d9;
    return graf_dragbox(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9);
}

short mt_graf_growbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *global_aes)
{
    (void)global_aes;
    return graf_growbox(a0, a1, a2, a3, a4, a5, a6, a7);
}

short mt_graf_handle(short *a0, short *a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d0[16];
    if (!a0)
        a0 = _d0;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return graf_handle(a0, a1, a2, a3);
}

short mt_graf_mkstate(short *a0, short *a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d0[16];
    if (!a0)
        a0 = _d0;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return graf_mkstate(a0, a1, a2, a3);
}

short mt_graf_mouse(short a0, const MFORM *a1, short *global_aes)
{
    (void)global_aes;
    return graf_mouse(a0, a1);
}

short mt_graf_rubberbox(short a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes)
{
    (void)global_aes;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return graf_rubberbox(a0, a1, a2, a3, a4, a5);
}

short mt_graf_shrinkbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *global_aes)
{
    (void)global_aes;
    return graf_shrinkbox(a0, a1, a2, a3, a4, a5, a6, a7);
}

short mt_graf_slidebox(OBJECT *a0, short a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    return graf_slidebox(a0, a1, a2, a3);
}

short mt_graf_watchbox(OBJECT *a0, short a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    return graf_watchbox(a0, a1, a2, a3);
}

short mt_graf_wwatchbox(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes)
{
    (void)global_aes;
    return graf_wwatchbox(a0, a1, a2, a3, a4);
}

void mt_lbox_ascroll_to(LIST_BOX *a0, short a1, GRECT *a2, GRECT *a3, short *global_aes)
{
    (void)global_aes;
    lbox_ascroll_to(a0, a1, a2, a3);
}

void mt_lbox_bscroll_to(LIST_BOX *a0, short a1, GRECT *a2, GRECT *a3, short *global_aes)
{
    (void)global_aes;
    lbox_bscroll_to(a0, a1, a2, a3);
}

short mt_lbox_cnt_items(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_cnt_items(a0);
}

LIST_BOX * mt_lbox_create(OBJECT *a0, SLCT_ITEM a1, SET_ITEM a2, LBOX_ITEM *a3, short a4, short a5, const short *a6, const short *a7, short a8, short a9, void *a10, DIALOG *a11, short a12, short a13, short a14, short a15, short *global_aes)
{
    (void)global_aes;
    return lbox_create(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15);
}

short mt_lbox_delete(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_delete(a0);
}

short mt_lbox_do(LIST_BOX *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return lbox_do(a0, a1);
}

void mt_lbox_free_items(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    lbox_free_items(a0);
}

void mt_lbox_free_list(LBOX_ITEM *a0, short *global_aes)
{
    (void)global_aes;
    lbox_free_list(a0);
}

short mt_lbox_get_afirst(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_afirst(a0);
}

short mt_lbox_get_bentries(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_bentries(a0);
}

short mt_lbox_get_bfirst(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_bfirst(a0);
}

short mt_lbox_get_bvis(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_bvis(a0);
}

short mt_lbox_get_idx(LBOX_ITEM *a0, LBOX_ITEM *a1, short *global_aes)
{
    (void)global_aes;
    return lbox_get_idx(a0, a1);
}

LBOX_ITEM * mt_lbox_get_item(LIST_BOX *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return lbox_get_item(a0, a1);
}

LBOX_ITEM * mt_lbox_get_items(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_items(a0);
}

short mt_lbox_get_slct_idx(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_slct_idx(a0);
}

LBOX_ITEM * mt_lbox_get_slct_item(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_slct_item(a0);
}

OBJECT * mt_lbox_get_tree(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_tree(a0);
}

void * mt_lbox_get_udata(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_udata(a0);
}

short mt_lbox_get_visible(LIST_BOX *a0, short *global_aes)
{
    (void)global_aes;
    return lbox_get_visible(a0);
}

void mt_lbox_set_asldr(LIST_BOX *a0, short a1, GRECT *a2, short *global_aes)
{
    (void)global_aes;
    lbox_set_asldr(a0, a1, a2);
}

void mt_lbox_set_bentries(LIST_BOX *a0, short a1, short *global_aes)
{
    (void)global_aes;
    lbox_set_bentries(a0, a1);
}

void mt_lbox_set_bsldr(LIST_BOX *a0, short a1, GRECT *a2, short *global_aes)
{
    (void)global_aes;
    lbox_set_bsldr(a0, a1, a2);
}

void mt_lbox_set_items(LIST_BOX *a0, LBOX_ITEM *a1, short *global_aes)
{
    (void)global_aes;
    lbox_set_items(a0, a1);
}

void mt_lbox_update(LIST_BOX *a0, GRECT *a1, short *global_aes)
{
    (void)global_aes;
    lbox_update(a0, a1);
}

short mt_menu_attach(short a0, OBJECT *a1, short a2, MENU *a3, short *global_aes)
{
    (void)global_aes;
    return menu_attach(a0, a1, a2, a3);
}

short mt_menu_bar(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return menu_bar(a0, a1);
}

short mt_menu_icheck(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return menu_icheck(a0, a1, a2);
}

short mt_menu_ienable(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return menu_ienable(a0, a1, a2);
}

short mt_menu_istart(short a0, OBJECT *a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    return menu_istart(a0, a1, a2, a3);
}

short mt_menu_popup(MENU *a0, short a1, short a2, MENU *a3, short *global_aes)
{
    (void)global_aes;
    return menu_popup(a0, a1, a2, a3);
}

short mt_menu_register(short a0, const char *a1, short *global_aes)
{
    (void)global_aes;
    return menu_register(a0, a1);
}

short mt_menu_settings(short a0, MN_SET *a1, short *global_aes)
{
    (void)global_aes;
    return menu_settings(a0, a1);
}

short mt_menu_text(OBJECT *a0, short a1, const char *a2, short *global_aes)
{
    (void)global_aes;
    return menu_text(a0, a1, a2);
}

short mt_menu_tnormal(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return menu_tnormal(a0, a1, a2);
}

short mt_objc_add(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return objc_add(a0, a1, a2);
}

short mt_objc_change(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short *global_aes)
{
    (void)global_aes;
    return objc_change(a0, a1, a2, a3, a4, a5, a6, a7, a8);
}

short mt_objc_delete(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return objc_delete(a0, a1);
}

short mt_objc_draw(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short a6, short *global_aes)
{
    (void)global_aes;
    return objc_draw(a0, a1, a2, a3, a4, a5, a6);
}

short mt_objc_edit(OBJECT *a0, short a1, short a2, short *a3, short a4, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return objc_edit(a0, a1, a2, a3, a4);
}

short mt_objc_find(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes)
{
    (void)global_aes;
    return objc_find(a0, a1, a2, a3, a4);
}

short mt_objc_offset(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return objc_offset(a0, a1, a2, a3);
}

short mt_objc_order(OBJECT *a0, short a1, short a2, short *global_aes)
{
    (void)global_aes;
    return objc_order(a0, a1, a2);
}

short mt_objc_sysvar(short a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes)
{
    (void)global_aes;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return objc_sysvar(a0, a1, a2, a3, a4, a5);
}

void mt_objc_wchange(OBJECT *a0, short a1, short a2, GRECT *a3, short a4, short *global_aes)
{
    (void)global_aes;
    (void)objc_wchange(a0, a1, a2, a3, a4);
}

void mt_objc_wdraw(OBJECT *a0, short a1, short a2, GRECT *a3, short a4, short *global_aes)
{
    (void)global_aes;
    (void)objc_wdraw(a0, a1, a2, a3, a4);
}

short mt_objc_wedit(OBJECT *a0, short a1, short a2, short *a3, short a4, short a5, short *global_aes)
{
    (void)global_aes;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    return objc_wedit(a0, a1, a2, a3, a4, a5);
}

short mt_objc_xfind(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes)
{
    (void)global_aes;
    return objc_xfind(a0, a1, a2, a3, a4);
}

short mt_rsrc_free(short *global_aes)
{
    short r = rsrc_free();
    copy_global(global_aes);
    return r;
}

short mt_rsrc_gaddr(short a0, short a1, void *a2, short *global_aes)
{
    (void)global_aes;
    return rsrc_gaddr(a0, a1, a2);
}

short mt_rsrc_load(const char *a0, short *global_aes)
{
    short r = rsrc_load(a0);
    copy_global(global_aes);
    return r;
}

short mt_rsrc_obfix(OBJECT *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return rsrc_obfix(a0, a1);
}

short mt_rsrc_rcfix(void *a0, short *global_aes)
{
    short r = rsrc_rcfix(a0);
    copy_global(global_aes);
    return r;
}

short mt_rsrc_saddr(short a0, short a1, void *a2, short *global_aes)
{
    (void)global_aes;
    return rsrc_saddr(a0, a1, a2);
}

short mt_scrp_clear(short *global_aes)
{
    (void)global_aes;
    return scrp_clear();
}

short mt_scrp_read(char *a0, short *global_aes)
{
    (void)global_aes;
    return scrp_read(a0);
}

short mt_scrp_write(const char *a0, short *global_aes)
{
    (void)global_aes;
    return scrp_write(a0);
}

short mt_shel_envrn(char **a0, const char *a1, short *global_aes)
{
    (void)global_aes;
    return shel_envrn(a0, a1);
}

short mt_shel_find(char *a0, short *global_aes)
{
    (void)global_aes;
    return shel_find(a0);
}

short mt_shel_get(char *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return shel_get(a0, a1);
}

short mt_shel_put(const char *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return shel_put(a0, a1);
}

void mt_shel_rdef(char *a0, char *a1, short *global_aes)
{
    (void)global_aes;
    (void)shel_rdef(a0, a1);
}

short mt_shel_read(char *a0, char *a1, short *global_aes)
{
    (void)global_aes;
    return shel_read(a0, a1);
}

void mt_shel_wdef(const char *a0, const char *a1, short *global_aes)
{
    (void)global_aes;
    (void)shel_wdef(a0, a1);
}

short mt_shel_write(short a0, short a1, short a2, const void *a3, const char *a4, short *global_aes)
{
    (void)global_aes;
    return shel_write(a0, a1, a2, a3, a4);
}

short mt_wdlg_close(DIALOG *a0, short *a1, short *a2, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    return wdlg_close(a0, a1, a2);
}

DIALOG * mt_wdlg_create(HNDL_OBJ a0, OBJECT *a1, void *a2, short a3, void *a4, short a5, short *global_aes)
{
    (void)global_aes;
    return wdlg_create(a0, a1, a2, a3, a4, a5);
}

short mt_wdlg_delete(DIALOG *a0, short *global_aes)
{
    (void)global_aes;
    return wdlg_delete(a0);
}

short mt_wdlg_evnt(DIALOG *a0, EVNT *a1, short *global_aes)
{
    (void)global_aes;
    return wdlg_evnt(a0, a1);
}

short mt_wdlg_get_edit(DIALOG *a0, short *a1, short *global_aes)
{
    (void)global_aes;
    short _d1[16];
    if (!a1)
        a1 = _d1;
    return wdlg_get_edit(a0, a1);
}

short mt_wdlg_get_handle(DIALOG *a0, short *global_aes)
{
    (void)global_aes;
    return wdlg_get_handle(a0);
}

short mt_wdlg_get_tree(DIALOG *a0, OBJECT **a1, GRECT *a2, short *global_aes)
{
    (void)global_aes;
    return wdlg_get_tree(a0, a1, a2);
}

void * mt_wdlg_get_udata(DIALOG *a0, short *global_aes)
{
    (void)global_aes;
    return wdlg_get_udata(a0);
}

short mt_wdlg_open(DIALOG *a0, const char *a1, short a2, short a3, short a4, short a5, void *a6, short *global_aes)
{
    (void)global_aes;
    return wdlg_open(a0, a1, a2, a3, a4, a5, a6);
}

void mt_wdlg_redraw(DIALOG *a0, GRECT *a1, short a2, short a3, short *global_aes)
{
    (void)global_aes;
    wdlg_redraw(a0, a1, a2, a3);
}

short mt_wdlg_set_edit(DIALOG *a0, short a1, short *global_aes)
{
    (void)global_aes;
    return wdlg_set_edit(a0, a1);
}

short mt_wdlg_set_iconify(DIALOG *a0, GRECT *a1, const char *a2, OBJECT *a3, short a4, short *global_aes)
{
    (void)global_aes;
    return wdlg_set_iconify(a0, a1, (char *)a2, a3, a4);
}

short mt_wdlg_set_size(DIALOG *a0, GRECT *a1, short *global_aes)
{
    (void)global_aes;
    return wdlg_set_size(a0, a1);
}

short mt_wdlg_set_tree(DIALOG *a0, OBJECT *a1, short *global_aes)
{
    (void)global_aes;
    return wdlg_set_tree(a0, a1);
}

short mt_wdlg_set_uniconify(DIALOG *a0, GRECT *a1, const char *a2, OBJECT *a3, short *global_aes)
{
    (void)global_aes;
    return wdlg_set_uniconify(a0, a1, (char *)a2, a3);
}

short mt_wind_calc(short a0, short a1, short a2, short a3, short a4, short a5, short *a6, short *a7, short *a8, short *a9, short *global_aes)
{
    (void)global_aes;
    short _d6[16];
    if (!a6)
        a6 = _d6;
    short _d7[16];
    if (!a7)
        a7 = _d7;
    short _d8[16];
    if (!a8)
        a8 = _d8;
    short _d9[16];
    if (!a9)
        a9 = _d9;
    return wind_calc(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9);
}

short mt_wind_close(short a0, short *global_aes)
{
    (void)global_aes;
    return wind_close(a0);
}

short mt_wind_create(short a0, short a1, short a2, short a3, short a4, short *global_aes)
{
    (void)global_aes;
    return wind_create(a0, a1, a2, a3, a4);
}

short mt_wind_delete(short a0, short *global_aes)
{
    (void)global_aes;
    return wind_delete(a0);
}

short mt_wind_find(short a0, short a1, short *global_aes)
{
    (void)global_aes;
    return wind_find(a0, a1);
}

short mt_wind_get(short a0, short a1, short *a2, short *a3, short *a4, short *a5, short *global_aes)
{
    (void)global_aes;
    short _d2[16];
    if (!a2)
        a2 = _d2;
    short _d3[16];
    if (!a3)
        a3 = _d3;
    short _d4[16];
    if (!a4)
        a4 = _d4;
    short _d5[16];
    if (!a5)
        a5 = _d5;
    return wind_get(a0, a1, a2, a3, a4, a5);
}

short mt_wind_get_grect(short a0, short a1, GRECT *a2, short *global_aes)
{
    (void)global_aes;
    return wind_get_grect(a0, a1, a2);
}

short mt_wind_new(short *global_aes)
{
    (void)global_aes;
    return wind_new();
}

short mt_wind_open(short a0, short a1, short a2, short a3, short a4, short *global_aes)
{
    (void)global_aes;
    return wind_open(a0, a1, a2, a3, a4);
}

short mt_wind_set(short a0, short a1, short a2, short a3, short a4, short a5, short *global_aes)
{
    (void)global_aes;
    return wind_set(a0, a1, a2, a3, a4, a5);
}

short mt_wind_set_grect(short a0, short a1, const GRECT *a2, short *global_aes)
{
    (void)global_aes;
    return wind_set_grect(a0, a1, a2);
}

short mt_wind_set_str(short a0, short a1, const char *a2, short *global_aes)
{
    (void)global_aes;
    return wind_set_str(a0, a1, a2);
}

short mt_wind_update(short a0, short *global_aes)
{
    (void)global_aes;
    return wind_update(a0);
}
