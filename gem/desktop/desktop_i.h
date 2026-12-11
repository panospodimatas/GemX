/* GemX -- the Desktop's own declarations, shared by its files (gem/desktop/desk*.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * desktop.c: the start, the menu bar, the messages, the small things;
 * deskinf.c: the icon theme, DESKTOP.INF, the bundles in /Applications;
 * deskicon.c: an icon drawn, the dock, the desktop's icons;
 * deskwin.c: folder windows, selecting and opening, dragging;
 * deskfile.c: files moved and copied, the trash, installing applications;
 * deskset.c: the appearance, the language and the keyboard, Settings;
 * deskscr.c: a script opened; deskopt.c: Options.
 */
#ifndef DESKTOP_I_H
#define DESKTOP_I_H

#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <limits.h>
#include <osbind.h>
#include <mintbind.h>
#include <aes.h>
#include <vdi.h>
#include <libintl.h>
#include <gemxsys.h>
#include "gemsys.h"
#include "deskshm.h"
#include <sound.h>
#include "look.h"
#include "icofile.h"
#include "appinfo.h"
#include "icons.h"
#include "appinst/appinst.h"
#include "print/print.h"        /* N9d: the printers, the queue */
#include "sysinfo.h"             /* Desk > System Info */
#include <fcntl.h>

#define _(s)            gettext(s)          /* its words in the person's language (G7b, D75) */
#define N_(s)           s                   /* words translated where they are used (tools/mkpot.py finds them) */
#define CELL_W          80                  /* an icon's cell: its image, its name under it */
#define CELL_H          56
#define ICON_X          24                  /* the image's place in it */
#define ICON_Y          4
#define TEXT_Y          37                  /* its name's box: a line of the system font, */
#define TEXT_H          18                  /* Noto Sans 10pt (D53) */
#define TEXT_W          (CELL_W - 4)
#define DOCK_H          42                  /* the dock, along the bottom */
#define DOCK_SLOT       42                  /* an icon's room in it */
#define MAXITEMS        512                 /* a folder's icons */
#define MAXWIN          8
#define MAXDOCK         24                  /* the dock's icons at most; fewer if the screen is narrower */
#define DOCK_ASSISTANT  1                   /* the dock's fixed ones: the Desktop (0), the Assistant (X21), */
#define DOCK_CONSOLE    2                   /* the console; the kept applications after */
#define ASSISTANT_PROG  "/Applications/Assistant.gbx/Assistant.prg"     /* Mentor's app, when there is one (X21) */
#define PBUF            (PATH_MAX + 16)     /* a path, GEMDOS's longest (C9b5a), and a little */
#define WKIND           (NAME | CLOSER | FULLER | MOVER | INFO | SIZER | UPARROW | DNARROW | VSLIDE)

#define WHITE           0
#define BLACK           1
#define LWHITE          8

#define WA_UPPAGE       0
#define WA_DNPAGE       1
#define WA_UPLINE       2
#define WA_DNLINE       3

struct item {
    char name[NAME_MAX + 1];                /* the file's, UTF-8 */
    char path[PBUF];                         /* where it is */
    short kind;                             /* ICON_* */
    short x, y;                             /* the cell's place: the screen's on the desktop, the content's in a window */
    unsigned char sel, folder;
    short node;                             /* a desktop icon's DESKTOP.INF node (C9b5d2); -1 none */
    short img;                              /* its picture, an the Desktop icon number (inf_icon[]); -1 its kind's */
    unsigned long long size;                /* a file's bytes, its date: the text view's, the sort's (D128) */
    long long mtime;
    unsigned char bundle;                   /* an application bundle, NAME.gbx (C12): one icon, its program's */
    short bimg;                             /* 1 + its NAME.INF's icon (bicon[]), 0 none */
    char label[64];                         /* its NAME.INF's name in the language of the day, "" its file's */
};

struct fwin {
    short h;                                /* 0 a free one */
    char path[PBUF];                         /* "/folder/" */
    char title[PBUF], info[64];
    struct item *it;
    int n;
    int top;                                /* the first row shown */
    int cols, rows;
    short full;
    char mask[40];                          /* the files it shows: File > Set file mask (C9b5d), "*" all */
};
#define NAME_MAX_LEN_D  (NAME_MAX + 1)

