/* GemX -- the AES's bindings (G5, design.md D41, D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM's names, numbers and argument orders, gemlib's bindings: each fills
 * a parameter block and calls aes(), which AES.SLB answers -- in the
 * program itself, or by asking GEM.PRG, the server.  The block's arrays
 * are GEM's 16-bit words but for addrin and addrout, 64-bit pointers;
 * global[] keeps its pointers as four words each (abi.md §8).
 */
#ifndef _AES_H
#define _AES_H

#include <stdint.h>
#include <vdi.h>                    /* MFORM */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    short *control;                 /* opcode, intin, intout, addrin, addrout counts */
    short *global;
    short *intin;
    short *intout;
    void **addrin;
    void **addrout;
} AESPB;

long aes(AESPB *pb);

/* global[]: the AES's version, programs at once (-1: any number), the
 * ap_id, then 64-bit pointers as four words each, low first. */
#define AES_GLOBAL      24
extern short _GemParBlk_global[AES_GLOBAL];
#define gl_apversion    (_GemParBlk_global[0])
#define gl_apcount      (_GemParBlk_global[1])
#define gl_apid         (_GemParBlk_global[2])
/* [3-6] ap_private, [7-10] ap_ptree, [11-14] ap_pmem, [15] ap_lmem,
 * [16] ap_nplanes, [17-20] ap_res, [21] ap_bvdisk, [22] ap_bvhard */

/* the programs (G5a) */
short appl_init(void);
short appl_exit(void);
short appl_read(short ap_id, short length, void *buf);
short appl_write(short ap_id, short length, const void *buf);
short appl_find(const char *name);
short appl_yield(void);
short appl_search(short mode, char *name, short *type, short *ap_id);
short appl_getinfo(short type, short *out1, short *out2, short *out3, short *out4);

/* appl_search's modes and types */
#define APP_FIRST       0
#define APP_NEXT        1
#define APP_SYSTEM      0x01
#define APP_APPLICATION 0x02
#define APP_ACCESSORY   0x04
#define APP_SHELL       0x08

/* messages: 8 words, [0] the kind, [1] the sender, [2] what follows */
#define MN_SELECTED     10
#define WM_REDRAW       20
#define WM_TOPPED       21
#define WM_CLOSED       22
#define WM_FULLED       23
#define WM_ARROWED      24
#define WM_HSLID        25
#define WM_VSLID        26
#define WM_SIZED        27
#define WM_MOVED        28
#define WM_NEWTOP       29
#define WM_UNTOPPED     30
#define WM_ONTOP        31
#define WM_BOTTOMED     33
#define WM_ICONIFY      34
#define WM_UNICONIFY    35
#define WM_ALLICONIFY   36
#define AC_OPEN         40
#define OT_SYSMENU      0x4144      /* GemX: the system menu's item msg[3] chosen; no longer sent */
#define AC_CLOSE        41
#define AP_TERM         50
#define AP_TFAIL        51
#define AP_RESCHG       57
#define SHUT_COMPLETED  60
#define RESCH_COMPLETED 61
#define AP_DRAGDROP     63
#define AP_THEME        0x4154          /* GemX: the appearance theme chosen again (G6c, D73) */
#define AP_INPUT        0x4149          /* GemX (N7j): the double-click speed or the cursor's blink chosen again */
#define AP_LANG         0x414C          /* GemX: the language chosen again, msg[4-7] its locale "el_GR" (D105) */
#define SH_WDRAW        72
#define CH_EXIT         90

/* graf_handle: the VDI's workstation, the AES's cell */
short graf_handle(short *wchar, short *hchar, short *wbox, short *hbox);

/* events and the cursor (G5b) */
short evnt_keybd(void);
short evnt_button(short clicks, short mask, short state, short *mx, short *my, short *button,
                  short *kstate);
short evnt_mouse(short flag, short x, short y, short w, short h, short *mx, short *my, short *button,
                 short *kstate);
short evnt_mesag(short *buf);
short evnt_timer(unsigned long ms);
short evnt_multi(short flags, short bclicks, short bmask, short bstate, short m1flag, short m1x, short m1y,
                 short m1w, short m1h, short m2flag, short m2x, short m2y, short m2w, short m2h, short *msg,
                 unsigned long ms, short *mx, short *my, short *button, short *kstate, short *key,
                 short *clicks);
short evnt_dclick(short speed, short set);
short graf_mouse(short form, const MFORM *user);
short graf_mkstate(short *mx, short *my, short *button, short *kstate);
short appl_tplay(void *buf, short num, short scale);
short appl_trecord(void *buf, short num);

#define MU_KEYBD        0x01
#define MU_BUTTON       0x02
#define MU_M1           0x04
#define MU_M2           0x08
#define MU_MESAG        0x10
#define MU_TIMER        0x20

/* graf_mouse's forms */
#define ARROW           0
#define TEXT_CRSR       1
#define BUSYBEE         2
#define BUSY_BEE        2
#define POINT_HAND      3
#define FLAT_HAND       4
#define THIN_CROSS      5
#define THICK_CROSS     6
#define OUTLN_CROSS     7
#define USER_DEF        255
#define M_OFF           256
#define M_ON            257
#define M_SAVE          258
#define M_RESTORE       259
#define M_PREVIOUS      260

/* ---- objects and resources (G5c) ------------------------------------------------- */

/* The object types */
#define G_BOX           20
#define G_TEXT          21
#define G_BOXTEXT       22
#define G_IMAGE         23
#define G_USERDEF       24
#define G_PROGDEF       24
#define G_IBOX          25
#define G_BUTTON        26
#define G_BOXCHAR       27
#define G_STRING        28
#define G_FTEXT         29
#define G_FBOXTEXT      30
#define G_ICON          31
#define G_TITLE         32
#define G_CICON         33
#define G_EDIT          37                  /* MagiC's editor object: ob_spec an XEDITINFO (G5g4) */

