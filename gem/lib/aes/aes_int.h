/* GemX -- AES.SLB's own: between its files (lib/aes, G5).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AES_INT_H
#define AES_INT_H

#include <stddef.h>
#include <aes.h>

/* aes.c */
short aes_screen_handle(void);              /* the AES's VDI workstation */
int aes_slot(void);                         /* the program's slot, its ap_id */
short aes_server(short op, const short *in, int nin, const void *data, int ndata);   /* GEM.PRG's answer */
int aes_screen_width(void);
int aes_screen_height(void);
void aes_own_dir(char *buf, size_t n);      /* the program's directory, '\\' last */
void aes_set_ptree(OBJECT **trees);         /* global[]'s ap_ptree */

/* objc.c (G5c) */
short aes_objc_add(OBJECT *t, short parent, short child);
short aes_objc_delete(OBJECT *t, short obj);
short aes_objc_draw(OBJECT *t, short start, short depth, short x, short y, short w, short h);
short aes_objc_find(OBJECT *t, short start, short depth, short x, short y);
short aes_objc_offset(OBJECT *t, short obj, short *x, short *y);
short aes_objc_order(OBJECT *t, short obj, short newpos);
short aes_objc_edit(OBJECT *t, short obj, short key, short *idx, short kind);
short aes_objc_change(OBJECT *t, short obj, short x, short y, short w, short h, short newstate, short redraw);
short aes_objc_sysvar(short mode, short which, short in1, short in2, short *out1, short *out2);
void aes_objc_clip(short *x, short *y, short *w, short *h);
void aes_objc_window(short whandle);
short aes_text_width(const char *s);        /* in the system font, Noto Sans 10pt (D53) */        /* MagiC's objc_w*: drawn through its rectangles; 0 none */

/* form.c (G5d) */
short aes_form_do(OBJECT *t, short start);
short aes_form_dial(short flag, short lx, short ly, short lw, short lh, short x, short y, short w, short h);
short aes_form_alert(short defbut, const char *text);
void aes_alert_mouse(int up);               /* aes.c: the arrow over an alert, the form back after */
short aes_form_error(short code);
short aes_form_xerr(short code, const char *file);
short aes_form_center(OBJECT *t, short *x, short *y, short *w, short *h);
short aes_form_keybd(OBJECT *t, short obj, short next, short key, short *next_obj, short *key_out);
short aes_form_button(OBJECT *t, short obj, short clicks, short *next_obj);
short aes_form_popup(OBJECT *t, short x, short y);

void aes_screen_keep(short x, short y, short w, short h);   /* form.c: what is under, kept */
void aes_screen_back(void);                 /* the last kept, back */

/* menu.c (G5f) */
short aes_menu_bar(OBJECT *tree, short show);
short aes_menu_icheck(OBJECT *tree, short item, short check);
short aes_menu_ienable(OBJECT *tree, short item, short enable);
short aes_menu_tnormal(OBJECT *tree, short title, short normal);
short aes_menu_text(OBJECT *tree, short item, const char *text);
short aes_menu_register(short ap_id, const char *name);
short aes_menu_popup(MENU *in, short x, short y, MENU *out);
short aes_menu_attach(short flag, OBJECT *tree, short item, MENU *mdata);
short aes_menu_istart(short flag, OBJECT *tree, short imenu, short item);
short aes_menu_settings(short flag, MN_SET *values);
void aes_menu_selected(short title);        /* MN_SELECTED come: the title selected in the program's tree */

/* graf.c (G5f) */
short aes_graf_rubberbox(short x, short y, short minw, short minh, short *lw, short *lh);
short aes_graf_dragbox(short w, short h, short sx, short sy, short bx, short by, short bw, short bh, short *fx,
                       short *fy);
short aes_graf_movebox(short w, short h, short sx, short sy, short dx, short dy);
short aes_graf_growbox(short sx, short sy, short sw, short sh, short fx, short fy, short fw, short fh);
short aes_graf_shrinkbox(short fx, short fy, short fw, short fh, short sx, short sy, short sw, short sh);
short aes_graf_watchbox(OBJECT *t, short obj, short instate, short outstate);
short aes_graf_wwatchbox(OBJECT *t, short obj, short instate, short outstate, short whandle);
short aes_graf_slidebox(OBJECT *t, short parent, short obj, short vertical);