/* View (D128, OpenGEM's): the windows' files as icons or as rows of text, sorted by name, type, size or date --
 * C9b5d: the Desktop's numbers for them (desk/deskfpd.h's S_NAME...), as its .INF keeps them */
#define ROW_H           18                  /* a row of the text view */
enum { SORT_NAME, SORT_TYPE, SORT_SIZE, SORT_DATE };

/* C9b5d: the Desktop's preferences (Options > Set preferences, Settings' Desktop page) and View's No sort and Size
 * to fit, kept as the Desktop keeps them: the #E line (desk/deskapp.c's INF_E*) of ~/.config/gemx/DESKTOP.INF -- an
 * ST's name for it, TOS 1's (TOS 2-4 read it too), as the user asked; the bare-metal edition's own is DESKTOP.INF */
#define DESK_INF     pref_path("DESKTOP.INF")    /* ~/.config/gemx/DESKTOP.INF */
#define DESK_SPOOL   PRINT_QUEUE                 /* the print jobs, /var/spool/gem (N9d) */
struct desk_prefs {
    int confcpy, confdel, confovwr;         /* ask before copying, deleting, replacing */
    int nosort, fit;                        /* View's No sort and Size to fit */
    int dclick;                             /* the Desktop's double-click speed, 0-4: kept */
    int defdir_window, defpass_full;        /* Desktop configuration: Install application's defaults (C9b5d2) */
    unsigned char e3, e4;                   /* its video mode's bytes: kept as read */
};
struct desk_dock {
    char name[32];
    const uint32_t *argb;                   /* its image, DOCK_ICON square, in colour */
    GRECT r;                                /* the icon's */
    GRECT slot;                             /* its room in the panel */
    uint32_t px[DOCK_ICON * DOCK_ICON];     /* a bundle's own picture, argb pointing here */
    char prog[PBUF];                         /* an application's program (DESKTOP.INF's DOCK=, else a running one's) */
    char aes[9];                            /* its program's AES name, for appl_find */
    int running;                            /* a dot under it */
    int kept;                               /* DESKTOP.INF's DOCK=: there when it is not running */
};
struct desk_run {                             /* the applications running that are not kept, in the order they came */
    char aes[9];
    char prog[PBUF];                         /* its program, "" not found */
};
struct desk_label {
    GRECT r;
    void *px;
};

/* ---- DESKTOP.INF: the desktop's icons, the applications, the files' icons (C9b5d2) ------------- */

/* the Desktop's own file, its lines as desk/deskapp.c reads and writes them (its ANODEs): #M a drive, #T the
 * trash, #O the printer, #X and #V a file's and a folder's shortcut -- the desktop's icons, at a cell of its
 * grid; #G #Y #F #P an installed application (GEM or not, given arguments or not), #I #N #D the icon of the
 * files or folders a mask names; #Z the program started at the start; #E the preferences (above).  The
 * lines we have no use for (#Q, #W, #K, #L...), and ours without a # (the dock's DOCK=, which an ST's
 * desktop passes over), are kept as read and written back.  The desktop's icons
 * live in this file alone; Save desktop writes it, Read .INF file reads another, a real ST's too. */
struct anode {
    char type;                              /* the line's letter */
    short x, y;                             /* a desktop icon's cell */
    short aicon, dicon;                     /* the Desktop's icon numbers (inf_icon[]); -1 none (FF) */
    char letter;                            /* a drive's */
    char appl[PBUF];                        /* a path (a mask for a generic one); a drive's, the trash's label */
    char data[PBUF];                        /* a shortcut's label; an application's document types; a mask */
    char args[128];                         /* an application's arguments */
    unsigned char appdir, isfull, funkey;   /* started in its own folder (else the top window's); a document's
                                               full path given (else its name); its function key, 1-20 */
};
struct desk_inf_icon { const char *file, *name; short kind; const char *alt; };   /* alt: the file a theme without
                                                                                  * file has instead */