/* ob_flags */
#define OF_NONE         0x0000
#define OF_SELECTABLE   0x0001
#define OF_DEFAULT      0x0002
#define OF_EXIT         0x0004
#define OF_EDITABLE     0x0008
#define OF_RBUTTON      0x0010
#define OF_LASTOB       0x0020
#define OF_TOUCHEXIT    0x0040
#define OF_HIDETREE     0x0080
#define OF_INDIRECT     0x0100
#define OF_FL3DIND      0x0200
#define OF_FL3DBAK      0x0400
#define OF_FL3DACT      0x0600
#define OF_SUBMENU      0x0800
#define SELECTABLE      OF_SELECTABLE
#define DEFAULT         OF_DEFAULT
#define EXIT            OF_EXIT
#define EDITABLE        OF_EDITABLE
#define RBUTTON         OF_RBUTTON
#define LASTOB          OF_LASTOB
#define TOUCHEXIT       OF_TOUCHEXIT
#define HIDETREE        OF_HIDETREE
#define INDIRECT        OF_INDIRECT
#define FL3DIND         OF_FL3DIND
#define FL3DBAK         OF_FL3DBAK
#define FL3DACT         OF_FL3DACT

/* ob_state */
#define OS_NORMAL       0x0000
#define OS_SELECTED     0x0001
#define OS_CROSSED      0x0002
#define OS_CHECKED      0x0004
#define OS_WHITEBAK     0x0040          /* MagiC: with the high byte, the object styles (objc.c) */
/* GemX's: one object drawn in the theme, for libraries' USERDEFs (objc.c) */
void ot_objc_styled(short x, short y, short w, short h, unsigned type, unsigned flags, unsigned state, long spec,
                    short cx, short cy, short cw, short ch);
/* its type for a tab (spec its text): SELECTED the chosen one, open into its page; state's bits 8-14 its shortcut's
 * index (7Fh none), bit 15 a tab under its page */
#define OT_G_TAB        0x00AD
#define OT_G_TABPAGE    0x00AE          /* and a tabs' page (no spec) */
#define OT_X_PARENT     0xAD            /* ob_type's high byte: the AES's own parent-folder button (fsel.c) */
/* GemX's colour selector, every library's (colorsel.c): a pen (OT_COLOR_PEN; -2 "no colour" with
 * OT_COLOR_NONE) or any colour, 0xRRGGBB; extra the caller's own colours; npens 0 for all; 1 chosen, 0 not */
#define OT_COLOR_PEN    0x0001
#define OT_COLOR_NONE   0x0002
short ot_color_do(const char *title, short flags, short *pen, long *rgb, const long *extra, short nextra,
                  short npens);
#define OS_DISABLED     0x0008
#define OS_OUTLINED     0x0010
#define OS_SHADOWED     0x0020
#define NORMAL          OS_NORMAL
#define SELECTED        OS_SELECTED
#define CROSSED         OS_CROSSED
#define CHECKED         OS_CHECKED
#define DISABLED        OS_DISABLED
#define OUTLINED        OS_OUTLINED
#define SHADOWED        OS_SHADOWED

#define NIL             (-1)
#define ROOT            0
#define MAX_DEPTH       8

typedef struct {
    short g_x, g_y, g_w, g_h;
} GRECT;

typedef struct {
    char *te_ptext, *te_ptmplt, *te_pvalid;
    short te_font, te_fontid, te_just, te_color, te_fontsize, te_thickness, te_txtlen, te_tmplen;
} TEDINFO;

typedef struct {
    short *ib_pmask, *ib_pdata;
    char *ib_ptext;
    short ib_char, ib_xchar, ib_ychar, ib_xicon, ib_yicon, ib_wicon, ib_hicon;
    short ib_xtext, ib_ytext, ib_wtext, ib_htext;
} ICONBLK;

typedef struct {
    short *bi_pdata;
    short bi_wb, bi_hl, bi_x, bi_y, bi_color;
} BITBLK;

typedef struct cicon {
    short num_planes;
    short *col_data, *col_mask, *sel_data, *sel_mask;
    struct cicon *next_res;
} CICON;

typedef struct {
    ICONBLK monoblk;
    CICON *mainlist;
} CICONBLK;

struct parm_blk;
typedef struct {
    short (*ub_code)(struct parm_blk *);
    long ub_parm;
} USERBLK;

/* That word as gemlib's bit fields (D86), its bits as TOS's -- 31-24 the
 * character, 23-16 the frame, 15-12 its pen, 11-8 the text's, 7 replace,
 * 6-4 the pattern, 3-0 the fill's pen -- declared low bits first, for a
 * little-endian machine. */
typedef struct {
    unsigned interiorcol : 4;
    unsigned fillpattern : 3;
    unsigned textmode : 1;
    unsigned textcol : 4;
    unsigned framecol : 4;
    signed framesize : 8;
    unsigned character : 8;
} BFOBSPEC;

typedef union {
    long index;                     /* a G_BOX's, G_IBOX's, G_BOXCHAR's word: char, frame, colours */
    BFOBSPEC obspec;
    TEDINFO *tedinfo;
    ICONBLK *iconblk;
    CICONBLK *ciconblk;
    BITBLK *bitblk;
    USERBLK *userblk;
    char *free_string;
    void *indirect;
} OBSPEC;

/* GemX's object: GEM's fields, ob_spec a 64-bit word -- 32 bytes */
typedef struct object {
    short ob_next, ob_head, ob_tail;
    unsigned short ob_type, ob_flags, ob_state;
    OBSPEC ob_spec;
    short ob_x, ob_y, ob_width, ob_height;
} OBJECT;

typedef struct parm_blk {
    OBJECT *pb_tree;
    short pb_obj;
    short pb_prevstate, pb_currstate;
    short pb_x, pb_y, pb_w, pb_h;
    short pb_xc, pb_yc, pb_wc, pb_hc;
    long pb_parm;
} PARMBLK;