/* aes.c: a call the server answers, its intout and data back */
short aes_server_back(short op, const short *in, int nin, const void *data, int ndata, short *out,
                      void *back, int nback);

/* shel.c, fsel.c (G5g1) */
short aes_shel_read(char *cmd, char *tail);
short aes_shel_write(short doex, short isgr, short iscr, const void *cmd, const char *tail);
short aes_shel_get(char *buf, short len);
short aes_shel_put(const char *buf, short len);
short aes_shel_find(char *buf);
short aes_shel_envrn(char **value, const char *name);
short aes_shel_rdef(char *cmd, char *dir);
short aes_shel_wdef(const char *cmd, const char *dir);
short aes_scrp_read(char *dir);
short aes_scrp_write(const char *dir);
short aes_scrp_clear(void);
short aes_appl_control(short ap_id, short what, void *out);
short aes_appl_bvset(short disks, short hard);
short aes_fsel_input(char *path, char *file, short *button);
short aes_fsel_exinput(char *path, char *file, short *button, const char *label);
short aes_objc_xfind(OBJECT *t, short start, short depth, short x, short y);

/* wdlg.c (G5g2) */
DIALOG *aes_wdlg_create(HNDL_OBJ handler, OBJECT *tree, void *udata, short code, void *data, short flags);
short aes_wdlg_open(DIALOG *d, const char *title, short kind, short x, short y, short code, void *data);
short aes_wdlg_close(DIALOG *d, short *x, short *y);
short aes_wdlg_delete(DIALOG *d);
short aes_wdlg_get(short what, DIALOG *d, void *p1, void *p2, void **out);
short aes_wdlg_set(short what, DIALOG *d, short v, void *p1);
short aes_wdlg_evnt(DIALOG *d, EVNT *ev);
void aes_wdlg_redraw(DIALOG *d, const GRECT *rect, short obj, short depth);
LIST_BOX *aes_lbox_create(OBJECT *tree, SLCT_ITEM slct, SET_ITEM set, LBOX_ITEM *items, short visible_a,
                          short first_a, const short *ctrl, const short *objs, short flags, short pause_a,
                          void *udata, DIALOG *dialog, short visible_b, short first_b, short entries_b,
                          short pause_b);
void aes_lbox_update(LIST_BOX *b, GRECT *rect);
short aes_lbox_do(LIST_BOX *b, short obj);
short aes_lbox_delete(LIST_BOX *b);
void *aes_lbox_get(short what, LIST_BOX *b, short n, LBOX_ITEM *search, short *out);
void aes_lbox_set(short what, LIST_BOX *b, short v, void *p1);

/* a long in two words, the high first, as GEM's bindings pass them: TOS's
 * long, 32 bits and signed (EDIT_ERANGE came back 4294967232 unsigned) */
#define LONG_AT(w, k)       ((long)(int32_t)(((uint32_t)(unsigned short)(w)[k] << 16) | (unsigned short)(w)[(k) + 1]))
#define LONG_TO(w, k, v)    ((w)[k] = (short)((unsigned long)(v) >> 16), (w)[(k) + 1] = (short)(v))

/* pdlg.c (D117) */
PRN_DIALOG *aes_pdlg_create(short dialog_flags);
short aes_pdlg_delete(PRN_DIALOG *pd);
short aes_pdlg_open(PRN_DIALOG *pd, PRN_SETTINGS *s, const char *doc, short option_flags, short x, short y);
short aes_pdlg_close(PRN_DIALOG *pd, short *x, short *y);
short aes_pdlg_update(PRN_DIALOG *pd, const char *doc);
short aes_pdlg_set(short what, PRN_DIALOG *pd, void *p);
PRN_SETTINGS *aes_pdlg_new_settings(PRN_DIALOG *pd);
short aes_pdlg_evnt(PRN_DIALOG *pd, PRN_SETTINGS *s, EVNT *ev, short *button);
short aes_pdlg_do(PRN_DIALOG *pd, PRN_SETTINGS *s, const char *doc, short option_flags);