#define NINF_ICONS      ((int)(sizeof(inf_icon) / sizeof(inf_icon[0])))
enum { IG_HARD, IG_FLOPPY, IG_FOLDER, IG_TRASH, IG_PRINT, IG_REMOV, IG_APPL, IG_DOCU, IG_RAM, IG_SYSTEM, IG_CDROM,
       IG_TERMINAL, IG_HOME, IG_APPS };

/* how an item is put somewhere: moved on its own drive and copied onto
 * another; copied always (Control); moved always (into the trash) */
enum { PUT_AS_DRIVES, PUT_COPY, PUT_MOVE };

/* ---- the appearance (G6c, D73) --------------------------------------------------------- */

#define APPEAR_MAX      8

/* ---- Settings (D103) ------------------------------------------------------------------
 * GEM's Settings: a window (the AES's window dialog), the categories in a list at its left -- Network,
 * Screen, Sound, Appearance, Locale, Keyboard, Printers -- the chosen one's options at its right, as Xfce's
 * settings show theirs; a choice takes effect at once.  Locale: the language (LANG, for the programs
 * started after), the region's formats (C9b5c: the date's and time's the bare-metal edition's _IDT, the numbers' and
 * money's the locale's) and its 8-bit sets, GemX's PC code page (CODEPAGE) and the Atari programs' (ATARICP)
 * (D33); Keyboard: the person's layouts,
 * the one chosen in force at once (C9b5c: the bare-metal edition's _AKP, Ssystem S_SETCOOKIE), and a field to try it.
 * Each kept in ~/.config/gemx/LANG.INF: the Desktop puts its layout and formats in force at its start, and
 * the boot takes LANG from it (bios/rpi64_ui.c).  The others wait for their parts of the system. */

enum { SC_NETWORK, SC_SCREEN, SC_SOUND, SC_APPEAR, SC_LOCALE, SC_KEYBOARD, SC_PRINTERS, SC_DESKTOP, SC_USERS, SC_N };
struct desk_choice { char language[4], locale[16], keyboard[9], keyboards[80], ataricp[4]; unsigned country, codepage; };

/* ---- the menu bar -------------------------------------------------------------------- */

/* C9b5d: the bar is the Desktop's (desk/desk_rsc.c), as the user asked -- Desk, File, View, Options, their items
 * in its order and words.  Its items that are ours: Execute OpenCon is the console (Enter Commands, Alt+C), Shut
 * down restarts the Pi, Empty trash empties the recoverable Trash, Set background is Appearance, Set
 * preferences and Change resolution are Settings' Desktop and Screen pages.  Install icon, Install application,
 * Install devices, Remove desktop icon, Desktop configuration, Read .INF file and Save desktop are the Desktop's,
 * on DESKTOP.INF (C9b5d2).  Blitter and Cache are not there, as the Desktop hides them without the hardware.  GEM.PRG puts the program's name at the bar's left (D123: "Desk") and the desk
 * accessories after Desk's items. */
enum { M_ROOT, M_BAR, M_ACTIVE, T_DESK, T_FILE, T_VIEW, T_OPTIONS, M_SCREEN,
       B_DESK, I_ABOUT, I_SYSINFO, I_LINE,
       B_FILE, I_OPEN, I_SHOWC, I_HATARI, I_INFO, I_SEARCH, I_FINDALL, I_COMPRESS, I_LINE1, I_NEWF, I_CLOSE, I_CLOSEW, I_CYCLE, I_SELALL, I_MASK, I_LINE2,
       I_DELETE, I_LINE3, I_COMMANDS, I_LOGOUT, I_SHUTDOWN, I_LINE4, I_EMPTY,
       B_VIEW, I_VICONS, I_VTEXT, I_LINE5, I_BYNAME, I_BYTYPE, I_BYSIZE, I_BYDATE, I_NOSORT, I_LINE6, I_FIT,
       I_LINE7, I_BACKGRND,
       B_OPTIONS, I_IICON, I_IAPP, I_IDEV, I_RICON, I_LINE8, I_PREFS, I_CONFIG, I_RES, I_LINE9, I_READINF, I_SAVE,
       NMENU };