/* rsrc_gaddr's kinds */
#define R_TREE          0
#define R_OBJECT        1
#define R_TEDINFO       2
#define R_ICONBLK       3
#define R_BITBLK        4
#define R_STRING        5
#define R_IMAGEDATA     6
#define R_OBSPEC        7
#define R_TEPTEXT       8
#define R_TEPTMPLT      9
#define R_TEPVALID      10
#define R_IBPMASK       11
#define R_IBPDATA       12
#define R_IBPTEXT       13
#define R_BIPDATA       14
#define R_FRSTR         15
#define R_FRIMG         16

/* objc_edit's kinds */
#define ED_START        0
#define ED_INIT         1
#define ED_CHAR         2
#define ED_END          3
#define EDSTART         ED_START
#define EDINIT          ED_INIT
#define EDCHAR          ED_CHAR
#define EDEND           ED_END

/* objc_sysvar */
#define SV_INQUIRE      0
#define SV_SET          1
#define LK3DIND         1
#define LK3DACT         2
#define INDBUTCOL       3
#define ACTBUTCOL       4
#define BACKGRCOL       5
#define AD3DVAL         6

/* te_font's */
#define GDOS_PROP       0
#define GDOS_MONO       1
#define GDOS_BITM       2
#define IBM             3
#define SMALL           5
#define TE_LEFT         0
#define TE_RIGHT        1
#define TE_CNTR         2

short objc_add(OBJECT *tree, short parent, short child);
short objc_delete(OBJECT *tree, short obj);
short objc_draw(OBJECT *tree, short start, short depth, short x, short y, short w, short h);
short objc_find(OBJECT *tree, short start, short depth, short x, short y);
short objc_offset(OBJECT *tree, short obj, short *x, short *y);
short objc_order(OBJECT *tree, short obj, short newpos);
short objc_edit(OBJECT *tree, short obj, short ch, short *idx, short kind);
short objc_change(OBJECT *tree, short obj, short res, short x, short y, short w, short h, short newstate,
                  short redraw);
short objc_sysvar(short mode, short which, short in1, short in2, short *out1, short *out2);
short rsrc_load(const char *name);
short rsrc_free(void);
short rsrc_gaddr(short type, short index, void *addr);
short rsrc_saddr(short type, short index, void *addr);
short rsrc_obfix(OBJECT *tree, short obj);
short rsrc_rcfix(void *rc_header);

/* forms and alerts (G5d) */
#define FMD_START       0
#define FMD_GROW        1
#define FMD_SHRINK      2
#define FMD_FINISH      3

short form_do(OBJECT *tree, short start);
short form_dial(short flag, short lx, short ly, short lw, short lh, short x, short y, short w, short h);
short form_alert(short defbut, const char *text);
short form_error(short code);
short form_center(OBJECT *tree, short *x, short *y, short *w, short *h);
short form_keybd(OBJECT *tree, short obj, short next, short key, short *next_obj, short *key_out);
short form_button(OBJECT *tree, short obj, short clicks, short *next_obj);
short form_popup(OBJECT *tree, short x, short y);
short form_xerr(long code, const char *file);

/* windows (G5e) */
#define NAME            0x0001
#define CLOSER          0x0002
#define FULLER          0x0004
#define MOVER           0x0008
#define INFO            0x0010
#define SIZER           0x0020
#define UPARROW         0x0040
#define DNARROW         0x0080
#define VSLIDE          0x0100
#define LFARROW         0x0200
#define RTARROW         0x0400
#define HSLIDE          0x0800

#define WF_KIND         1
#define WF_NAME         2
#define WF_INFO         3
#define WF_WORKXYWH     4
#define WF_CURRXYWH     5
#define WF_PREVXYWH     6
#define WF_FULLXYWH     7
#define WF_HSLIDE       8
#define WF_VSLIDE       9
#define WF_TOP          10
#define WF_FIRSTXYWH    11
#define WF_NEXTXYWH     12
#define WF_NEWDESK      14
#define WF_HSLSIZE      15
#define WF_VSLSIZE      16
#define WF_SCREEN       17
#define WF_OWNER        20
#define WF_BOTTOM       25
/* GemX: the mouse's wheel, XaAES's names -- WF_WHEEL (on, mode): how a window is told of it; on, WHEEL_MESAG
 * WM_WHEEL, WHEEL_ARROWED WM_ARROWED a line at a time, WHEEL_SLIDER its slider moved (WM_VSLID, WM_HSLID); off, or
 * never said, the AES's way: WM_ARROWED for a window with arrows or a slider that way, WM_WHEEL for one without.
 * WM_WHEEL: msg[3] the window, msg[4], msg[5] the mouse, msg[6] the shift keys (0x100 the horizontal wheel), msg[7]
 * the lines, down or right positive (three a notch) */
#define WF_WHEEL        40
#define WHEEL_MESAG     0
#define WHEEL_ARROWED   1
#define WHEEL_SLIDER    2
#define WM_WHEEL        345
/* GemX: WF_STATUSBAR (height, grip): the window's last height rows are the program's status bar, 0 none.  The window's
 * own sliders lie over it, the bottom one across the whole window, and the sizer at its right end.  The work area is
 * then all of the window's inside, the sliders and the sizer in it: the rectangle list leaves them out, so a program
 * that draws by it needs no more.  wind_get gives both back; of window 0, 1: this AES has it */
#define WF_STATUSBAR    0x4758

#define WA_UPPAGE       0
#define WA_DNPAGE       1
#define WA_UPLINE       2
#define WA_DNLINE       3
#define WA_LFPAGE       4
#define WA_RTPAGE       5
#define WA_LFLINE       6
#define WA_RTLINE       7

#define WC_BORDER       0
#define WC_WORK         1

#define END_UPDATE      0
#define BEG_UPDATE      1
#define END_MCTRL       2
#define BEG_MCTRL       3
#define BEG_CHECK       0x100               /* AES 4: the lock only if it is free */