/* fnts.c, fsel.c (G5g3) */
FNT_DIALOG *aes_fnts_create(short vh, short no_fonts, short font_flags, short dialog_flags, const char *sample,
                            const char *opt_button);
short aes_fnts_delete(FNT_DIALOG *fd, short vh);
short aes_fnts_open(FNT_DIALOG *fd, short button_flags, short x, short y, long id, long pt, long ratio);
short aes_fnts_close(FNT_DIALOG *fd, short *x, short *y);
short aes_fnts_get(short what, FNT_DIALOG *fd, long id, short index, char *a, char *b, char *c, long *lout,
                   short *s1, short *s2);
short aes_fnts_update(FNT_DIALOG *fd, short button_flags, long id, long pt, long ratio);
short aes_fnts_evnt(FNT_DIALOG *fd, EVNT *ev, short *button, short *check, long *id, long *pt, long *ratio);
short aes_fnts_do(FNT_DIALOG *fd, short button_flags, long id_in, long pt_in, long ratio_in, short *check, long *id,
                  long *pt, long *ratio);
void *aes_fslx_open(const char *title, short x, short y, short *handle, char *path, short pathlen, char *fname,
                    short fnamelen, const char *patterns, XFSL_FILTER filt, char *paths, short sort_mode,
                    short flags);
short aes_fslx_close(void *fsd);
short aes_fslx_getnxtfile(void *fsd, char *fname);
short aes_fslx_evnt(void *fsd, EVNT *ev, char *path, char *fname, short *button, short *nfiles, short *sort_mode,
                    char **pattern);
void *aes_fslx_do(const char *title, char *path, short pathlen, char *fname, short fnamelen, const char *patterns,
                  XFSL_FILTER filt, char *paths, short *sort_mode, short flags, short *button, short *nfiles,
                  char **pattern);
short aes_fslx_set_flags(short flags, short *oldval);

/* edit.c (G5g4) */
XEDITINFO *aes_edit_create(void);
void aes_edit_delete(XEDITINFO *e);
short aes_edit_open(OBJECT *t, short obj);
void aes_edit_close(OBJECT *t, short obj);
short aes_edit_cursor(OBJECT *t, short obj, short whdl, short show);
short aes_edit_evnt(OBJECT *t, short obj, short whdl, EVNT *ev, long *errc);
short aes_edit_get(short what, OBJECT *t, short obj, void *p1, void *p2, void *p3, void *p4, void *p5, void *p6);
short aes_edit_set(short what, OBJECT *t, short obj, long v, void *p1, void *p2, short a, short b, short c);
void aes_edit_draw(OBJECT *t, short obj, short x, short y, short w, short h);

/* rsrc.c (G5c) */
short aes_rsrc_load(const char *name);
void aes_rsrc_free(void);
short aes_rsrc_gaddr(short type, short i, void **addr);
short aes_rsrc_saddr(short type, short i, void *addr);
short aes_rsrc_obfix(OBJECT *t, short obj);
short aes_rsrc_rcfix(const void *rc);

/* the AES's own words in the program's person's language (G7b, D75): its
 * catalogue, whatever the program's own -- N8d: gem/lang's aes.po as
 * AES_LOCALEDIR/<language>/LC_MESSAGES/aes.mo, bound at appl_init */
#include <libintl.h>
#define AES_LOCALEDIR "/System/share/locale"   /* GemX (D26) */
#define A_(s)   dgettext("aes", s)

/* xlate.c (D17): a message's pointers into global memory on its way out; an echo of one, the
 * program's own pointer again on its way in */
void aes_xlate_out(int16_t *msg);
void aes_xlate_in(int16_t *msg);

/* aesx.c: the other dialects' opcodes */
void aesx(AESPB *pb);
void aesx_geneva(AESPB *pb);

#endif