/* ---- a script opened: shown, edited or run (the user's, 2026-10-23) ------------------------- */

#define SHOW_ROWS       22
#define SET_OBJS        256

extern short ap, vh, sw, sh;
extern GRECT work, dockr;
extern char trash_dir[PBUF];
extern struct desk_shm *T;
extern struct item dicons[DESK_ICONS + 8];
extern int nd;
extern struct fwin win[MAXWIN];
extern short order[MAXWIN];
extern int norder;
extern int view_text;
extern int sort_key;
extern struct desk_prefs prefs;
void deskinf_read_from (const char *path);
const char *deskinf_e_line (void);
void deskinf_write (void);
int wild (const char *m, const char *s);
int confirm_copy (int n);
int confirm_delete (int n);
short int wcell_h (void);
extern struct desk_dock dock[MAXDOCK];
extern int nkept;
extern struct desk_run run[MAXDOCK];
extern int nrun;
extern int no_label;
extern uint32_t terminal_px[32 * 32];
extern char console_app[64];
extern int ndock;
extern GRECT panel;
extern int hover;
extern struct desk_label label;
void join (char *out, size_t n, const char *a, const char *b, const char *c);
int isect (GRECT a, GRECT b, GRECT *out);
int in (GRECT r, short int x, short int y);
void clip (GRECT r);
void box_fill (GRECT r, short int pen, short int interior, short int style);
void put_rect (struct desk_rect *d, GRECT r);
void short_name (const char *s, char *out, size_t n);
const char *ext_of (const char *name);
short int kind_of (const char *name, int folder);
extern const char *const icon_file[ICONS];
extern uint32_t icon_px[ICONS][32 * 32];
extern int icon_ok[ICONS];
extern char icon_theme[16];
const char *icon_path (const char *file);
const uint32_t *bee_px (void);
const uint32_t *spacebee_px (int size);
const uint32_t *mentor_px (void);
void draw_image (const uint32_t *img, int w, int h, short x, short y);
extern struct anode *nodes;
extern int nnodes;
extern char autorun[PBUF];
extern char *inf_kept;
int is_desk_node (const struct anode *a);
int is_app_node (const struct anode *a);
extern const struct desk_inf_icon inf_icon[14];
extern uint32_t inf_px[NINF_ICONS][32 * 32];
extern int inf_ok[NINF_ICONS];
short int drive_icon (int d);
struct anode *node_new (char type);
void node_free (int k);
void inf_line_keep (const char *l);
void inf_defaults (void);
int inf_read (const char *path);
int inf_write (const char *path);
int wild_list (const char *list, const char *name);
int all_wild (const char *s);
struct anode *app_node (const char *);
short int item_icon (const char *path, const char *name, int folder, int prog);
void icons_load (const char *name);
extern int nbicon;
const char *day_lang (void);
void bundle_dress (struct item *it, const char *path);
int bundle_prog (const struct item *it, char *prg, size_t n);
void bundle_types (void);
void item_from (struct item *it, const char *dir, const char *name, int folder);
void aes_name (const char *run, char out[9]);
void draw_icon (const struct item *it, short int x, short int y, GRECT c, int on_desk);
void desk_label (const char *s, short x, short y, int sel, GRECT c);
GRECT cell (short int x, short int y);
void dock_layout (void);
void dock_keep (const char *prog, int keep);
void dock_defaults (void);
void show_label (int k);
void xy_cell (short int x, short int y, short int *col, short int *row);
int cell_taken (short int col, short int row, int skip);
void free_cell (short int *col, short int *row);
void desk_icons (void);
void note_desk (void);
void desk_draw (GRECT c, int ground);
struct fwin *fw_of (short int h);
void topped (short int h);
void fw_layout (struct fwin *w);
void note_win (struct fwin *w);
void fw_load (struct fwin *w, const char *path);
void fw_redraw (struct fwin *w, GRECT c);
void fw_redraw_all (struct fwin *w);
void log_items (struct fwin *w);
void fw_open (const char *path);
void fw_close (struct fwin *w);
void fw_up (struct fwin *w);
void fw_scroll (struct fwin *w, int rows);
int trash_items (void);
void bare (char *out, size_t n, const char *path);