short wind_create(short kind, short x, short y, short w, short h);
short wind_open(short handle, short x, short y, short w, short h);
short wind_close(short handle);
short wind_delete(short handle);
short wind_get(short handle, short field, short *w1, short *w2, short *w3, short *w4);
short wind_get_grect(short handle, short field, GRECT *r);
short wind_set(short handle, short field, short w1, short w2, short w3, short w4);
short wind_set_str(short handle, short field, const char *s);
short wind_set_grect(short handle, short field, const GRECT *r);
short wind_find(short x, short y);
short wind_update(short mode);
short wind_calc(short type, short kind, short x, short y, short w, short h, short *ox, short *oy, short *ow,
                short *oh);
short wind_new(void);

/* MagiC's, in a window: drawn through its rectangle list (G5e) */
short objc_wdraw(OBJECT *tree, short start, short depth, GRECT *clip, short whandle);
short objc_wchange(OBJECT *tree, short obj, short newstate, GRECT *clip, short whandle);
short form_wbutton(OBJECT *tree, short obj, short clicks, short *next_obj, short whandle);
short form_wkeybd(OBJECT *tree, short obj, short next, short key, short *next_obj, short *key_out, short whandle);
short objc_wedit(OBJECT *tree, short obj, short key, short *idx, short kind, short whandle);

/* menus (G5f) */
#define MENU_INQUIRE    (-1)
#define MENU_HIDE       0
#define MENU_SHOW       1
#define MENU_CHANGED    2               /* GemX: the program's bar made again, tree its new one: the copy GEM.PRG's,
                                         * drawn if it is the bar shown, else kept for when it is (not taken over) */
#define ME_INQUIRE      0
#define ME_ATTACH       1
#define ME_REMOVE       2
#define MIS_GETALIGN    0
#define MIS_SETALIGN    1
#define MN_INQUIRE      0
#define MN_SET_IT       1

typedef struct {
    OBJECT *mn_tree;                        /* the tree */
    short mn_menu;                          /* its box */
    short mn_item;                          /* the item at the place asked (menu_popup), the start */
    short mn_scroll;
    short mn_keystate;                      /* the shift keys at the choice */
} MENU;

typedef struct {
    long display, drag, delay, speed;       /* ms */
    short height;
} MN_SET;

short menu_bar(OBJECT *tree, short show);
short menu_icheck(OBJECT *tree, short item, short check);
short menu_ienable(OBJECT *tree, short item, short enable);
short menu_tnormal(OBJECT *tree, short title, short normal);
short menu_text(OBJECT *tree, short item, const char *text);
short menu_register(short ap_id, const char *name);
short menu_popup(MENU *menu, short x, short y, MENU *chosen);
short menu_attach(short flag, OBJECT *tree, short item, MENU *mdata);
short menu_istart(short flag, OBJECT *tree, short imenu, short item);
short menu_settings(short flag, MN_SET *values);

/* graf_* (G5f) */
short graf_rubberbox(short x, short y, short minw, short minh, short *lastw, short *lasth);
short graf_dragbox(short w, short h, short sx, short sy, short bx, short by, short bw, short bh, short *fx,
                   short *fy);
short graf_movebox(short w, short h, short sx, short sy, short dx, short dy);
short graf_growbox(short sx, short sy, short sw, short sh, short fx, short fy, short fw, short fh);
short graf_shrinkbox(short fx, short fy, short fw, short fh, short sx, short sy, short sw, short sh);
short graf_watchbox(OBJECT *tree, short obj, short instate, short outstate);
short graf_slidebox(OBJECT *tree, short parent, short obj, short vertical);
short graf_wwatchbox(OBJECT *tree, short obj, short instate, short outstate, short whandle);

/* the scrap, the file selector, the shell (G5g1) */
#define SHW_NOEXEC      0                   /* shel_write's modes: here each starts the program */
#define SHW_EXEC        1
#define SHW_EXEC_ACC    3
#define SHW_SHUTDOWN    4
#define SHW_RESCHNG     5
#define SHW_BROADCAST   7                   /* a message to every program */
#define SW_DEFDIR       0x0400              /* MultiTOS's: cmd is gemlib's SHELW -- newcmd, psetlimit, prenice,
                                               defdir, env -- defdir the folder it starts in (C9b5d) */
#define SWM_ENVIRON     8                   /* AES 4: the environment programs are started with */
#define ENVIRON_SIZE    0                   /* ... AES 4 / MagiC / gemlib: the environment's size */
#define ENVIRON_CHANGE  1                   /* ... "NAME=value" set, "NAME=" removed (G7d) */
#define ENVIRON_COPY    2                   /* ... the environment copied out */

#define APC_HIDE        10                  /* appl_control's (MagiC) */
#define APC_SHOW        11
#define APC_TOP         12
#define APC_HIDENOT     13
#define APC_INFO        14
#define APCI_HIDDEN     0x01

short scrp_read(char *dir);
short scrp_write(const char *dir);
short scrp_clear(void);
short fsel_input(char *path, char *file, short *button);
short fsel_exinput(char *path, char *file, short *button, const char *label);
short shel_read(char *cmd, char *tail);
short shel_write(short doex, short isgr, short iscr, const void *cmd, const char *tail);
short shel_get(char *buf, short len);
short shel_put(const char *buf, short len);
short shel_find(char *buf);
short shel_envrn(char **value, const char *name);
short shel_rdef(char *cmd, char *dir);
short shel_wdef(const char *cmd, const char *dir);
short appl_control(short ap_id, short what, void *out);
short appl_bvset(short disks, short hard);
short objc_xfind(OBJECT *tree, short start, short depth, short x, short y);

/* MagiC's WDIALOG: window dialogs and list boxes (G5g2) */
typedef struct {
    short mwhich, mx, my, mbutton, kstate, key, mclicks, reserved[9];
    short msg[16];
} EVNT;                                     /* an evnt_multi's answer, for wdlg_evnt */