/* N6f: the volumes the desktop shows, in place of the drives (deskvol.c) */
struct volume { char path[PBUF]; char label[64]; short icon, kind; };
int volumes (struct volume *v, int max);
int volume_of (const char *path, struct volume *out);
int is_volume_path (const char *path);
int same_volume (const char *a, const char *b);
const char *pref_path (const char *name);
/* deskadm.c (N11c, D22): an admin's password asked, the change sent to admind; forgotten when Settings closes */
int  admin_do(const char *why, const char *action, const void *data, size_t len, char *out, size_t on);
void admin_forget(void);
int  password_ask(const char *why, char *pw, size_t pn);
#define IS_VOL(it) ((it)->folder && (it)->kind <= ICON_CARD && is_volume_path((it)->path))
int put_item (const struct item *it, const char *dir, int how);
void desk_all (void);
void refresh_all (void);
void media_tick (void);                     /* N10: /media's volumes followed */
int  media_eject (const char *path, const char *label);
void empty_trash (void);
int is_apps_dir (const char *dir);
int installable (const struct item *it);
int install_into_apps (const char *path, const char *shown);
void desk_icon_redraw (int k);
void make_tail (char *tail, size_t n, const char *line);
void add_arg (char *line, size_t n, const char *a);
int shel_exec (const char *prog, const char *tail, const char *dir);
int start_prog (const char *prog, const char *args);
void open_item (struct fwin *w, struct item *it, int show);
int atari_disk (const char *name);
int floppy_insert (const char *path);
void floppy_ejected (void);
void media_refresh (void);
int atari_prog (const char *name);
void hatari_run (const struct item *it);
int hit_cell (short int x, short int y, short int cx, short int cy);
int win_hit (const struct fwin *w, GRECT wk, int k, short int mx, short int my);
short aes_text_width(const char *s);
void dock_menu (int k);
void desk_click (short int mx, short int my, short int clicks, short int ks);
void win_click (struct fwin *w, short int mx, short int my, short int clicks, short int ks);
int remove_shortcuts (void);
int drag (struct fwin *w, short int mx, short int my, short int ks);
extern OBJECT dlg[48];
extern int ndlg;
short int dl_add (short int parent, short unsigned int type, short unsigned int flags, short unsigned int state, OBSPEC spec, short int x, short int y, short int w, short int h);
void appearance (void);
extern OBJECT st[SET_OBJS];
extern DIALOG *set_dlg;
extern char st_try_text[33], st_try_tmpl[33], st_try_valid[33];
struct locale {
    const char *loc, *name;
    unsigned short idt;
    const char *dec, *grp, *cur;
    unsigned char curpos;
    const char *kbd;
};
const struct locale *locale_of (const char *loc);
extern struct desk_choice choice;
void choice_read (void);
void ted (TEDINFO *t, char *s, short int color, short int just);
void settings_close (void);
void settings_top (void);
void settings (void);
void settings_page (int);
extern OBJECT menu[NMENU];
extern char s_file[48], s_view[48], s_name[48], s_options[48], s_line[];
extern char mtext[NMENU][96];
void menu_words (void);
void view_marks (void);
void menu_make (void);
void about (void);
void system_info (void);
struct fwin *top_fw (void);
void open_console (void);
int name_dialog (const char *title, const char *const *lines, int nlines, const char *label, char *buf, size_t n, int editable);
int valid_name (const char *name);
void show_file (const char *path, const char *name);
void script_open (const struct item *it);
void item_info (void);
void new_folder (void);
void title_of (short int item, char *out, size_t n);
void search_files (void);
void label_of (const char *words, char *out, size_t n);
void desk_key (short int key, short int ks);
void dock_marks (void);
void message (short int *m);
/* queue.inc (Settings' print queue) */
extern DIALOG *q_dlg;
void queue_close(void);
void queue_tick(void);

#endif