typedef struct _dialog DIALOG;
typedef short (*HNDL_OBJ)(DIALOG *dialog, EVNT *events, short obj, short clicks, void *data);
#define HNDL_INIT       -1                  /* the handler's obj: what happened */
#define HNDL_MESG       -2
#define HNDL_CLSD       -3
#define HNDL_OPEN       -5
#define HNDL_EDIT       -6
#define HNDL_EDDN       -7
#define HNDL_EDCH       -8
#define HNDL_MENU       -9
#define HNDL_TOPW       -10
#define HNDL_UNTP       -11
#define WDLG_BKGD       0x0001

DIALOG *wdlg_create(HNDL_OBJ handle_exit, OBJECT *tree, void *user_data, short code, void *data, short flags);
short wdlg_open(DIALOG *dialog, const char *title, short kind, short x, short y, short code, void *data);
short wdlg_close(DIALOG *dialog, short *x, short *y);
short wdlg_delete(DIALOG *dialog);
short wdlg_get_tree(DIALOG *dialog, OBJECT **tree, GRECT *r);
short wdlg_get_edit(DIALOG *dialog, short *cursor);
void *wdlg_get_udata(DIALOG *dialog);
short wdlg_get_handle(DIALOG *dialog);
short wdlg_set_edit(DIALOG *dialog, short obj);
short wdlg_set_tree(DIALOG *dialog, OBJECT *new_tree);
short wdlg_set_size(DIALOG *dialog, GRECT *new_size);
short wdlg_set_iconify(DIALOG *dialog, GRECT *g, char *title, OBJECT *tree, short obj);
short wdlg_set_uniconify(DIALOG *dialog, GRECT *g, char *title, OBJECT *tree);
short wdlg_evnt(DIALOG *dialog, EVNT *events);
void wdlg_redraw(DIALOG *dialog, GRECT *rect, short obj, short depth);

typedef struct _lbox_item {
    struct _lbox_item *next;
    short selected;
    short data1;
    void *data2;
    void *data3;
} LBOX_ITEM;

typedef struct _lbox LIST_BOX;
typedef void (*SLCT_ITEM)(LIST_BOX *box, OBJECT *tree, LBOX_ITEM *item, void *user_data, short obj_index,
                          short last_state);
typedef short (*SET_ITEM)(LIST_BOX *box, OBJECT *tree, LBOX_ITEM *item, short obj_index, void *user_data,
                          GRECT *rect, short first);
#define LBOX_VERT       0x0001
#define LBOX_AUTO       0x0002
#define LBOX_AUTOSLCT   0x0004
#define LBOX_REAL       0x0008
#define LBOX_SNGL       0x0010
#define LBOX_SHFT       0x0020
#define LBOX_TOGGLE     0x0040
#define LBOX_2SLDRS     0x0080

LIST_BOX *lbox_create(OBJECT *tree, SLCT_ITEM slct, SET_ITEM set, LBOX_ITEM *items, short visible_a,
                      short first_a, const short *ctrl_objs, const short *objs, short flags, short pause_a,
                      void *user_data, DIALOG *dialog, short visible_b, short first_b, short entries_b,
                      short pause_b);
void lbox_update(LIST_BOX *box, GRECT *rect);
short lbox_do(LIST_BOX *box, short obj);
short lbox_delete(LIST_BOX *box);
short lbox_cnt_items(LIST_BOX *box);
OBJECT *lbox_get_tree(LIST_BOX *box);
short lbox_get_visible(LIST_BOX *box);
void *lbox_get_udata(LIST_BOX *box);
short lbox_get_afirst(LIST_BOX *box);
short lbox_get_slct_idx(LIST_BOX *box);
LBOX_ITEM *lbox_get_items(LIST_BOX *box);
LBOX_ITEM *lbox_get_item(LIST_BOX *box, short n);
LBOX_ITEM *lbox_get_slct_item(LIST_BOX *box);
short lbox_get_idx(LBOX_ITEM *items, LBOX_ITEM *search);
short lbox_get_bvis(LIST_BOX *box);
short lbox_get_bentries(LIST_BOX *box);
short lbox_get_bfirst(LIST_BOX *box);
void lbox_set_asldr(LIST_BOX *box, short first, GRECT *rect);
void lbox_set_items(LIST_BOX *box, LBOX_ITEM *items);
void lbox_free_items(LIST_BOX *box);
void lbox_free_list(LBOX_ITEM *items);
void lbox_ascroll_to(LIST_BOX *box, short first, GRECT *box_rect, GRECT *slider_rect);
void lbox_set_bsldr(LIST_BOX *box, short first, GRECT *rect);
void lbox_set_bentries(LIST_BOX *box, short entries);
void lbox_bscroll_to(LIST_BOX *box, short first, GRECT *box_rect, GRECT *slider_rect);

/* MagiC's font selector (G5g3): a size and a ratio are fix31s, points x 65536 */
typedef struct _fnt_dialog FNT_DIALOG;
typedef struct _fnts_item FNTS_ITEM;        /* a program's own fonts (fnts_add): not taken here */
#define FNTS_BTMP       0x0001              /* fnts_create's font_flags: which fonts */
#define FNTS_OUTL       0x0002
#define FNTS_MONO       0x0004
#define FNTS_PROP       0x0008
#define FNTS_3D         0x0001              /* its dialog_flags */
#define FNTS_SNAME      0x0001              /* fnts_open's button_flags */
#define FNTS_SSTYLE     0x0002
#define FNTS_SSIZE      0x0004
#define FNTS_SRATIO     0x0008
#define FNTS_CHNAME     0x0100
#define FNTS_CHSTYLE    0x0200
#define FNTS_CHSIZE     0x0400
#define FNTS_CHRATIO    0x0800
#define FNTS_RATIO      0x1000
#define FNTS_BSET       0x2000
#define FNTS_BMARK      0x4000
#define FNTS_CANCEL     1                   /* the button that ended it */
#define FNTS_OK         2
#define FNTS_SET        3
#define FNTS_MARK       4
#define FNTS_OPT        5

FNT_DIALOG *fnts_create(short vdi_handle, short no_fonts, short font_flags, short dialog_flags, const char *sample,
                        const char *opt_button);
short fnts_delete(FNT_DIALOG *fnt_dialog, short vdi_handle);
short fnts_open(FNT_DIALOG *fnt_dialog, short button_flags, short x, short y, long id, long pt, long ratio);
short fnts_close(FNT_DIALOG *fnt_dialog, short *x, short *y);
short fnts_get_no_styles(FNT_DIALOG *fnt_dialog, long id);
long fnts_get_style(FNT_DIALOG *fnt_dialog, long id, short index);
short fnts_get_name(FNT_DIALOG *fnt_dialog, long id, char *full_name, char *family_name, char *style_name);
short fnts_get_info(FNT_DIALOG *fnt_dialog, long id, short *mono, short *outline);
short fnts_add(FNT_DIALOG *fnt_dialog, FNTS_ITEM *user_fonts);
void fnts_remove(FNT_DIALOG *fnt_dialog);
short fnts_update(FNT_DIALOG *fnt_dialog, short button_flags, long id, long pt, long ratio);
short fnts_evnt(FNT_DIALOG *fnt_dialog, EVNT *events, short *button, short *check_boxes, long *id, long *pt,
                long *ratio);
short fnts_do(FNT_DIALOG *fnt_dialog, short button_flags, long id_in, long pt_in, long ratio_in, short *check_boxes,
              long *id, long *pt, long *ratio);

/* MagiC's file selector (G5g3) */
typedef short (*XFSL_FILTER)(char *path, char *name, void *xattr);   /* 0: not shown */
#define SORTBYNAME      0
#define SORTBYDATE      1
#define SORTBYSIZE      2
#define SORTBYTYPE      3
#define SORTBYNONE      4
#define DOSMODE         0x0001              /* fslx's flags */
#define NFOLLOWSLKS     0x0002
#define GETMULTI        0x0008
#define SHOW8P3         0x0001              /* fslx_set_flags' */

void *fslx_open(const char *title, short x, short y, short *handle, char *path, short pathlen, char *fname,
                short fnamelen, const char *patterns, XFSL_FILTER filter, char *paths, short sort_mode, short flags);
short fslx_close(void *fsd);
short fslx_getnxtfile(void *fsd, char *fname);
short fslx_evnt(void *fsd, EVNT *events, char *path, char *fname, short *button, short *nfiles, short *sort_mode,
                char **pattern);
void *fslx_do(const char *title, char *path, short pathlen, char *fname, short fnamelen, const char *patterns,
              XFSL_FILTER filter, char *paths, short *sort_mode, short flags, short *button, short *nfiles,
              char **pattern);
short fslx_set_flags(short flags, short *oldval);

/* MagiC's editor object (G5g4) */
typedef struct _xeditinfo XEDITINFO;
#define EDIT_ERANGE     -64L                /* edit_evnt's errcode: the buffer full */

XEDITINFO *edit_create(void);
short edit_open(OBJECT *tree, short obj);
void edit_close(OBJECT *tree, short obj);
void edit_delete(XEDITINFO *editinfo);
short edit_cursor(OBJECT *tree, short obj, short whdl, short show);
short edit_evnt(OBJECT *tree, short obj, short whdl, EVNT *events, long *errcode);
short edit_get_buf(OBJECT *tree, short obj, char **buffer, long *buflen, long *txtlen);
short edit_get_format(OBJECT *tree, short obj, short *tabwidth, short *autowrap);
short edit_get_colour(OBJECT *tree, short obj, short *tcolour, short *bcolour);
short edit_get_font(OBJECT *tree, short obj, short *fontID, short *fontH, short *fontPix, short *mono);
short edit_get_cursor(OBJECT *tree, short obj, char **cursorpos);
short edit_get_dirty(OBJECT *tree, short obj);
void edit_get_sel(OBJECT *tree, short obj, char **bsel, char **esel);
void edit_get_scrollinfo(OBJECT *tree, short obj, long *nlines, long *yscroll, short *yvis, short *yval,
                         short *ncols, short *xscroll, short *xvis);
void edit_set_buf(OBJECT *tree, short obj, char *buffer, long buflen);
void edit_set_format(OBJECT *tree, short obj, short tabwidth, short autowrap);
void edit_set_colour(OBJECT *tree, short obj, short tcolour, short bcolour);
void edit_set_font(OBJECT *tree, short obj, short fontID, short fontH, short fontPix, short mono);
void edit_set_cursor(OBJECT *tree, short obj, char *cursorpos);
void edit_set_dirty(OBJECT *tree, short obj, short dirty);
/* MagiC 5.20's (tos.hyp coverage): the scroll position and cursor, a resized object, scrolling */
void edit_get_pos(OBJECT *tree, short obj, short *xscroll, long *yscroll, char **cyscroll, char **cursorpos,
                  short *cx, short *cy);
void edit_set_pos(OBJECT *tree, short obj, short xscroll, long yscroll, char *cyscroll, char *cursorpos, short cx,
                  short cy);
short edit_resized(OBJECT *tree, short obj, short *oldrh, short *newrh);
short edit_scroll(OBJECT *tree, short obj, short whdl, long yscroll, short xscroll);

/* MagiC's print dialog (D117): the printers VDI.SLB knows
 * (v_create_driver_info), "Print to PDF" always the first (D47); the settings are
 * <vdi.h>'s PRN_SETTINGS, which v_opnprn opens a printer by.  A
 * program's sub-dialogs (pdlg_add_sub_dialogs) are kept, not shown. */
typedef struct _prn_dialog PRN_DIALOG;
typedef long (*PDLG_INIT)(PRN_SETTINGS *settings, PDLG_SUB *sub);
#ifdef _AD_GEMLIB_HANDLERS
/* gemlib's <gem.h>: a sub-dialog's handler takes its one structure, as gemlib's programs (CF-Lib's demo)
 * write it -- the AES keeps sub-dialogs and does not call it */
struct PDLG_HNDL_args {
    PRN_SETTINGS *settings;
    PDLG_SUB *sub;
    short exit_obj;
};
typedef long (*PDLG_HNDL)(struct PDLG_HNDL_args);
#else
typedef long (*PDLG_HNDL)(PRN_SETTINGS *settings, PDLG_SUB *sub, short exit_obj);
#endif
typedef long (*PDLG_RESET)(PRN_SETTINGS *settings, PDLG_SUB *sub);
struct _pdlg_sub {
    PDLG_SUB *next;
    long length, format, reserved;
    void *drivers;
    short option_flags, sub_id;
    void *dialog;
    OBJECT *tree;
    short index_offset, reserved1;
    long reserved2, reserved3, reserved4;
    PDLG_INIT init_dlg;
    PDLG_HNDL do_dlg;
    PDLG_RESET reset_dlg;
    long reserved5;
    OBJECT *sub_icon, *sub_tree;
    long reserved6, reserved7, private1, private2, private3, private4;
};
#define PDLG_3D             0x0001          /* pdlg_create's dialog_flags */
#define PDLG_PREFS          0x0000          /* pdlg_open's option_flags: the settings alone */
#define PDLG_PRINT          0x0001          /* the print dialog: pages and copies too */
#define PDLG_ALWAYS_COPIES  0x0010
#define PDLG_ALWAYS_ORIENT  0x0020
#define PDLG_ALWAYS_SCALE   0x0040
#define PDLG_EVENODD        0x0100
#define PDLG_CANCEL         1               /* the button that ended it */
#define PDLG_OK             2

PRN_DIALOG *pdlg_create(short dialog_flags);
short pdlg_delete(PRN_DIALOG *prn_dialog);
short pdlg_open(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags,
                short x, short y);
short pdlg_close(PRN_DIALOG *prn_dialog, short *x, short *y);
long pdlg_get_setsize(void);
short pdlg_add_printers(PRN_DIALOG *prn_dialog, DRV_INFO *drv_info);
short pdlg_remove_printers(PRN_DIALOG *prn_dialog);
short pdlg_update(PRN_DIALOG *prn_dialog, const char *document_name);
short pdlg_add_sub_dialogs(PRN_DIALOG *prn_dialog, PDLG_SUB *sub_dialogs);
short pdlg_remove_sub_dialogs(PRN_DIALOG *prn_dialog);
PRN_SETTINGS *pdlg_new_settings(PRN_DIALOG *prn_dialog);
short pdlg_free_settings(PRN_SETTINGS *settings);
short pdlg_dflt_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings);
short pdlg_validate_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings);
short pdlg_use_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings);
short pdlg_save_default_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings);
short pdlg_evnt(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, EVNT *events, short *button);
short pdlg_do(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags);

#ifdef __cplusplus
}
#endif

/* GemX (G6c, D73): the appearance theme chosen again -- GEM.PRG reads
 * the choice, tells every program (AP_THEME, which each one's AES reads
 * first) and draws the screen again. */
short ot_theme_changed(void);
short ot_menu_title(const char *title);                                     /* GemX: this program's menu bar title, whole (D130) */
short ot_fsel_drive(const char *root, char letter);                       /* GemX: the file selector shows ROOT as the drive LETTER: (GEM68's C:, D31); "" none */
short ot_form_redraws(short on);                                            /* GemX: FMD_FINISH also has the windows under it redrawn, as TOS's (GEM68's programs) */
#define OT_MENU_ABOUT   7                                                   /* ot_menu_simple's items, MN_SELECTED's msg[4] */
#define OT_MENU_EXIT    10
short ot_menu_simple(const char *about, const char *file, const char *exit_word);
short ot_menu_simple_done(short title);                                     /* ... a title let go after its item (menu_tnormal) */   /* GemX: a bar of a name's menu and File > Exit (D130) */
short ot_lang_changed(void);         /* GemX: GEM.PRG's LANG chosen again: every program told (AP_LANG, D105) */
/* GemX (N7j, D19's one keyboard path): the character of the key evnt_multi or evnt_keybd gave last, as
 * Unicode -- the server's, from the layout's set, a dead key's or Compose's -- 0 for none (an arrow, a
 * function key); and a key word's, that key's if it is the last one, else its byte in the program's 8-bit set */
long ot_key_unicode(void);
long ot_key_char(short key);
/* GemX (X15): the PC key of the key evnt_multi or evnt_keybd gave last -- its Linux keycode (PCK_CODE, <linux/
 * input-event-codes.h>'s KEY_*) and the modifiers as the PC has them, AltGr not Alt (PCK_*) -- 0 none.  The first
 * call asks for the PC's own keys too, which an ST hasn't: F11, F12, Print Screen... come as key word 0 after it,
 * and each key's release, key word 0 with PCK_UP (SDL's GEM driver's: Hatari's shortcuts, a game's keys held) */
long ot_key_pc(void);
short ot_screen_own(short on);  /* GemX: the screen the program's own (full screen, wind_update held all along):
                                 * its drawing shown as it is done, not when END_UPDATE lets go (X15b) */
#define PCK_CODE        0x0000FFFFL
#define PCK_LSHIFT      0x00010000L
#define PCK_RSHIFT      0x00020000L
#define PCK_LCTRL       0x00040000L
#define PCK_RCTRL       0x00080000L
#define PCK_LALT        0x00100000L
#define PCK_ALTGR       0x00200000L
#define PCK_LMETA       0x00400000L
#define PCK_RMETA       0x00800000L
#define PCK_CAPS        0x01000000L
#define PCK_UP          0x80000000L
/* the 8-bit set a key's byte is given in (80h-FFh as Unicode): CODEPAGE's PC code page unless a program asks
 * for another (GEM68: the Atari programs' set) (D33) */
void ot_key_set(const uint16_t *high);
/* GemX (N9e): a VNC viewer's input, given to GEM.PRG -- VNCSRV.PRG's alone (/System/GEM/libexec): kind 1 a key
 * (a the key word, b the shift keys, uc its character's Unicode), kind 3 the pointer (a, b where, c the
 * buttons), kind 4 the wheel (a lines, down or right positive; b 1 the horizontal one); 1 taken, 0 refused */
short ot_remote(short kind, short a, short b, short c, long uc);

/* ---- the AES's other dialects (aesx.c, tos.hyp coverage) ----------------------------------------------- */
/* MagiC's system calls (opcode 0): what MagiC's kernel gave its extensions; here nothing is replaced */
void sys_set_getdisp(void **disp_addr, void **disp_err);
void *sys_set_getfn(short fn);
short sys_set_setfn(short fn, void *f);
void *sys_set_appl_getinfo(void *f);
void *sys_set_editob(short (*editob)(PARMBLK *pb));
void *sys_recalc_cicon_colours(unsigned short colour_values[3 * 256]);
short sys_set_winframe_manager(void *old_wfh, void *new_wfh, void **set);
/* GEM/4's drive bit vectors */
short appl_xbvget(uint32_t *bvdisk, uint32_t *bvhard);
short appl_xbvset(uint32_t bvdisk, uint32_t bvhard);
/* GEM/XM's processes */
short proc_create(void *address, int32_t size, short is_swap, short is_gem, short *num);
short proc_run(short pid, short is_graphical, short options, char *command, char *tail);
short proc_delete(short pid);
short proc_info(short pid, short *is_swap, short *is_gem, void **address, int32_t *csize, void **endmem,
                int32_t *ssize, void **intaddr);
void *proc_malloc(int32_t size, int32_t *ret_size);
short proc_mfree(short id);
short proc_switch(short pid);
short proc_setblock(short pid);
short proc_shrink(short pid, short createswap, void *address, int32_t *size);
/* MyAES's, N.AES's, MultiGEM's */
short graf_vmem(short mode, void **addr, int32_t *size);
short graf_multirubber(short x, short y, short minw, short minh, GRECT *rec, short *outw, short *outh);
short wind_apfind(short x, short y);
short wind_draw(short handle, short startob);
short shel_help(short mode, const char *file, const char *key);
short appl_getcicon(short type, char *name, short size, short *w, short *h, CICON **data);
/* GEM/3's and ViewMAX's */
short xgrf_stepcalc(short orgw, short orgh, short xc, short yc, short w, short h, short *pcx, short *pcy,
                    short *pcnt, short *pxstep, short *pystep);
short xgrf_2box(short cx, short cy, short w, short h, short corners, short cnt, short xstep, short ystep,
                short doubled);
short xgrf_color(short color, short fg, short bg, short style, short pattern);
short xgrf_dtimage(MFDB *image);
/* MagiC's scrolling popup */
short xfrm_popup(OBJECT *tree, short x, short y, short firstscrlob, short lastscrlob, short nlines,
                 void (*init)(OBJECT *, short, short, void *), void *param, short *lastscrlpos);
/* XaAES's (its kernel's own calls answered; shutdown is xa_shutdown here: POSIX has shutdown) */
short appl_options(short mode, short o0, short o1, short o2, short o3, short *out0, short *out1, short *out2,
                   short *out3);
short objc_data(OBJECT *tree, short obj, short mode, void *data);
void button_click(void);
void new_client(void);
void client_exit(void);
short xa_shutdown(void);
short objc_setscroll(OBJECT *tree, short obj);
void rregen(void *w);
void wredraw(void *w);
short appl_pipe(void);
/* WDialog's list box */
short lbox_get_avis(LIST_BOX *box);
/* FreeGEM's properties and shell */
short prop_get(char *program, char *section, char *buffer, short buflen, short options);
short prop_put(char *program, char *section, char *buffer, short options);
short prop_del(char *program, char *section, short options);
short prop_gui_get(short option);
short prop_gui_set(short option, short value);
short xapp_getinfo(short type, short *o1, short *o2, short *o3, short *o4);
short xshl_getshell(char *shell);
short xshl_setshell(char *shell);
/* Geneva's */
short x_appl_flags(short getset, short index, void *flags);
short x_appl_font(short getset, short zero, void *info);
short x_appl_sleep(short id, short sleep);
short x_appl_term(short apid, short retrn, short set_me);
short x_form_center(OBJECT *tree, short *cx, short *cy, short *cw, short *ch);
short x_form_error(char *fmt, short errnum);
short x_form_filename(OBJECT *tree, short obj, short to_from, char *string);
short x_form_mouse(OBJECT *tree, short mx, short my, short clicks, short *edit_obj, short *next_obj, short *edit_idx);
short x_fsel_input(char *inpath, short pathlen, char *files, short sels, short *exbutton, char *label);
short x_graf_blit(GRECT *source, GRECT *dest);
short x_graf_rubberbox(GRECT *area, GRECT *outer, short minw, short minh, short maxw, short maxh, short snap,
                       short lag);
void x_graf_rast2rez(unsigned short *src, long plane_len, short old_planes, MFDB *mfdb, short devspef);
short x_objc_edit(OBJECT *tree, short edit_obj, short key, short shift, short *edit_idx, short mode);
short x_wdial_draw(short handle, short start, short depth);
short x_wdial_change(short handle, short object, short newstate);
short x_wind_tree(short mode, void *wtree);
short x_wind_create(short kind, short xkind, short x, short y, short w, short h);
short x_wind_calc(short type, short kind, short xkind, short x, short y, short w, short h, short *ox, short *oy,
                  short *ow, short *oh);
short x_scrp_get(char *path, short del);
short x_settings(short getset, short length, void *user);
short x_shel_get(short mode, short length, char *buf);
short x_shel_put(short mode, char *buf);
short x_help(char *topic, char *helpfile, short sensitive);
void x_sprintf(char *buf, char *fmt, ...);
void x_sscanf(char *buf, char *fmt, ...);
void x_malloc(void **addr, int32_t size);
short x_mfree(void *addr);
short x_mshrink(void *addr, int32_t newsize);
short x_realloc(void **addr, int32_t newsize);


#endif
