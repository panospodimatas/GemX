/* GemX -- <gem.h>, gemlib's header for GEM programs (D86).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program written for gemlib, the GNU C binding library of the Atari's
 * AES and VDI, includes <gem.h> (or <gemx.h>, <mt_gem.h>, <mt_gemx.h>),
 * links with -lgem and builds unchanged: gemlib's names, numbers, types
 * and calls, on GemX's own AES.SLB and VDI.SLB.  The code behind what
 * this header declares beyond <aes.h> and <vdi.h> is GEMLIB.SLB (-lgem).
 *
 * Written for the bare-metal edition from gemlib's interface (its names and numbers; none
 * of gemlib's code): gemlib 0.44's, as WinDom and CF-Lib expect.
 *
 * - The mt_ calls take the caller's global[] last, for gemlib's threads;
 *   GemX's AES keeps each program's own (_GemParBlk_global), so it is
 *   not needed: mt_appl_init and the resource calls copy it into the
 *   caller's array, the others leave it.
 * - global[]'s pointers are four words each, low first (abi.md §8): the
 *   resource's trees at global[7], not gemlib's global[5]; _AESrscfile and
 *   the others below read GemX's places.
 * - A long is 64 bits here (gemlib's 32): fields of the Atari's files
 *   (RSXHDR) are 32-bit integers; the rest keep gemlib's longs.
 * - Not here: Geneva's x_ calls, XaAES's appl_options and wind_x*,
 *   MagiC's xfrm_popup, NVDI's bitmaps, colour tables and printer
 *   drivers, the 16-bit (Unicode-as-words) text calls but for their
 *   helpers.  pdlg_* exist, and say no printer (a printer driver first).
 */
#ifndef _GEMLIB_H_
#define _GEMLIB_H_
#define _MT_GEMLIB_H_
#define _GEMLIB_X_H_
#define _MT_GEMLIB_X_H_

#include <sys/cdefs.h>
#include <stdint.h>
#define _AD_GEMLIB_HANDLERS 1           /* <aes.h>: the print dialog's handler gemlib's way (D117) */
#include <aes.h>
#include <vdi.h>

#ifndef __CDECL
#define __CDECL
#endif

__BEGIN_DECLS

#define __GEMLIB__          0
#define __GEMLIB_MAJOR__    0
#define __GEMLIB_MINOR__    44
#define __GEMLIB_REVISION__ 0
#define __GEMLIB_BETATAG__  ""
#define MGEMLIB             44
#define __MGEMLIB__         44
#define __GEMLIB_DEFS
#define __GEMLIB_AES
#define __GEMLIB_VDI
#define __GEMLIB_GEMX__   1               /* this <gem.h>, GemX's */

#ifndef INT16
#define INT16 short
#endif

/* ---- gemlib's numbers that <aes.h> and <vdi.h> do not give -------------- */

#define DESKTOP_HANDLE                0
#define DESK                          DESKTOP_HANDLE
#define APC_SYSTEM                    2
#define APC_MENU                      15
#define APC_WIDGETS                   16
#define APC_APP_CONFIG                17
#define APC_INFORM_MESAG              18
#define APCI_HASMBAR                  0x02
#define APCI_HASDESK                  0x04
#define AES_LARGEFONT                 0
#define AES_SMALLFONT                 1
#define AES_SYSTEM                    2
#define AES_LANGUAGE                  3
#define AES_PROCESS                   4
#define AES_PCGEM                     5
#define AES_INQUIRE                   6
#define AES_WDIALOG                   7
#define AES_MOUSE                     8
#define AES_MENU                      9
#define AES_SHELL                     10
#define AES_WINDOW                    11
#define AES_MESSAGE                   12
#define AES_OBJECT                    13
#define AES_FORM                      14
#define AES_EXTENDED                  64
#define AES_NAES                      65
#define AES_VERSION                   96
#define AES_WOPTS                     97
#define AES_WFORM                     98
#define AES_FUNCTIONS                 AES_WFORM
#define AES_AOPTS                     99
#define AES_APPL_OPTION               AES_AOPTS
#define AES_WINX                      22360
#define SYSTEM_FONT                   0
#define OUTLINE_FONT                  1
#define AESLANG_ENGLISH               0
#define AESLANG_GERMAN                1
#define AESLANG_FRENCH                2
#define AESLANG_SPANISH               4
#define AESLANG_ITALIAN               5
#define AESLANG_SWEDISH               6
#define AES_DEVSTATUS_ALPHA           0
#define AES_DEVSTATUS_BETA            1
#define AES_DEVSTATUS_RELEASE         2
#define AES_FDEVSTATUS_STABLE         0x100
#define AES_ARCH_M68000               0
#define AES_ARCH_M68010               1
#define AES_ARCH_M68020               2
#define AES_ARCH_M68030               3
#define AES_ARCH_M68040               4
#define AES_ARCH_M68060               5
#define AES_ARCH_M6802060             6
#define AES_ARCH_COLDFIRE             7
#define AGI_WFORM                     1
#define AGI_AOPTS                     2
#define AGI_OBJCDATA                  4
#define AOPT_CLEAR                    0
#define AOPT_SET                      1
#define AO0_WF_SLIDE                  1
#define AO0_OBJC_EDIT                 2
#define APR_NOWAIT                    -1
#define APP_DESK                      2
#define X_APS_CHILD0                  0x7100
#define X_APS_CHILD                   0x7101
#define X_APS_CHEXIT                  (-1)
#define APP_AESSYS                    0x10
#define APP_AESTHREAD                 0x20
#define APPEVNT_TIMER                 0
#define APPEVNT_BUTTON                1
#define APPEVNT_MOUSE                 2
#define APPEVNT_KEYBOARD              3
#define LEFT_BUTTON                   0x0001
#define RIGHT_BUTTON                  0x0002
#define MIDDLE_BUTTON                 0x0004
#define K_RSHIFT                      0x0001
#define K_LSHIFT                      0x0002
#define K_CTRL                        0x0004
#define K_ALT                         0x0008
#define EDC_INQUIRE                   0
#define EDC_SET                       1
#define WM_BOTTOM                     33
#define WM_TOOLBAR                    37
#define WM_REPOSED                    38
#define CT_UPDATE                     50
#define CT_MOVE                       51
#define CT_NEWTOP                     52
#define CT_SWITCH                     53
#define CT_KEY                        53
#define RESCHG_COMPLETED              61
#define SC_CHANGED                    80
#define PRN_CHANGED                   82
#define FNT_CHANGED                   83
#define THR_EXIT                      88
#define PA_EXIT                       89
#define WM_M_BDROPPED                 100
#define SM_M_SPECIAL                  101
#define SM_M_RES2                     102
#define SM_M_RES3                     103
#define SM_M_RES4                     104
#define SM_M_RES5                     105
#define SM_M_RES6                     106
#define SM_M_RES7                     107
#define SM_M_RES8                     108
#define SM_M_RES9                     109
#define SMC_TIDY_UP                   0
#define SMC_TERMINATE                 1
#define SMC_SWITCH                    2
#define SMC_FREEZE                    3
#define SMC_UNFREEZE                  4
#define SMC_TASKSWITCH                5
#define SMC_UNHIDEALL                 6
#define SMC_HIDEOTHERS                7
#define SMC_HIDEACT                   8
#define WM_WHEEL                      345
#define WM_SHADED                     22360
#define WM_UNSHADED                   22361
#define X_MN_SELECTED                 0xE000
#define X_WM_SELECTED                 0xE100
#define X_GET_HELP                    0xE200
#define X_WM_HSPLIT                   0xE400
#define X_WM_VSPLIT                   0xE500
#define X_WM_ARROWED2                 0xE600
#define X_WM_HSLID2                   0xE700
#define X_WM_VSLID2                   0xE800
#define X_WM_OBJECT                   0xE900
#define X_WM_VECKEY                   0xEA00
#define X_WM_VECSW                    0xEA01
#define X_WM_VECEVNT                  0xEA02
#define X_WM_RECSTOP                  0xEA10
#define MO_ENTER                      0
#define MO_LEAVE                      1
#define MU_WHEEL                      0x0040
#define MU_MX                         0x0080
#define MU_NORM_KEYBD                 0x0100
#define MU_DYNAMIC_KEYBD              0x0200
#define X_MU_DIALOG                   0x4000
#define FA_NOICON                     "[0]"
#define FA_ERROR                      "[1]"
#define FA_QUESTION                   "[2]"
#define FA_STOP                       "[3]"
#define FA_INFO                       "[4]"
#define FA_DISK                       "[5]"
#define X_FMD_START                   1000
#define X_FMD_FINISH                  1003
#define FERR_FILENOTFOUND             2
#define FERR_PATHNOTFOUND             3
#define FERR_NOHANDLES                4
#define FERR_ACCESSDENIED             5
#define FERR_LOWMEM                   8
#define FERR_BADENVIRON               10
#define FERR_BADFORMAT                11
#define FERR_BADDRIVE                 15
#define FERR_DELETEDIR                16
#define FERR_NOFILES                  18
#define FSEL_CANCEL                   0
#define FSEL_OK                       1
#define SCROLL_NO                     0
#define SCROLL_YES                    1
#define MENU_REMOVE                   0
#define MENU_INSTALL                  1
#define MENU_GETMODE                  3
#define MENU_SETMODE                  4
#define MENU_UPDATE                   5
#define MENU_INSTL                    100
#define MENU_HIDDEN                   0x0001
#define MENU_PULLDOWN                 0x0002
#define MENU_SHADOWED                 0x0004
#define UNCHECK                       0
#define CHECK                         1
#define DISABLE                       0
#define ENABLE                        1
#define SCROLL_LISTBOX                -1
#define REG_NEWNAME                   -1
#define MN_CHANGE                     1
#define HIGHLIGHT                     0
#define UNHIGHLIGHT                   1
#define SHEL_BUFSIZE                  (-1)
#define SHP_HELP                      0
#define SWM_LAUNCH                    0
#define SWM_LAUNCHNOW                 1
#define SWM_LAUNCHACC                 3
#define SWM_SHUTDOWN                  4
#define SWM_REZCHANGE                 5
#define SWM_BROADCAST                 7
#define SWM_NEWMSG                    9
#define SWM_AESMSG                    10
#define SWM_THRCREATE                 20
#define SWM_THREXIT                   21
#define SWM_THRKILL                   22
#define SHW_INFRECGN                  SWM_NEWMSG
#define SHW_AESSEND                   SWM_AESMSG
#define SHW_THR_CREATE                SWM_THRCREATE
#define SHW_THR_EXIT                  SWM_THREXIT
#define SHW_THR_KILL                  SWM_THRKILL
#define TOSAPP                        0
#define GEMAPP                        1
#define SHW_IMMED                     0
#define SHW_CHAIN                     1
#define SHW_DOS                       2
#define SHW_PARALLEL                  100
#define SHW_SINGLE                    101
#define CL_NORMAL                     0
#define CL_PARSE                      1
#define SD_ABORT                      0
#define SD_PARTIAL                    1
#define SD_COMPLETE                   2
#define ENVIRON_SIZE                  0
#define ENVIRON_COPY                  2
#define NM_APTERM                     0x0001
#define NM_INHIBIT_HIDE               0x0002
#define AP_AESTERM                    52
#define SW_PSETLIMIT                  0x0100
#define SW_PRENICE                    0x0200
#define SW_DEFDIR                     0x0400
#define SW_ENVIRON                    0x0800
#define SW_UID                        0x1000
#define SW_GID                        0x2000
#define SHW_XMDFLAGS                  0x1000
#define XSHW_RUNANY                   0x00E0
#define XSHW_RUNAPP                   0x00E1
#define XSHW_RUNACC                   0x00E3
#define XSHD_FLAGS                    (1<<15)
#define SHW_XMDLIMIT                  SW_PSETLIMIT
#define SHW_XMDNICE                   SW_PRENICE
#define SHW_XMDDEFDIR                 SW_DEFDIR
#define SHW_XMDENV                    SW_ENVIRON
#define SCRAP_CSV                     0x0001
#define SCRAP_TXT                     0x0002
#define SCRAP_GEM                     0x0004
#define SCRAP_IMG                     0x0008
#define SCRAP_DCA                     0x0010
#define SCRAP_DIF                     0x0020
#define SCRAP_USR                     0x8000
#define HOTCLOSEBOX                   0x1000
#define MENUBAR                       0x1000
#define BACKDROP                      0x2000
#define SMALLER                       0x4000
#define BORDER                        0x8000
#define ICONIFIER                     SMALLER
#define WF_FIRSTAREAXYWH              13
#define WF_COLOR                      18
#define WF_DCOLOR                     19
#define WF_BEVENT                     24
#define WF_ICONIFY                    26
#define WF_UNICONIFY                  27
#define WF_UNICONIFYXYWH              28
#define WF_TOOLBAR                    30
#define WF_FTOOLBAR                   31
#define WF_NTOOLBAR                   32
#define WF_MENU                       33
#define WF_WHEEL                      40
#define WF_OPTS                       41
#define WF_CALCF2W                    42
#define WF_CALCW2F                    43
#define WF_CALCF2U                    44
#define WF_CALCU2F                    45
#define WF_MAXWORKXYWH                46
#define WF_STATUSBAR                  0x4758    /* GemX's: <aes.h> */
#define WF_M_BACKDROP                 100
#define WF_M_OWNER                    101
#define WF_M_WINDLIST                 102
#define WF_MINXYWH                    103
#define WF_INFOXYWH                   104
#define WF_WIDGETS                    200
#define WF_APPICON                    201
#define WF_USER_POINTER               230
#define WF_WIND_ATTACH                231
#define WF_TOPMOST                    232
#define WF_BITMAP                     233
#define WF_OPTIONS                    234
#define WF_FULLSCREEN                 235
#define WF_OBFLAG                     1001
#define WF_OBTYPE                     1002
#define WF_OBSPEC                     1003
#define X_WF_MENU                     0x1100
#define X_WF_DIALOG                   0x1200
#define X_WF_DIALWID                  0x1300
#define X_WF_DIALHT                   0x1400
#define X_WF_DFLTDESK                 0x1500
#define X_WF_MINMAX                   0x1600
#define X_WF_HSPLIT                   0x1700
#define X_WF_VSPLIT                   0x1800
#define X_WF_SPLMIN                   0x1900
#define X_WF_HSLIDE2                  0x1a00
#define X_WF_VSLIDE2                  0x1b00
#define X_WF_HSLSIZE2                 0x1c00
#define X_WF_VSLSIZE2                 0x1d00
#define X_WD_ACTIVE                   1
#define X_WD_BLITSCRL                 2
#define X_WD_KEYS                     4
#define X_WF_DIALFLGS                 0x1e00
#define X_WF_OBJHAND                  0x1f00
#define X_WF_DIALEDIT                 0x2000
#define X_WF_DCOLSTAT                 0x2100
#define WF_WINX                       22360
#define WF_WINXCFG                    22361
#define WF_DDELAY                     22362
#define WF_SHADE                      22365
#define WF_STACK                      22366
#define WF_TOPALL                     22367
#define WF_BOTTOMALL                  22368
#define BEVENT_WORK                   0x0001
#define BEVENT_INFO                   0x0002
#define WO0_WHEEL                     0x0001
#define WO0_FULLREDRAW                0x0002
#define WO0_NOBLITW                   0x0004
#define WO0_NOBLITH                   0x0008
#define WO0_SENDREPOS                 0x0010
#define WO0_WCOWORK                   0x0020
#define WO1_NONE                      0x0000
#define WO2_NONE                      0x0000
#define WHEEL_MESAG                   0
#define WHEEL_ARROWED                 1
#define WHEEL_SLIDER                  2
#define W_BOX                         0
#define W_TITLE                       1
#define W_CLOSER                      2
#define W_NAME                        3
#define W_FULLER                      4
#define W_INFO                        5
#define W_DATA                        6
#define W_WORK                        7
#define W_SIZER                       8
#define W_VBAR                        9
#define W_UPARROW                     10
#define W_DNARROW                     11
#define W_VSLIDE                      12
#define W_VELEV                       13
#define W_HBAR                        14
#define W_LFARROW                     15
#define W_RTARROW                     16
#define W_HSLIDE                      17
#define W_HELEV                       18
#define W_SMALLER                     19
#define W_BOTTOMER                    20
#define W_HIDER                       30
#define WA_WHEEL                      8
#define WA_UPSCAN                     8
#define WA_DNSCAN                     9
#define WA_LFSCAN                     10
#define WA_RTSCAN                     11
#define NO_BLOCK                      0x100
#define BEE                           2
#define HOURGLASS                     2
#define X_LFTRT                       8
#define X_UPDOWN                      9
#define M_LAST                        260
#define X_MRESET                      1000
#define X_MGET                        1001
#define X_SET_SHAPE                   1100
#define M_FORCE                       0x8000
#define MAX_LEN                       81
#define IP_HOLLOW                     0
#define IP_1PATT                      1
#define IP_2PATT                      2
#define IP_3PATT                      3
#define IP_4PATT                      4
#define IP_5PATT                      5
#define IP_6PATT                      6
#define IP_SOLID                      7
#define G_SWBUTTON                    34
#define G_POPUP                       35
#define G_WINTITLE                    36
#define G_SHORTCUT                    38
#define G_SLIST                       39
#define G_EXTBOX                      40
#define G_OBLINK                      41
#define G_UNKNOWN                     42
#define OF_FL3DMASK                   (OF_FL3DIND|OF_FL3DBAK|OF_FL3DACT)
#define OF_FLAG11                     OF_SUBMENU
#define OF_FLAG12                     0x1000
#define OF_FLAG13                     0x2000
#define OF_FLAG14                     0x4000
#define OF_FLAG15                     0x8000
#define OS_WHITEBAK                   0x0040
#define OS_DRAW3D                     0x0080
#define OS_STATE08                    0x0100
#define OS_STATE09                    0x0200
#define OS_STATE10                    0x0400
#define OS_STATE11                    0x0800
#define OS_STATE12                    0x1000
#define OS_STATE13                    0x2000
#define OS_STATE14                    0x4000
#define OS_STATE15                    0x8000
#define G_WHITE                       0
#define G_BLACK                       1
#define G_RED                         2
#define G_GREEN                       3
#define G_BLUE                        4
#define G_CYAN                        5
#define G_YELLOW                      6
#define G_MAGENTA                     7
#define G_LWHITE                      8
#define G_LBLACK                      9
#define G_LRED                        10
#define G_LGREEN                      11
#define G_LBLUE                       12
#define G_LCYAN                       13
#define G_LYELLOW                     14
#define G_LMAGENTA                    15
#define ED_DISABLE                    5
#define ED_ENABLE                     6
#define ED_CRSRON                     7
#define ED_CRSROFF                    8
#define ED_MARK                       9
#define ED_STRING                     10
#define ED_SETPTEXT                   11
#define ED_SETPTMPLT                  12
#define ED_SETPVALID                  13
#define ED_GETPTEXT                   14
#define ED_GETPTMPLT                  15
#define ED_GETPVALID                  16
#define ED_CRSR                       100
#define ED_DRAW                       103
#define ED_REDRAW                     200
#define ED_XINIT                      201
#define ED_XCHAR                      202
#define ED_XEND                       203
#define ED_CHGTEXTPTR                 204
#define ED_CHGTMPLPTR                 205
#define NO_DRAW                       0
#define REDRAW                        1
#define OO_LAST                       -1
#define OO_FIRST                      0
#define MX_ENABLE3D                   10
#define MENUCOL                       11
#define AES_CTRLMAX                   5
#define AES_GLOBMAX                   16
#define AES_INTINMAX                  16
#define AES_INTOUTMAX                 16
#define AES_ADDRINMAX                 16
#define AES_ADDROUTMAX                16
#define NOT_S                         12
#define BEZ_BEZIER                    0x01
#define BEZ_POLYLINE                  0x00
#define BEZ_NODRAW                    0x02
#define IMAGE_LEFT                    0
#define IMAGE_CENTER                  1
#define IMAGE_RIGHT                   2
#define IMAGE_TOP                     0
#define IMAGE_BOTTOM                  2
#define NOJUSTIFY                     0
#define JUSTIFY                       1
#define COLOR_REQUESTED               0
#define COLOR_ACTUAL                  1
#define GDOS_NONE                     (-2L)
#define GDOS_FSM                      0x5F46534DL
#define GDOS_FNT                      0x5F464E54L
#define VINMODE_LOCATOR               1
#define VINMODE_VALUATOR              2
#define VINMODE_CHOICE                3
#define VINMODE_STRING                4
#define CACHE_CHAR                    0
#define CACHE_MISC                    1
#define DEV_MISSING                   0
#define DEV_INSTALLED                 1
#define BITMAP_FONT                   0
#define PERIMETER_OFF                 0
#define PERIMETER_ON                  1
#define SQUARE                        0
#define ROUND                         2
#define LE_SQUARED                    SQUARE
#define LE_ARROWED                    ARROWED
#define LE_ROUNDED                    ROUND
#define LDASHED                       2
#define DOTTED                        3
#define DASHDOTDOT                    6
#define LT_SOLID                      SOLID
#define LT_LONGDASH                   LDASHED
#define LT_DOTTED                     DOTTED
#define LT_DASHDOT                    DASHDOT
#define LT_DASHED                     DASH
#define LT_DASHDOTDOT                 DASHDOTDOT
#define LT_USERDEF                    USERLINE
#define MRKR_DOT                      1
#define MRKR_PLUS                     2
#define MRKR_ASTERISK                 3
#define MRKR_BOX                      4
#define MRKR_CROSS                    5
#define MRKR_DIAMOND                  6
#define MT_DOT                        MRKR_DOT
#define MT_PLUS                       MRKR_PLUS
#define MT_ASTERISK                   MRKR_ASTERISK
#define MT_SQUARE                     MRKR_BOX
#define MT_DCROSS                     MRKR_CROSS
#define MT_DIAMOND                    MRKR_DIAMOND
#define TA_LEFT                       0
#define TA_CENTER                     1
#define TA_RIGHT                      2
#define TA_BASE                       0
#define TA_HALF                       1
#define TA_ASCENT                     2
#define TA_BOTTOM                     3
#define TA_DESCENT                    4
#define TA_TOP                        5
#define MAP_BITSTREAM                 0
#define MAP_ATARI                     1
#define MAP_UNICODE                   2
#define TXT_SHADOWED                  0x0020
#define TF_NORMAL                     TXT_NORMAL
#define TF_THICKENED                  TXT_THICKENED
#define TF_LIGHTENED                  TXT_LIGHT
#define TF_SLANTED                    TXT_SKEWED
#define TF_UNDERLINED                 TXT_UNDERLINED
#define TF_OUTLINED                   TXT_OUTLINED
#define TF_SHADOWED                   TXT_SHADOWED
#define APP_ERROR                     0
#define SCREEN_ERROR                  1
#define NO_ERROR                      0
#define CHAR_NOT_FOUND                1
#define FILE_READERR                  8
#define FILE_OPENERR                  9
#define BAD_FORMAT                    10
#define CACHE_FULL                    11
#define MISC_ERROR                    (-1)
#define TRACK_NONE                    0
#define TRACK_NORMAL                  1
#define TRACK_TIGHT                   2
#define TRACK_VERYTIGHT               3
#define PAIR_OFF                      0
#define PAIR_ON                       1
#define SCRATCH_BOTH                  0
#define SCRATCH_BITMAP                1
#define SCRATCH_NONE                  2
#define SLM_OK                        0
#define SLM_ERROR                     2
#define SLM_NOTONER                   3
#define SLM_NOPAPER                   5
#define udef_vs_color                 vs_color
#define udef_vswr_mode                vswr_mode
#define udef_vsf_color                vsf_color
#define udef_vsf_interior             vsf_interior
#define udef_vsf_perimeter            vsf_perimeter
#define udef_vsf_style                vsf_style
#define udef_vsf_udpat                vsf_udpat
#define udef_vsl_color                vsl_color
#define udef_vsl_ends                 vsl_ends
#define udef_vsl_type                 vsl_type
#define udef_vsl_udsty                vsl_udsty
#define udef_vsl_width                vsl_width
#define udef_vsm_color                vsm_color
#define udef_vsm_height               vsm_height
#define udef_vsm_type                 vsm_type
#define udef_vst_alignment            vst_alignment
#define udef_vst_color                vst_color
#define udef_vst_effects              vst_effects
#define udef_vst_font                 vst_font
#define udef_vst_height               vst_height
#define udef_vst_point                vst_point
#define udef_vst_rotation             vst_rotation
#define udef_v_clrwk                  v_clrwk
#define udef_v_clsvwk                 v_clsvwk
#define udef_v_clswk                  v_clswk
#define udef_v_opnvwk                 v_opnvwk
#define udef_v_opnwk                  v_opnwk
#define udef_v_updwk                  v_updwk
#define udef_vs_clip                  vs_clip
#define udef_vs_clip_pxy              vs_clip_pxy
#define udef_vs_clip_off              vs_clip_off
#define udef_vst_load_fonts           vst_load_fonts
#define udef_vst_unload_fonts         vst_unload_fonts
#define v_curaddress                  vs_curaddress
#define udef_v_dspcur                 v_dspcur
#define udef_v_hardcopy               v_hardcopy
#define udef_v_rmcur                  v_rmcur
#define udef_vq_tabstatus             vq_tabstatus
#define udef_v_meta_extents           v_meta_extents
#define udef_v_write_meta             v_write_meta
#define udef_vm_coords                vm_coords
#define udef_vm_pagesize              vm_pagesize
#define udef_v_curdown                v_curdown
#define udef_v_curhome                v_curhome
#define udef_v_curleft                v_curleft
#define udef_v_curright               v_curright
#define udef_v_curup                  v_curup
#define udef_v_eeol                   v_eeol
#define udef_v_eeos                   v_eeos
#define udef_v_enter_cur              v_enter_cur
#define udef_v_exit_cur               v_exit_cur
#define udef_v_rvoff                  v_rvoff
#define udef_v_rvon                   v_rvon
#define udef_vq_chcells               vq_chcells
#define udef_vq_curaddress            vq_curaddress
#define udef_vs_curaddress            vs_curaddress
#define udef_vq_cellarray             vq_cellarray
#define udef_vq_color                 vq_color
#define udef_vq_extnd                 vq_extnd
#define udef_vqf_attributes           vqf_attributes
#define udef_vqin_mode                vqin_mode
#define udef_vql_attributes           vql_attributes
#define udef_vqm_attributes           vqm_attributes
#define udef_vqt_attributes           vqt_attributes
#define udef_vqt_fontinfo             vqt_fontinfo
#define udef_vqt_name                 vqt_name
#define udef_vqt_width                vqt_width
#define udef_vq_gdos                  vq_gdos
#define udef_vq_vgdos                 vq_vgdos
#define udef_v_hide_c                 v_hide_c
#define udef_v_show_c                 v_show_c
#define udef_vex_butv                 vex_butv
#define udef_vex_curv                 vex_curv
#define udef_vex_motv                 vex_motv
#define udef_vex_timv                 vex_timv
#define udef_vq_key_s                 vq_key_s
#define udef_vq_mouse                 vq_mouse
#define udef_vrq_choice               vrq_choice
#define udef_vrq_locator              vrq_locator
#define udef_vrq_valuator             vrq_valuator
#define udef_vsc_form                 vsc_form
#define udef_vsin_mode                vsin_mode
#define udef_vsm_choice               vsm_choice
#define udef_vsm_locator              vsm_locator
#define udef_vsm_valuator             vsm_valuator
#define udef_v_arc                    v_arc
#define udef_v_bar                    v_bar
#define udef_v_cellarray              v_cellarray
#define udef_v_circle                 v_circle
#define udef_v_contourfill            v_contourfill
#define udef_v_ellarc                 v_ellarc
#define udef_v_ellipse                v_ellipse
#define udef_v_ellpie                 v_ellpie
#define udef_v_fillarea               v_fillarea
#define udef_v_pieslice               v_pieslice
#define udef_v_pline                  v_pline
#define udef_v_pmarker                v_pmarker
#define udef_v_rbox                   v_rbox
#define udef_v_rfbox                  v_rfbox
#define udef_vr_recfl                 vr_recfl
#define udef_v_get_pixel              v_get_pixel
#define udef_vr_trnfm                 vr_trnfm
#define udef_vro_cpyfm                vro_cpyfm
#define udef_vrt_cpyfm                vrt_cpyfm
#define VDI_CNTRLMAX                  15
#define VDI_INTINMAX                  1024
#define VDI_INTOUTMAX                 512
#define VDI_PTSINMAX                  1024
#define VDI_PTSOUTMAX                 256
#define FNTS_DISPLAY                  2
#define FNTS_OPTION                   FNTS_OPT
#define GEMLIB_XATTR                  void
#define SORTDEFAULT                   (-1)
#define PRN_STD_SUBS                  0x0001
#define PRN_FSM_SUBS                  0x0002
#define PRN_QD_SUBS                   0x0004
#define PDLG_CHG_SUB                  0x80000000L
#define PDLG_IS_BUTTON                0x40000000L
#define PDLG_PREBUTTON                0x20000000L
#define PDLG_PB_OK                    1
#define PDLG_PB_CANCEL                2
#define PDLG_PB_DEVICE                3
#define PDLG_BUT_OK                   (PDLG_PREBUTTON + PDLG_PB_OK)
#define PDLG_BUT_CNCL                 (PDLG_PREBUTTON + PDLG_PB_CANCEL)
#define PDLG_BUT_DEV                  (PDLG_PREBUTTON + PDLG_PB_DEVICE)
#define NO_CC_BITS                    16
#define DC_NONE                       0
#define DC_FLOYD                      1
#define NO_DC_BITS                    1
#define PDLG_OUTFILES                 5
#define PC_FILE                       0x0001
#define PC_SERIAL                     0x0002
#define PC_PARALLEL                   0x0004
#define PC_ACSI                       0x0008
#define PC_SCSI                       0x0010
#define PC_BACKGROUND                 0x0080
#define PC_SCALING                    0x0100
#define PC_COPIES                     0x0200
#define MC_PORTRAIT                   0x0001
#define MC_LANDSCAPE                  0x0002
#define MC_REV_PTRT                   0x0004
#define MC_REV_LNDSCP                 0x0008
#define MC_ORIENTATION                0x000f
#define MC_SLCT_CMYK                  0x0400
#define MC_CTRST_BRGHT                0x0800
#define PLANE_BLACK                   0x0001
#define PLANE_YELLOW                  0x0002
#define PLANE_MAGENTA                 0x0004
#define PLANE_CYAN                    0x0008
#define PLANE_MASK                    (PLANE_BLACK|PLANE_YELLOW|PLANE_MAGENTA|PLANE_CYAN)
#define DM_BG_PRINTING                0x0001
#define mt_lbox_get_avis              mt_lbox_get_visible
#define mt_lbox_get_first             mt_lbox_get_afirst
#define mt_lbox_set_slider            mt_lbox_set_asldr
#define mt_lbox_scroll_to             mt_lbox_ascroll_to
#define HNDL_MOVE                     (-9)
#define mt_edit_get_color             mt_edit_get_colour
#define mt_edit_set_color             mt_edit_set_colour
#define GENEVA_COOKIE                 0x476E7661L
#define GENEVA_VER                    0x0106
#define X_LONGEDIT                    -71
#define X_MAGMASK                     0xF000
#define X_MAGIC                       0x9000
#define X_PREFER                      0x0040
#define X_DRAW3D                      0x0080
#define X_ROUNDED                     0x0100
#define X_KBD_EQUIV                   0x0200
#define X_SMALLTEXT                   0x0400
#define X_SHADOWTEXT                  0x0800
#define X_BOLD                        0x4000
#define X_ITALICS                     0x8000
#define X_MOVER                       17
#define X_RADCHKUND                   18
#define X_UNDERLINE                   19
#define X_GROUP                       20
#define X_HELP                        21
#define X_UNDO                        31
#define X_USRDEFPRE                   90
#define X_USRDEFPOST                  91
#define X_GRAYMENU                    92
#define SET_VER                       0x0106
#define XS_UPPAGE                     WA_UPPAGE
#define XS_DNPAGE                     WA_DNPAGE
#define XS_UPLINE                     WA_UPLINE
#define XS_DNLINE                     WA_DNLINE
#define XS_LFPAGE                     WA_LFPAGE
#define XS_RTPAGE                     WA_RTPAGE
#define XS_LFLINE                     WA_LFLINE
#define XS_RTLINE                     WA_RTLINE
#define XS_CLOSE                      8
#define XS_CYCLE                      9
#define XS_FULL                       10
#define XS_LFINFO                     11
#define XS_RTINFO                     12
#define X_SHLOADSAVE                  -1
#define X_SHOPEN                      0
#define X_SHACCESS                    1
#define X_SHCLOSE                     2
#define X_MENU                        0x0001
#define X_HSPLIT                      0x0002
#define X_VSPLIT                      0x0004
#define X_WT_GETCNT                   0
#define X_WT_READ                     1
#define X_WT_SET                      2
#define X_WTFL_RESIZE                 1
#define X_WTFL_CLICKS                 2
#define X_WTFL_SLIDERS                4
#define WGCLOSE                       1
#define WGMOVE                        2
#define WGICONIZ                      3
#define WGBACK                        4
#define WGFULL                        5
#define WGILEFT                       6
#define WGINFO                        7
#define WGIRT                         8
#define WGTOOLBOX                     9
#define WGMNLEFT                      10
#define WGMENU                        11
#define WGMNRT                        12
#define WGUP                          13
#define WGVBIGSL                      14
#define WGVSMLSL                      15
#define WGDOWN                        16
#define WGVSPLIT                      17
#define WGUP2                         18
#define WGVBIGSL2                     19
#define WGVSMLSL2                     20
#define WGDOWN2                       21
#define WGLEFT                        22
#define WGHBIGSL                      23
#define WGHSMLSL                      24
#define WGRT                          25
#define WGHSPLIT                      26
#define WGLEFT2                       27
#define WGHBIGSL2                     28
#define WGHSMLSL2                     29
#define WGRT2                         30
#define WGSIZE                        31
#define X_APF_GET_INDEX               0
#define X_APF_SET_INDEX               1
#define X_APF_DEL_INDEX               2
#define X_APF_GET_ID                  3
#define X_APF_SET_ID                  4
#define X_APF_SEARCH                  5
#define udef_vq_scrninfo              vq_scrninfo
#define udef_vqt_devinfo              vqt_devinfo
#define udef_vqt_ext_name             vqt_ext_name
#define udef_vqt_xfntinfo             vqt_xfntinfo
#define udef_vst_arbpt                vst_arbpt
#define udef_vst_arbpt32              vst_arbpt32
#define udef_vst_setsize              vst_setsize
#define udef_vst_setsize32            vst_setsize32
#define udef_v_create_driver_info     v_create_driver_info
#define udef_v_delete_driver_info     v_delete_driver_info
#define udef_v_read_default_settings  v_read_default_settings
#define udef_v_write_default_settings v_write_default_settings
#define PX_1COMP                      0x01000000L
#define PX_3COMP                      0x03000000L
#define PX_4COMP                      0x04000000L
#define PX_REVERSED                   0x00800000L
#define PX_xFIRST                     0x00400000L
#define PX_kFIRST                     0x00200000L
#define PX_aFIRST                     0x00100000L
#define PX_PACKED                     0x00020000L
#define PX_PLANES                     0x00010000L
#define PX_IPLANES                    0x00000000L
#define PX_USES1                      0x00000100L
#define PX_USES2                      0x00000200L
#define PX_USES3                      0x00000300L
#define PX_USES4                      0x00000400L
#define PX_USES8                      0x00000800L
#define PX_USES15                     0x00000f00L
#define PX_USES16                     0x00001000L
#define PX_USES24                     0x00001800L
#define PX_USES32                     0x00002000L
#define PX_USES48                     0x00003000L
#define PX_1BIT                       0x00000001L
#define PX_2BIT                       0x00000002L
#define PX_3BIT                       0x00000003L
#define PX_4BIT                       0x00000004L
#define PX_8BIT                       0x00000008L
#define PX_16BIT                      0x00000010L
#define PX_24BIT                      0x00000018L
#define PX_32BIT                      0x00000020L
#define PX_48BIT                      0x00000030L
#define PX_CMPNTS                     0x0f000000L
#define PX_FLAGS                      0x00f00000L
#define PX_PACKING                    0x00030000L
#define PX_USED                       0x00003f00L
#define PX_BITS                       0x0000003fL
#define PX_ATARI1                     ( PX_PACKED + PX_1COMP + PX_USES1 + PX_1BIT )
#define PX_ATARI2                     ( PX_IPLANES + PX_1COMP + PX_USES2 + PX_2BIT )
#define PX_ATARI4                     ( PX_IPLANES + PX_1COMP + PX_USES4 + PX_4BIT )
#define PX_ATARI8                     ( PX_IPLANES + PX_1COMP + PX_USES8 + PX_8BIT )
#define PX_FALCON15                   ( PX_PACKED + PX_3COMP + PX_USES16 + PX_16BIT )
#define PX_MAC1                       ( PX_PACKED + PX_1COMP + PX_USES1 + PX_1BIT )
#define PX_MAC4                       ( PX_PACKED + PX_1COMP + PX_USES4 + PX_4BIT )
#define PX_MAC8                       ( PX_PACKED + PX_1COMP + PX_USES8 + PX_8BIT )
#define PX_MAC15                      ( PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES15 + PX_16BIT )
#define PX_MAC32                      ( PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES24 + PX_32BIT )
#define PX_VGA1                       ( PX_PACKED + PX_1COMP + PX_USES1 + PX_1BIT )
#define PX_VGA4                       ( PX_PLANES + PX_1COMP + PX_USES4 + PX_4BIT )
#define PX_VGA8                       ( PX_PACKED + PX_1COMP + PX_USES8 + PX_8BIT )
#define PX_VGA15                      ( PX_REVERSED + PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES15 + PX_16BIT )
#define PX_VGA16                      ( PX_REVERSED + PX_PACKED + PX_3COMP + PX_USES16 + PX_16BIT )
#define PX_VGA24                      ( PX_REVERSED + PX_PACKED + PX_3COMP + PX_USES24 + PX_24BIT )
#define PX_VGA32                      ( PX_REVERSED + PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES24 + PX_32BIT )
#define PX_MATRIX16                   ( PX_PACKED + PX_3COMP + PX_USES16 + PX_16BIT )
#define PX_NOVA32                     ( PX_PACKED + PX_3COMP + PX_USES24 + PX_32BIT )
#define PX_PRN1                       ( PX_PACKED + PX_1COMP + PX_USES1 + PX_1BIT )
#define PX_PRN8                       ( PX_PACKED + PX_1COMP + PX_USES8 + PX_8BIT )
#define PX_PRN32                      ( PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES24 + PX_32BIT )
#define PX_PREF1                      ( PX_PACKED + PX_1COMP + PX_USES1 + PX_1BIT )
#define PX_PREF2                      ( PX_PACKED + PX_1COMP + PX_USES2 + PX_2BIT )
#define PX_PREF4                      ( PX_PACKED + PX_1COMP + PX_USES4 + PX_4BIT )
#define PX_PREF8                      ( PX_PACKED + PX_1COMP + PX_USES8 + PX_8BIT )
#define PX_PREF15                     ( PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES15 + PX_16BIT )
#define PX_PREF32                     ( PX_xFIRST + PX_PACKED + PX_3COMP + PX_USES24 + PX_32BIT )
#define COLOR_TAB_MAGIC               0x63746162L
#define CBITMAP_MAGIC                 0x6362746dL
#define T_NOT                         4
#define T_COLORIZE                    16
#define T_LOGIC_MODE                  0
#define T_DRAW_MODE                   32
#define T_ARITH_MODE                  64
#define T_DITHER_MODE                 128
#define T_LOGIC_COPY                  (T_LOGIC_MODE+0)
#define T_LOGIC_OR                    (T_LOGIC_MODE+1)
#define T_LOGIC_XOR                   (T_LOGIC_MODE+2)
#define T_LOGIC_AND                   (T_LOGIC_MODE+3)
#define T_LOGIC_NOT_COPY              (T_LOGIC_MODE+4)
#define T_LOGIC_NOT_OR                (T_LOGIC_MODE+5)
#define T_LOGIC_NOT_XOR               (T_LOGIC_MODE+6)
#define T_LOGIC_NOT_AND               (T_LOGIC_MODE+7)
#define T_REPLACE                     (T_DRAW_MODE+0)
#define T_TRANSPARENT                 (T_DRAW_MODE+1)
#define T_HILITE                      (T_DRAW_MODE+2)
#define T_REVERS_TRANSPARENT          (T_DRAW_MODE+3)
#define T_BLEND                       (T_ARITH_MODE+0)
#define T_ADD                         (T_ARITH_MODE+1)
#define T_ADD_OVER                    (T_ARITH_MODE+2)
#define T_SUB                         (T_ARITH_MODE+3)
#define T_MAX                         (T_ARITH_MODE+5)
#define T_SUB_OVER                    (T_ARITH_MODE+6)
#define T_MIN                         (T_ARITH_MODE+7)
#define udef_v_opnprn                 v_opnprn

/* gemlib's old names, for a program that asks for them */
#ifdef __GEMLIB_OLDNAMES
#define NONE     0x0000
#define SUBMENU  0x0800
#define FLAG11   SUBMENU
#define FLAG12   0x1000
#define FLAG13   0x2000
#define FLAG14   0x4000
#define FLAG15   0x8000
#define WHITEBAK 0x0040
#define DRAW3D   0x0080
#define STATE08  0x0100
#define STATE09  0x0200
#define STATE10  0x0400
#define STATE11  0x0800
#define STATE12  0x1000
#define STATE13  0x2000
#define STATE14  0x4000
#define STATE15  0x8000
#define LOCATOR  1
#define VALUATOR 2
#define CHOICE   3
#define STRING   4
#endif

/* ---- types ---------------------------------------------------------------- */

typedef short VdiHdl;

#ifndef __PXY
#define __PXY
typedef struct point_coord {
    short p_x, p_y;
} PXY;
#endif
#define __GRECT                             /* <aes.h>'s GRECT */

/* a TEDINFO's te_color as bit fields: 15-12 the frame's pen, 11-8 the
 * text's, 7 opaque, 6-4 the pattern, 3-0 the fill's -- low bits first */
typedef struct objc_colorword {
    unsigned short fillc : 4;
    unsigned short pattern : 3;
    unsigned short opaque : 1;
    unsigned short textc : 4;
    unsigned short borderc : 4;
} OBJC_COLORWORD;

/* a resource file's header, the ST's (16-bit offsets) and Interface's
 * extended one (32-bit): their fields the file's sizes */
typedef struct rshdr {
    short rsh_vrsn;
    unsigned short rsh_object, rsh_tedinfo, rsh_iconblk, rsh_bitblk, rsh_frstr, rsh_string, rsh_imdata,
        rsh_frimg, rsh_trindex;
    short rsh_nobs, rsh_ntree, rsh_nted, rsh_nib, rsh_nbb, rsh_nstring, rsh_nimages;
    unsigned short rsh_rssize;
} RSHDR;

#ifndef __RSXHDR
#define __RSXHDR
typedef struct rsxhdr {
    unsigned short rsh_vrsn, rsh_extvrsn;
    uint32_t rsh_object, rsh_tedinfo, rsh_iconblk, rsh_bitblk, rsh_frstr, rsh_string, rsh_imdata, rsh_frimg,
        rsh_trindex;
    uint32_t rsh_nobs, rsh_ntree, rsh_nted, rsh_nib, rsh_nbb, rsh_nstring, rsh_nimages, rsh_rssize;
} RSXHDR;
typedef RSXHDR RSHDR2;
#define X_LONGRSC 0x494E
#endif

typedef struct {
    short m_out, m_x, m_y, m_w, m_h;
} MOBLK;

typedef struct mouse_event_type {
    short *x, *y, *b, *k;
} MOUSE_EVENT;

typedef struct {
    short emi_flags, emi_bclicks, emi_bmask, emi_bstate;
    short emi_m1leave;
    GRECT emi_m1;
    short emi_m2leave;
    GRECT emi_m2;
    short emi_tlow, emi_thigh;
} EVMULT_IN;

typedef struct {
    short emo_events;
    PXY emo_mouse;
    short emo_mbutton, emo_kmeta, emo_kreturn, emo_mclicks;
} EVMULT_OUT;

typedef struct {
    char *newcmd;
    long psetlimit, prenice;
    char *defdir;
    char *env;
    short uid, gid;
} SHELW;

typedef void __CDECL (*FSEL_CALLBACK)(short *msg);

/* Let 'em Fly's and FlyDials' keys for form_xdo */
typedef struct {
    char scan;
    char ascii;
    short scan_obj;
} SCANX;

typedef struct {
    SCANX *unsh, *shift, *ctrl, *alt;
    void *resvd;
} XDO_INF;

typedef struct rgb_1000 {
    short red, green, blue;
} RGB1000;

typedef struct _fslx_dialog XFSL_DIALOG;

/* gemlib's callbacks of one structure, for what no AES of GemX's calls:
 * a program's own fonts' drawing (fnts_add), xfrm_popup's start.  The
 * callbacks AES.SLB does call -- wdlg's HNDL_OBJ, lbox's SLCT_ITEM and
 * SET_ITEM -- are <aes.h>'s, their arguments one by one (D86). */
struct UTXT_FN_args {
    short x, y;
    short *clip_rect;
    long id, pt, ratio;
    char *string;
};
typedef void __CDECL (*UTXT_FN)(struct UTXT_FN_args);
struct POPUP_INIT_args {
    OBJECT *tree;
    short scrollpos, nlines;
    void *param;
};

/* NVDI's font information (vqt_xfntinfo) */
typedef struct {
    long size;
    short format, id, index;
    char font_name[50], family_name[50], style_name[50];
    char file_name1[200], file_name2[200], file_name3[200];
    short pt_cnt;
    short pt_sizes[64];
} XFNT_INFO;

/* MagiC's print dialog and NVDI's printers (D117): their types are
 * <vdi.h>'s (PRN_SETTINGS, DRV_INFO ...) and <aes.h>'s (PRN_DIALOG,
 * PDLG_SUB, its callbacks' arguments one by one) */

/* ---- global[]: what appl_init fills ------------------------------------- */

/* gemlib's aes_global[]: <aes.h>'s _GemParBlk_global by its own name (an
 * array, not a macro, so a structure's member of that name is left alone) */
extern short aes_global[AES_GLOBAL] __asm__("_GemParBlk_global");

/* gemlib's variables, as its appl_init sets them: <aes.h>'s gl_apid names
 * global[2] itself, gemlib's is a variable a program may declare again */
#undef gl_apid
extern short gl_apid;
extern short gl_ap_version;
#define appl_init() mt_appl_init(aes_global)

#define _AESversion     (_GemParBlk_global[0])
#define _AESnumapps     (_GemParBlk_global[1])
#define _AESapid        (_GemParBlk_global[2])
#define _AESappglobal   (*(long *)_gem_global_ptr(3))       /* ap_private: 64 bits here */
#define _AESrscfile     (*(OBJECT ***)_gem_global_ptr(7))
#define _AESrscmem      (*(void **)_gem_global_ptr(11))
#define _AESrsclen      (_GemParBlk_global[15])
#define _AESplanes      (_GemParBlk_global[16])

/* a place in global[] that holds a pointer (four words) */
static __inline__ void *_gem_global_ptr(int i)
{
    return (void *)&_GemParBlk_global[i];
}


/* ---- the AES: gemlib's calls beyond <aes.h>, each also as mt_ ----------- */

/* GRECTs for x, y, w, h */
short form_center_grect(OBJECT *tree, GRECT *r);
short form_dial_grect(short flag, const GRECT *little, const GRECT *big);
short graf_growbox_grect(const GRECT *in, const GRECT *out);
short graf_shrinkbox_grect(const GRECT *in, const GRECT *out);
short objc_change_grect(OBJECT *tree, short obj, short depth, const GRECT *clip, short newstate, short redraw);
short objc_draw_grect(OBJECT *tree, short start, short depth, const GRECT *clip);
short wind_calc_grect(short type, short kind, const GRECT *in, GRECT *out);
short wind_create_grect(short kind, const GRECT *r);
short wind_open_grect(short handle, const GRECT *r);
short wind_xcreate_grect(short kind, const GRECT *r, GRECT *ret);

/* wind_get and wind_set with one value, a pointer or a string */
short wind_get_int(short handle, short field, short *w1);
short wind_get_ptr(short handle, short field, void **v);
short wind_set_int(short handle, short field, short w1);
short wind_set_ptr(short handle, short field, void *v);
short wind_set_ptr_int(short handle, short field, void *v, short w);
short wind_xget_grect(short handle, short field, const GRECT *clip, GRECT *r);     /* XaAES's: 0 */
short wind_xset_grect(short handle, short field, const GRECT *s, GRECT *r);        /* XaAES's: 0 */
short wind_draw(short handle, short start);

/* events */
short evnt_multi_fast(const EVMULT_IN *in, short msg[], EVMULT_OUT *out);
short EVNT_multi(short evtypes, short nclicks, short bmask, short bstate, const MOBLK *m1, const MOBLK *m2,
                 unsigned long ms, EVNT *event);
short _appl_yield(void);

/* the rest: what GemX's AES does for each */
short appl_getinfo_str(short type, char *out1, char *out2, char *out3, char *out4);   /* none: 0 */
short form_xdial(short flag, short lx, short ly, short lw, short lh, short bx, short by, short bw, short bh,
                 void **flydial);                                                    /* form_dial */
short form_xdial_grect(short flag, const GRECT *little, const GRECT *big, void **flydial);
short form_xdo(OBJECT *tree, short start, short *lastcrsr, XDO_INF *tabs, void *flydial);   /* form_do */
short fsel_boxinput(char *path, char *file, short *button, const char *title, FSEL_CALLBACK cb);
short graf_mbox(short w, short h, short sx, short sy, short dx, short dy);          /* graf_movebox */
short graf_xhandle(short *wchar, short *hchar, short *wbox, short *hbox, short *device);
short menu_click(short click, short setit);
short menu_unregister(short ap_id);
short objc_xedit(OBJECT *tree, short obj, short key, short *idx, short kind, GRECT *r);   /* objc_edit */
short shel_help(short mode, const char *file, const char *key);                     /* no help viewer: 0 */


/* the mt_ forms of the calls above */
short mt_form_center_grect(OBJECT *tree, GRECT *r, short *global_aes);
short mt_form_dial_grect(short flag, const GRECT *little, const GRECT *big, short *global_aes);
short mt_graf_growbox_grect(const GRECT *in, const GRECT *out, short *global_aes);
short mt_graf_shrinkbox_grect(const GRECT *in, const GRECT *out, short *global_aes);
short mt_objc_change_grect(OBJECT *tree, short obj, short depth, const GRECT *clip, short newstate, short redraw,
                           short *global_aes);
short mt_objc_draw_grect(OBJECT *tree, short start, short depth, const GRECT *clip, short *global_aes);
short mt_wind_calc_grect(short type, short kind, const GRECT *in, GRECT *out, short *global_aes);
short mt_wind_create_grect(short kind, const GRECT *r, short *global_aes);
short mt_wind_open_grect(short handle, const GRECT *r, short *global_aes);
short mt_wind_xcreate_grect(short kind, const GRECT *r, GRECT *ret, short *global_aes);
short mt_wind_get_int(short handle, short field, short *w1, short *global_aes);
short mt_wind_get_ptr(short handle, short field, void **v, short *global_aes);
short mt_wind_set_int(short handle, short field, short w1, short *global_aes);
short mt_wind_set_ptr(short handle, short field, void *v, short *global_aes);
short mt_wind_set_ptr_int(short handle, short field, void *v, short w, short *global_aes);
short mt_wind_xget_grect(short handle, short field, const GRECT *clip, GRECT *r, short *global_aes);
short mt_wind_xset_grect(short handle, short field, const GRECT *s, GRECT *r, short *global_aes);
short mt_wind_draw(short handle, short start, short *global_aes);
short mt_evnt_multi_fast(const EVMULT_IN *in, short msg[], EVMULT_OUT *out, short *global_aes);
short mt_EVNT_multi(short evtypes, short nclicks, short bmask, short bstate, const MOBLK *m1, const MOBLK *m2,
                    unsigned long ms, EVNT *event, short *global_aes);
short mt_appl_getinfo_str(short type, char *out1, char *out2, char *out3, char *out4, short *global_aes);
short mt_form_xdial(short flag, short lx, short ly, short lw, short lh, short bx, short by, short bw, short bh,
                    void **flydial, short *global_aes);
short mt_form_xdial_grect(short flag, const GRECT *little, const GRECT *big, void **flydial, short *global_aes);
short mt_form_xdo(OBJECT *tree, short start, short *lastcrsr, XDO_INF *tabs, void *flydial, short *global_aes);
short mt_fsel_boxinput(char *path, char *file, short *button, const char *title, FSEL_CALLBACK cb,
                       short *global_aes);
short mt_graf_mbox(short w, short h, short sx, short sy, short dx, short dy, short *global_aes);
short mt_graf_xhandle(short *wchar, short *hchar, short *wbox, short *hbox, short *device, short *global_aes);
short mt_menu_click(short click, short setit, short *global_aes);
short mt_menu_unregister(short ap_id, short *global_aes);
short mt_objc_xedit(OBJECT *tree, short obj, short key, short *idx, short kind, GRECT *r, short *global_aes);
short mt_shel_help(short mode, const char *file, const char *key, short *global_aes);
PRN_DIALOG *mt_pdlg_create(short dialog_flags, short *global_aes);
short mt_pdlg_delete(PRN_DIALOG *prn_dialog, short *global_aes);
short mt_pdlg_open(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags,
                   short x, short y, short *global_aes);
short mt_pdlg_close(PRN_DIALOG *prn_dialog, short *x, short *y, short *global_aes);
long mt_pdlg_get_setsize(short *global_aes);
short mt_pdlg_add_printers(PRN_DIALOG *prn_dialog, DRV_INFO *drv_info, short *global_aes);
short mt_pdlg_remove_printers(PRN_DIALOG *prn_dialog, short *global_aes);
short mt_pdlg_update(PRN_DIALOG *prn_dialog, const char *document_name, short *global_aes);
short mt_pdlg_add_sub_dialogs(PRN_DIALOG *prn_dialog, PDLG_SUB *sub_dialogs, short *global_aes);
short mt_pdlg_remove_sub_dialogs(PRN_DIALOG *prn_dialog, short *global_aes);
PRN_SETTINGS *mt_pdlg_new_settings(PRN_DIALOG *prn_dialog, short *global_aes);
short mt_pdlg_free_settings(PRN_SETTINGS *settings, short *global_aes);
short mt_pdlg_dflt_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, short *global_aes);
short mt_pdlg_validate_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, short *global_aes);
short mt_pdlg_use_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, short *global_aes);
short mt_pdlg_save_default_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, short *global_aes);
short mt_pdlg_evnt(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, EVNT *events, short *button,
                   short *global_aes);
short mt_pdlg_do(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags,
                 short *global_aes);

/* gemlib's other names for <aes.h>'s calls */
#define appl_xgetinfo(t, a, b, c, d)        appl_getinfo(t, a, b, c, d)
#define mt_appl_xgetinfo(t, a, b, c, d, g)  mt_appl_getinfo(t, a, b, c, d, g)
#define graf_rubbox(x, y, w, h, ow, oh)     graf_rubberbox(x, y, w, h, ow, oh)
#define graf_rubbbox(x, y, w, h, ow, oh)    graf_rubberbox(x, y, w, h, ow, oh)
#define lbox_get_avis(b)                    lbox_get_visible(b)

/* rectangles */
void rc_copy(const GRECT *src, GRECT *dst);
short rc_equal(const GRECT *a, const GRECT *b);
short rc_intersect(const GRECT *src, GRECT *dst);
GRECT *array_to_grect(const short *array, GRECT *area);
short *grect_to_array(const GRECT *area, short *array);
#define rc_array_to_grect(a, r) array_to_grect(a, r)
#define rc_grect_to_array(r, a) grect_to_array(r, a)

/* ---- the VDI: gemlib's calls beyond <vdi.h> ------------------------------ */

void vs_clip_off(short handle);
void vs_clip_pxy(short handle, PXY pxy[]);

/* GDOS: GemX's VDI has the fonts at any size (vst_point): FONTGDOS's */
short vq_gdos(void);
long vq_vgdos(void);

void v_gtextn(short handle, short x, short y, const char *str, short num);
void v_ftext(short handle, short x, short y, const char *str);                      /* v_gtext */
void v_ftext_offset(short handle, short x, short y, const char *str, const short *offset);
short vst_arbpt(short handle, short point, short *wchar, short *hchar, short *wcell, short *hcell);
long vst_arbpt32(short handle, long point, short *wchar, short *hchar, short *wcell, short *hcell);
short vst_setsize(short handle, short width, short *wchar, short *hchar, short *wcell, short *hcell);
long vst_setsize32(short handle, long width, short *wchar, short *hchar, short *wcell, short *hcell);
void vqt_extentn(short handle, const char *str, short num, short extent[]);
void vqt_f_extent(short handle, const char *str, short extent[]);                     /* vqt_extent */
void vqt_real_extent(short handle, short x, short y, const char *str, short extent[]);
short vqt_ext_name(short handle, short index, char *name, short *font_format, short *flags);
short vqt_xfntinfo(short handle, short flags, short id, short index, XFNT_INFO *info);
short vqt_name_and_id(short handle, short font_format, char *font_name, char *ret_name);
void vqt_fontheader(short handle, char *buffer, char *pathname);                     /* none: zeros */
void vqt_devinfo(short handle, short device, short *dev_busy, char *file_name, char *device_name);
void vq_scrninfo(short handle, short *work_out);


/* the VDI's text as gemlib's 16-bit words */
short vdi_str2array(const char *src, short *des);
short vdi_str2array_n(const char *src, short *des, int nmax);
short vdi_array2str(const short *src, char *des, short len);
short vdi_wstrlen(const short *wstr);

/* gemlib's argument types where <vdi.h>'s differ (a form as words) */
#define vsc_form(h, f) vsc_form(h, (MFORM *)(f))

/* ---- the AES: gemlib's mt_ forms of <aes.h>'s calls ---------------------- */

short mt_appl_bvset(short a0, short a1, short *global_aes);
short mt_appl_control(short a0, short a1, void *a2, short *global_aes);
short mt_appl_exit(short *global_aes);
short mt_appl_find(const char *a0, short *global_aes);
short mt_appl_getinfo(short a0, short *a1, short *a2, short *a3, short *a4, short *global_aes);
short mt_appl_init(short *global_aes);
short mt_appl_read(short a0, short a1, void *a2, short *global_aes);
short mt_appl_search(short a0, char *a1, short *a2, short *a3, short *global_aes);
short mt_appl_tplay(void *a0, short a1, short a2, short *global_aes);
short mt_appl_trecord(void *a0, short a1, short *global_aes);
short mt_appl_write(short a0, short a1, void *a2, short *global_aes);
short mt_appl_yield(short *global_aes);
void mt_edit_close(OBJECT *a0, short a1, short *global_aes);
XEDITINFO * mt_edit_create(short *global_aes);
short mt_edit_cursor(OBJECT *a0, short a1, short a2, short a3, short *global_aes);
void mt_edit_delete(XEDITINFO *a0, short *global_aes);
short mt_edit_evnt(OBJECT *a0, short a1, short a2, EVNT *a3, long *a4, short *global_aes);
short mt_edit_get_buf(OBJECT *a0, short a1, char **a2, long *a3, long *a4, short *global_aes);
short mt_edit_get_colour(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes);
short mt_edit_get_cursor(OBJECT *a0, short a1, char **a2, short *global_aes);
short mt_edit_get_dirty(OBJECT *a0, short a1, short *global_aes);
short mt_edit_get_font(OBJECT *a0, short a1, short *a2, short *a3, short *a4, short *a5, short *global_aes);
short mt_edit_get_format(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes);
void mt_edit_get_scrollinfo(OBJECT *a0, short a1, long *a2, long *a3, short *a4, short *a5, short *a6, short *a7, short *a8, short *global_aes);
void mt_edit_get_sel(OBJECT *a0, short a1, char **a2, char **a3, short *global_aes);
short mt_edit_open(OBJECT *a0, short a1, short *global_aes);
void mt_edit_set_buf(OBJECT *a0, short a1, char *a2, long a3, short *global_aes);
void mt_edit_set_colour(OBJECT *a0, short a1, short a2, short a3, short *global_aes);
void mt_edit_set_cursor(OBJECT *a0, short a1, char *a2, short *global_aes);
void mt_edit_set_dirty(OBJECT *a0, short a1, short a2, short *global_aes);
void mt_edit_set_font(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short *global_aes);
void mt_edit_set_format(OBJECT *a0, short a1, short a2, short a3, short *global_aes);
short mt_evnt_button(short a0, short a1, short a2, short *a3, short *a4, short *a5, short *a6, short *global_aes);
short mt_evnt_dclick(short a0, short a1, short *global_aes);
short mt_evnt_keybd(short *global_aes);
short mt_evnt_mesag(short *a0, short *global_aes);
short mt_evnt_mouse(short a0, short a1, short a2, short a3, short a4, short *a5, short *a6, short *a7, short *a8, short *global_aes);
short mt_evnt_multi(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short a9, short a10, short a11, short a12, short a13, short *a14, unsigned long a15, short *a16, short *a17, short *a18, short *a19, short *a20, short *a21, short *global_aes);
short mt_evnt_timer(unsigned long a0, short *global_aes);
short mt_fnts_add(FNT_DIALOG *a0, FNTS_ITEM *a1, short *global_aes);
short mt_fnts_close(FNT_DIALOG *a0, short *a1, short *a2, short *global_aes);
FNT_DIALOG * mt_fnts_create(short a0, short a1, short a2, short a3, const char *a4, const char *a5, short *global_aes);
short mt_fnts_delete(FNT_DIALOG *a0, short a1, short *global_aes);
short mt_fnts_do(FNT_DIALOG *a0, short a1, long a2, long a3, long a4, short *a5, long *a6, long *a7, long *a8, short *global_aes);
short mt_fnts_evnt(FNT_DIALOG *a0, EVNT *a1, short *a2, short *a3, long *a4, long *a5, long *a6, short *global_aes);
short mt_fnts_get_info(FNT_DIALOG *a0, long a1, short *a2, short *a3, short *global_aes);
short mt_fnts_get_name(FNT_DIALOG *a0, long a1, char *a2, char *a3, char *a4, short *global_aes);
short mt_fnts_get_no_styles(FNT_DIALOG *a0, long a1, short *global_aes);
long mt_fnts_get_style(FNT_DIALOG *a0, long a1, short a2, short *global_aes);
short mt_fnts_open(FNT_DIALOG *a0, short a1, short a2, short a3, long a4, long a5, long a6, short *global_aes);
void mt_fnts_remove(FNT_DIALOG *a0, short *global_aes);
short mt_fnts_update(FNT_DIALOG *a0, short a1, long a2, long a3, long a4, short *global_aes);
short mt_form_alert(short a0, const char *a1, short *global_aes);
short mt_form_button(OBJECT *a0, short a1, short a2, short *a3, short *global_aes);
short mt_form_center(OBJECT *a0, short *a1, short *a2, short *a3, short *a4, short *global_aes);
short mt_form_dial(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short *global_aes);
short mt_form_do(OBJECT *a0, short a1, short *global_aes);
short mt_form_error(short a0, short *global_aes);
short mt_form_keybd(OBJECT *a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes);
short mt_form_popup(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_form_wbutton(OBJECT *a0, short a1, short a2, short *a3, short a4, short *global_aes);
short mt_form_wkeybd(OBJECT *a0, short a1, short a2, short a3, short *a4, short *a5, short a6, short *global_aes);
short mt_form_xerr(long a0, const char *a1, short *global_aes);
short mt_fsel_exinput(char *a0, char *a1, short *a2, const char *a3, short *global_aes);
short mt_fsel_input(char *a0, char *a1, short *a2, short *global_aes);
short mt_fslx_close(XFSL_DIALOG *a0, short *global_aes);
XFSL_DIALOG * mt_fslx_do(const char *a0, char *a1, short a2, char *a3, short a4, const char *a5, XFSL_FILTER a6, char *a7, short *a8, short a9, short *a10, short *a11, char **a12, short *global_aes);
short mt_fslx_evnt(XFSL_DIALOG *a0, EVNT *a1, char *a2, char *a3, short *a4, short *a5, short *a6, char **a7, short *global_aes);
short mt_fslx_getnxtfile(XFSL_DIALOG *a0, char *a1, short *global_aes);
XFSL_DIALOG * mt_fslx_open(const char *a0, short a1, short a2, short *a3, char *a4, short a5, char *a6, short a7, const char *a8, XFSL_FILTER a9, char *a10, short a11, short a12, short *global_aes);
short mt_fslx_set_flags(short a0, short *a1, short *global_aes);
short mt_graf_dragbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *a8, short *a9, short *global_aes);
short mt_graf_growbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *global_aes);
short mt_graf_handle(short *a0, short *a1, short *a2, short *a3, short *global_aes);
short mt_graf_mkstate(short *a0, short *a1, short *a2, short *a3, short *global_aes);
short mt_graf_mouse(short a0, const MFORM *a1, short *global_aes);
short mt_graf_rubberbox(short a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes);
short mt_graf_shrinkbox(short a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short *global_aes);
short mt_graf_slidebox(OBJECT *a0, short a1, short a2, short a3, short *global_aes);
short mt_graf_watchbox(OBJECT *a0, short a1, short a2, short a3, short *global_aes);
short mt_graf_wwatchbox(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes);
void mt_lbox_ascroll_to(LIST_BOX *a0, short a1, GRECT *a2, GRECT *a3, short *global_aes);
void mt_lbox_bscroll_to(LIST_BOX *a0, short a1, GRECT *a2, GRECT *a3, short *global_aes);
short mt_lbox_cnt_items(LIST_BOX *a0, short *global_aes);
LIST_BOX * mt_lbox_create(OBJECT *a0, SLCT_ITEM a1, SET_ITEM a2, LBOX_ITEM *a3, short a4, short a5, const short *a6, const short *a7, short a8, short a9, void *a10, DIALOG *a11, short a12, short a13, short a14, short a15, short *global_aes);
short mt_lbox_delete(LIST_BOX *a0, short *global_aes);
short mt_lbox_do(LIST_BOX *a0, short a1, short *global_aes);
void mt_lbox_free_items(LIST_BOX *a0, short *global_aes);
void mt_lbox_free_list(LBOX_ITEM *a0, short *global_aes);
short mt_lbox_get_afirst(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_bentries(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_bfirst(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_bvis(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_idx(LBOX_ITEM *a0, LBOX_ITEM *a1, short *global_aes);
LBOX_ITEM * mt_lbox_get_item(LIST_BOX *a0, short a1, short *global_aes);
LBOX_ITEM * mt_lbox_get_items(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_slct_idx(LIST_BOX *a0, short *global_aes);
LBOX_ITEM * mt_lbox_get_slct_item(LIST_BOX *a0, short *global_aes);
OBJECT * mt_lbox_get_tree(LIST_BOX *a0, short *global_aes);
void * mt_lbox_get_udata(LIST_BOX *a0, short *global_aes);
short mt_lbox_get_visible(LIST_BOX *a0, short *global_aes);
void mt_lbox_set_asldr(LIST_BOX *a0, short a1, GRECT *a2, short *global_aes);
void mt_lbox_set_bentries(LIST_BOX *a0, short a1, short *global_aes);
void mt_lbox_set_bsldr(LIST_BOX *a0, short a1, GRECT *a2, short *global_aes);
void mt_lbox_set_items(LIST_BOX *a0, LBOX_ITEM *a1, short *global_aes);
void mt_lbox_update(LIST_BOX *a0, GRECT *a1, short *global_aes);
short mt_menu_attach(short a0, OBJECT *a1, short a2, MENU *a3, short *global_aes);
short mt_menu_bar(OBJECT *a0, short a1, short *global_aes);
short mt_menu_icheck(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_menu_ienable(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_menu_istart(short a0, OBJECT *a1, short a2, short a3, short *global_aes);
short mt_menu_popup(MENU *a0, short a1, short a2, MENU *a3, short *global_aes);
short mt_menu_register(short a0, const char *a1, short *global_aes);
short mt_menu_settings(short a0, MN_SET *a1, short *global_aes);
short mt_menu_text(OBJECT *a0, short a1, const char *a2, short *global_aes);
short mt_menu_tnormal(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_objc_add(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_objc_change(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short a6, short a7, short a8, short *global_aes);
short mt_objc_delete(OBJECT *a0, short a1, short *global_aes);
short mt_objc_draw(OBJECT *a0, short a1, short a2, short a3, short a4, short a5, short a6, short *global_aes);
short mt_objc_edit(OBJECT *a0, short a1, short a2, short *a3, short a4, short *global_aes);
short mt_objc_find(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes);
short mt_objc_offset(OBJECT *a0, short a1, short *a2, short *a3, short *global_aes);
short mt_objc_order(OBJECT *a0, short a1, short a2, short *global_aes);
short mt_objc_sysvar(short a0, short a1, short a2, short a3, short *a4, short *a5, short *global_aes);
void mt_objc_wchange(OBJECT *a0, short a1, short a2, GRECT *a3, short a4, short *global_aes);
void mt_objc_wdraw(OBJECT *a0, short a1, short a2, GRECT *a3, short a4, short *global_aes);
short mt_objc_wedit(OBJECT *a0, short a1, short a2, short *a3, short a4, short a5, short *global_aes);
short mt_objc_xfind(OBJECT *a0, short a1, short a2, short a3, short a4, short *global_aes);
short mt_rsrc_free(short *global_aes);
short mt_rsrc_gaddr(short a0, short a1, void *a2, short *global_aes);
short mt_rsrc_load(const char *a0, short *global_aes);
short mt_rsrc_obfix(OBJECT *a0, short a1, short *global_aes);
short mt_rsrc_rcfix(void *a0, short *global_aes);
short mt_rsrc_saddr(short a0, short a1, void *a2, short *global_aes);
short mt_scrp_clear(short *global_aes);
short mt_scrp_read(char *a0, short *global_aes);
short mt_scrp_write(const char *a0, short *global_aes);
short mt_shel_envrn(char **a0, const char *a1, short *global_aes);
short mt_shel_find(char *a0, short *global_aes);
short mt_shel_get(char *a0, short a1, short *global_aes);
short mt_shel_put(const char *a0, short a1, short *global_aes);
void mt_shel_rdef(char *a0, char *a1, short *global_aes);
short mt_shel_read(char *a0, char *a1, short *global_aes);
void mt_shel_wdef(const char *a0, const char *a1, short *global_aes);
short mt_shel_write(short a0, short a1, short a2, const void *a3, const char *a4, short *global_aes);
short mt_wdlg_close(DIALOG *a0, short *a1, short *a2, short *global_aes);
DIALOG * mt_wdlg_create(HNDL_OBJ a0, OBJECT *a1, void *a2, short a3, void *a4, short a5, short *global_aes);
short mt_wdlg_delete(DIALOG *a0, short *global_aes);
short mt_wdlg_evnt(DIALOG *a0, EVNT *a1, short *global_aes);
short mt_wdlg_get_edit(DIALOG *a0, short *a1, short *global_aes);
short mt_wdlg_get_handle(DIALOG *a0, short *global_aes);
short mt_wdlg_get_tree(DIALOG *a0, OBJECT **a1, GRECT *a2, short *global_aes);
void * mt_wdlg_get_udata(DIALOG *a0, short *global_aes);
short mt_wdlg_open(DIALOG *a0, const char *a1, short a2, short a3, short a4, short a5, void *a6, short *global_aes);
void mt_wdlg_redraw(DIALOG *a0, GRECT *a1, short a2, short a3, short *global_aes);
short mt_wdlg_set_edit(DIALOG *a0, short a1, short *global_aes);
short mt_wdlg_set_iconify(DIALOG *a0, GRECT *a1, const char *a2, OBJECT *a3, short a4, short *global_aes);
short mt_wdlg_set_size(DIALOG *a0, GRECT *a1, short *global_aes);
short mt_wdlg_set_tree(DIALOG *a0, OBJECT *a1, short *global_aes);
short mt_wdlg_set_uniconify(DIALOG *a0, GRECT *a1, const char *a2, OBJECT *a3, short *global_aes);
short mt_wind_calc(short a0, short a1, short a2, short a3, short a4, short a5, short *a6, short *a7, short *a8, short *a9, short *global_aes);
short mt_wind_close(short a0, short *global_aes);
short mt_wind_create(short a0, short a1, short a2, short a3, short a4, short *global_aes);
short mt_wind_delete(short a0, short *global_aes);
short mt_wind_find(short a0, short a1, short *global_aes);
short mt_wind_get(short a0, short a1, short *a2, short *a3, short *a4, short *a5, short *global_aes);
short mt_wind_get_grect(short a0, short a1, GRECT *a2, short *global_aes);
short mt_wind_new(short *global_aes);
short mt_wind_open(short a0, short a1, short a2, short a3, short a4, short *global_aes);
short mt_wind_set(short a0, short a1, short a2, short a3, short a4, short a5, short *global_aes);
short mt_wind_set_grect(short a0, short a1, const GRECT *a2, short *global_aes);
short mt_wind_set_str(short a0, short a1, const char *a2, short *global_aes);
short mt_wind_update(short a0, short *global_aes);

/* <aes.h>'s names as gemlib's are: each its mt_ call with aes_global, so a
 * program's call goes through GEMLIB.SLB -- which takes NULL for an output
 * a program does not want, as gemlib's do (not inside GEMLIB.SLB itself) */
#ifndef __GEMLIB_SLB
#define appl_bvset(a0, a1) mt_appl_bvset(a0, a1, aes_global)
#define appl_control(a0, a1, a2) mt_appl_control(a0, a1, a2, aes_global)
#define appl_exit() mt_appl_exit(aes_global)
#define appl_find(a0) mt_appl_find(a0, aes_global)
#define appl_getinfo(a0, a1, a2, a3, a4) mt_appl_getinfo(a0, a1, a2, a3, a4, aes_global)
#define appl_read(a0, a1, a2) mt_appl_read(a0, a1, a2, aes_global)
#define appl_search(a0, a1, a2, a3) mt_appl_search(a0, a1, a2, a3, aes_global)
#define appl_tplay(a0, a1, a2) mt_appl_tplay(a0, a1, a2, aes_global)
#define appl_trecord(a0, a1) mt_appl_trecord(a0, a1, aes_global)
#define appl_write(a0, a1, a2) mt_appl_write(a0, a1, a2, aes_global)
#define appl_yield() mt_appl_yield(aes_global)
#define edit_close(a0, a1) mt_edit_close(a0, a1, aes_global)
#define edit_create() mt_edit_create(aes_global)
#define edit_cursor(a0, a1, a2, a3) mt_edit_cursor(a0, a1, a2, a3, aes_global)
#define edit_delete(a0) mt_edit_delete(a0, aes_global)
#define edit_evnt(a0, a1, a2, a3, a4) mt_edit_evnt(a0, a1, a2, a3, a4, aes_global)
#define edit_get_buf(a0, a1, a2, a3, a4) mt_edit_get_buf(a0, a1, a2, a3, a4, aes_global)
#define edit_get_colour(a0, a1, a2, a3) mt_edit_get_colour(a0, a1, a2, a3, aes_global)
#define edit_get_cursor(a0, a1, a2) mt_edit_get_cursor(a0, a1, a2, aes_global)
#define edit_get_dirty(a0, a1) mt_edit_get_dirty(a0, a1, aes_global)
#define edit_get_font(a0, a1, a2, a3, a4, a5) mt_edit_get_font(a0, a1, a2, a3, a4, a5, aes_global)
#define edit_get_format(a0, a1, a2, a3) mt_edit_get_format(a0, a1, a2, a3, aes_global)
#define edit_get_scrollinfo(a0, a1, a2, a3, a4, a5, a6, a7, a8) mt_edit_get_scrollinfo(a0, a1, a2, a3, a4, a5, a6, a7, a8, aes_global)
#define edit_get_sel(a0, a1, a2, a3) mt_edit_get_sel(a0, a1, a2, a3, aes_global)
#define edit_open(a0, a1) mt_edit_open(a0, a1, aes_global)
#define edit_set_buf(a0, a1, a2, a3) mt_edit_set_buf(a0, a1, a2, a3, aes_global)
#define edit_set_colour(a0, a1, a2, a3) mt_edit_set_colour(a0, a1, a2, a3, aes_global)
#define edit_set_cursor(a0, a1, a2) mt_edit_set_cursor(a0, a1, a2, aes_global)
#define edit_set_dirty(a0, a1, a2) mt_edit_set_dirty(a0, a1, a2, aes_global)
#define edit_set_font(a0, a1, a2, a3, a4, a5) mt_edit_set_font(a0, a1, a2, a3, a4, a5, aes_global)
#define edit_set_format(a0, a1, a2, a3) mt_edit_set_format(a0, a1, a2, a3, aes_global)
#define evnt_button(a0, a1, a2, a3, a4, a5, a6) mt_evnt_button(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define evnt_dclick(a0, a1) mt_evnt_dclick(a0, a1, aes_global)
#define evnt_keybd() mt_evnt_keybd(aes_global)
#define evnt_mesag(a0) mt_evnt_mesag(a0, aes_global)
#define evnt_mouse(a0, a1, a2, a3, a4, a5, a6, a7, a8) mt_evnt_mouse(a0, a1, a2, a3, a4, a5, a6, a7, a8, aes_global)
#define evnt_multi(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19, a20, a21) mt_evnt_multi(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19, a20, a21, aes_global)
#define evnt_timer(a0) mt_evnt_timer(a0, aes_global)
#define fnts_add(a0, a1) mt_fnts_add(a0, a1, aes_global)
#define fnts_close(a0, a1, a2) mt_fnts_close(a0, a1, a2, aes_global)
#define fnts_create(a0, a1, a2, a3, a4, a5) mt_fnts_create(a0, a1, a2, a3, a4, a5, aes_global)
#define fnts_delete(a0, a1) mt_fnts_delete(a0, a1, aes_global)
#define fnts_do(a0, a1, a2, a3, a4, a5, a6, a7, a8) mt_fnts_do(a0, a1, a2, a3, a4, a5, a6, a7, a8, aes_global)
#define fnts_evnt(a0, a1, a2, a3, a4, a5, a6) mt_fnts_evnt(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define fnts_get_info(a0, a1, a2, a3) mt_fnts_get_info(a0, a1, a2, a3, aes_global)
#define fnts_get_name(a0, a1, a2, a3, a4) mt_fnts_get_name(a0, a1, a2, a3, a4, aes_global)
#define fnts_get_no_styles(a0, a1) mt_fnts_get_no_styles(a0, a1, aes_global)
#define fnts_get_style(a0, a1, a2) mt_fnts_get_style(a0, a1, a2, aes_global)
#define fnts_open(a0, a1, a2, a3, a4, a5, a6) mt_fnts_open(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define fnts_remove(a0) mt_fnts_remove(a0, aes_global)
#define fnts_update(a0, a1, a2, a3, a4) mt_fnts_update(a0, a1, a2, a3, a4, aes_global)
#define form_alert(a0, a1) mt_form_alert(a0, a1, aes_global)
#define form_button(a0, a1, a2, a3) mt_form_button(a0, a1, a2, a3, aes_global)
#define form_center(a0, a1, a2, a3, a4) mt_form_center(a0, a1, a2, a3, a4, aes_global)
#define form_dial(a0, a1, a2, a3, a4, a5, a6, a7, a8) mt_form_dial(a0, a1, a2, a3, a4, a5, a6, a7, a8, aes_global)
#define form_do(a0, a1) mt_form_do(a0, a1, aes_global)
#define form_error(a0) mt_form_error(a0, aes_global)
#define form_keybd(a0, a1, a2, a3, a4, a5) mt_form_keybd(a0, a1, a2, a3, a4, a5, aes_global)
#define form_popup(a0, a1, a2) mt_form_popup(a0, a1, a2, aes_global)
#define form_wbutton(a0, a1, a2, a3, a4) mt_form_wbutton(a0, a1, a2, a3, a4, aes_global)
#define form_wkeybd(a0, a1, a2, a3, a4, a5, a6) mt_form_wkeybd(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define form_xerr(a0, a1) mt_form_xerr(a0, a1, aes_global)
#define fsel_exinput(a0, a1, a2, a3) mt_fsel_exinput(a0, a1, a2, a3, aes_global)
#define fsel_input(a0, a1, a2) mt_fsel_input(a0, a1, a2, aes_global)
#define fslx_close(a0) mt_fslx_close(a0, aes_global)
#define fslx_do(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12) mt_fslx_do(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, aes_global)
#define fslx_evnt(a0, a1, a2, a3, a4, a5, a6, a7) mt_fslx_evnt(a0, a1, a2, a3, a4, a5, a6, a7, aes_global)
#define fslx_getnxtfile(a0, a1) mt_fslx_getnxtfile(a0, a1, aes_global)
#define fslx_open(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12) mt_fslx_open(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, aes_global)
#define fslx_set_flags(a0, a1) mt_fslx_set_flags(a0, a1, aes_global)
#define graf_dragbox(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9) mt_graf_dragbox(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, aes_global)
#define graf_growbox(a0, a1, a2, a3, a4, a5, a6, a7) mt_graf_growbox(a0, a1, a2, a3, a4, a5, a6, a7, aes_global)
#define graf_handle(a0, a1, a2, a3) mt_graf_handle(a0, a1, a2, a3, aes_global)
#define graf_mkstate(a0, a1, a2, a3) mt_graf_mkstate(a0, a1, a2, a3, aes_global)
#define graf_mouse(a0, a1) mt_graf_mouse(a0, a1, aes_global)
#define graf_rubberbox(a0, a1, a2, a3, a4, a5) mt_graf_rubberbox(a0, a1, a2, a3, a4, a5, aes_global)
#define graf_shrinkbox(a0, a1, a2, a3, a4, a5, a6, a7) mt_graf_shrinkbox(a0, a1, a2, a3, a4, a5, a6, a7, aes_global)
#define graf_slidebox(a0, a1, a2, a3) mt_graf_slidebox(a0, a1, a2, a3, aes_global)
#define graf_watchbox(a0, a1, a2, a3) mt_graf_watchbox(a0, a1, a2, a3, aes_global)
#define graf_wwatchbox(a0, a1, a2, a3, a4) mt_graf_wwatchbox(a0, a1, a2, a3, a4, aes_global)
#define lbox_ascroll_to(a0, a1, a2, a3) mt_lbox_ascroll_to(a0, a1, a2, a3, aes_global)
#define lbox_bscroll_to(a0, a1, a2, a3) mt_lbox_bscroll_to(a0, a1, a2, a3, aes_global)
#define lbox_cnt_items(a0) mt_lbox_cnt_items(a0, aes_global)
#define lbox_create(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15) mt_lbox_create(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, aes_global)
#define lbox_delete(a0) mt_lbox_delete(a0, aes_global)
#define lbox_do(a0, a1) mt_lbox_do(a0, a1, aes_global)
#define lbox_free_items(a0) mt_lbox_free_items(a0, aes_global)
#define lbox_free_list(a0) mt_lbox_free_list(a0, aes_global)
#define lbox_get_afirst(a0) mt_lbox_get_afirst(a0, aes_global)
#define lbox_get_bentries(a0) mt_lbox_get_bentries(a0, aes_global)
#define lbox_get_bfirst(a0) mt_lbox_get_bfirst(a0, aes_global)
#define lbox_get_bvis(a0) mt_lbox_get_bvis(a0, aes_global)
#define lbox_get_idx(a0, a1) mt_lbox_get_idx(a0, a1, aes_global)
#define lbox_get_item(a0, a1) mt_lbox_get_item(a0, a1, aes_global)
#define lbox_get_items(a0) mt_lbox_get_items(a0, aes_global)
#define lbox_get_slct_idx(a0) mt_lbox_get_slct_idx(a0, aes_global)
#define lbox_get_slct_item(a0) mt_lbox_get_slct_item(a0, aes_global)
#define lbox_get_tree(a0) mt_lbox_get_tree(a0, aes_global)
#define lbox_get_udata(a0) mt_lbox_get_udata(a0, aes_global)
#define lbox_get_visible(a0) mt_lbox_get_visible(a0, aes_global)
#define lbox_set_asldr(a0, a1, a2) mt_lbox_set_asldr(a0, a1, a2, aes_global)
#define lbox_set_bentries(a0, a1) mt_lbox_set_bentries(a0, a1, aes_global)
#define lbox_set_bsldr(a0, a1, a2) mt_lbox_set_bsldr(a0, a1, a2, aes_global)
#define lbox_set_items(a0, a1) mt_lbox_set_items(a0, a1, aes_global)
#define lbox_update(a0, a1) mt_lbox_update(a0, a1, aes_global)
#define menu_attach(a0, a1, a2, a3) mt_menu_attach(a0, a1, a2, a3, aes_global)
#define menu_bar(a0, a1) mt_menu_bar(a0, a1, aes_global)
#define menu_icheck(a0, a1, a2) mt_menu_icheck(a0, a1, a2, aes_global)
#define menu_ienable(a0, a1, a2) mt_menu_ienable(a0, a1, a2, aes_global)
#define menu_istart(a0, a1, a2, a3) mt_menu_istart(a0, a1, a2, a3, aes_global)
#define menu_popup(a0, a1, a2, a3) mt_menu_popup(a0, a1, a2, a3, aes_global)
#define menu_register(a0, a1) mt_menu_register(a0, a1, aes_global)
#define menu_settings(a0, a1) mt_menu_settings(a0, a1, aes_global)
#define menu_text(a0, a1, a2) mt_menu_text(a0, a1, a2, aes_global)
#define menu_tnormal(a0, a1, a2) mt_menu_tnormal(a0, a1, a2, aes_global)
#define objc_add(a0, a1, a2) mt_objc_add(a0, a1, a2, aes_global)
#define objc_change(a0, a1, a2, a3, a4, a5, a6, a7, a8) mt_objc_change(a0, a1, a2, a3, a4, a5, a6, a7, a8, aes_global)
#define objc_delete(a0, a1) mt_objc_delete(a0, a1, aes_global)
#define objc_draw(a0, a1, a2, a3, a4, a5, a6) mt_objc_draw(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define objc_edit(a0, a1, a2, a3, a4) mt_objc_edit(a0, a1, a2, a3, a4, aes_global)
#define objc_find(a0, a1, a2, a3, a4) mt_objc_find(a0, a1, a2, a3, a4, aes_global)
#define objc_offset(a0, a1, a2, a3) mt_objc_offset(a0, a1, a2, a3, aes_global)
#define objc_order(a0, a1, a2) mt_objc_order(a0, a1, a2, aes_global)
#define objc_sysvar(a0, a1, a2, a3, a4, a5) mt_objc_sysvar(a0, a1, a2, a3, a4, a5, aes_global)
#define objc_wchange(a0, a1, a2, a3, a4) mt_objc_wchange(a0, a1, a2, a3, a4, aes_global)
#define objc_wdraw(a0, a1, a2, a3, a4) mt_objc_wdraw(a0, a1, a2, a3, a4, aes_global)
#define objc_wedit(a0, a1, a2, a3, a4, a5) mt_objc_wedit(a0, a1, a2, a3, a4, a5, aes_global)
#define objc_xfind(a0, a1, a2, a3, a4) mt_objc_xfind(a0, a1, a2, a3, a4, aes_global)
#define rsrc_free() mt_rsrc_free(aes_global)
#define rsrc_gaddr(a0, a1, a2) mt_rsrc_gaddr(a0, a1, a2, aes_global)
#define rsrc_load(a0) mt_rsrc_load(a0, aes_global)
#define rsrc_obfix(a0, a1) mt_rsrc_obfix(a0, a1, aes_global)
#define rsrc_rcfix(a0) mt_rsrc_rcfix(a0, aes_global)
#define rsrc_saddr(a0, a1, a2) mt_rsrc_saddr(a0, a1, a2, aes_global)
#define scrp_clear() mt_scrp_clear(aes_global)
#define scrp_read(a0) mt_scrp_read(a0, aes_global)
#define scrp_write(a0) mt_scrp_write(a0, aes_global)
#define shel_envrn(a0, a1) mt_shel_envrn(a0, a1, aes_global)
#define shel_find(a0) mt_shel_find(a0, aes_global)
#define shel_get(a0, a1) mt_shel_get(a0, a1, aes_global)
#define shel_put(a0, a1) mt_shel_put(a0, a1, aes_global)
#define shel_rdef(a0, a1) mt_shel_rdef(a0, a1, aes_global)
#define shel_read(a0, a1) mt_shel_read(a0, a1, aes_global)
#define shel_wdef(a0, a1) mt_shel_wdef(a0, a1, aes_global)
#define shel_write(a0, a1, a2, a3, a4) mt_shel_write(a0, a1, a2, a3, a4, aes_global)
#define wdlg_close(a0, a1, a2) mt_wdlg_close(a0, a1, a2, aes_global)
#define wdlg_create(a0, a1, a2, a3, a4, a5) mt_wdlg_create(a0, a1, a2, a3, a4, a5, aes_global)
#define wdlg_delete(a0) mt_wdlg_delete(a0, aes_global)
#define wdlg_evnt(a0, a1) mt_wdlg_evnt(a0, a1, aes_global)
#define wdlg_get_edit(a0, a1) mt_wdlg_get_edit(a0, a1, aes_global)
#define wdlg_get_handle(a0) mt_wdlg_get_handle(a0, aes_global)
#define wdlg_get_tree(a0, a1, a2) mt_wdlg_get_tree(a0, a1, a2, aes_global)
#define wdlg_get_udata(a0) mt_wdlg_get_udata(a0, aes_global)
#define wdlg_open(a0, a1, a2, a3, a4, a5, a6) mt_wdlg_open(a0, a1, a2, a3, a4, a5, a6, aes_global)
#define wdlg_redraw(a0, a1, a2, a3) mt_wdlg_redraw(a0, a1, a2, a3, aes_global)
#define wdlg_set_edit(a0, a1) mt_wdlg_set_edit(a0, a1, aes_global)
#define wdlg_set_iconify(a0, a1, a2, a3, a4) mt_wdlg_set_iconify(a0, a1, a2, a3, a4, aes_global)
#define wdlg_set_size(a0, a1) mt_wdlg_set_size(a0, a1, aes_global)
#define wdlg_set_tree(a0, a1) mt_wdlg_set_tree(a0, a1, aes_global)
#define wdlg_set_uniconify(a0, a1, a2, a3) mt_wdlg_set_uniconify(a0, a1, a2, a3, aes_global)
#define wind_calc(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9) mt_wind_calc(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, aes_global)
#define wind_close(a0) mt_wind_close(a0, aes_global)
#define wind_create(a0, a1, a2, a3, a4) mt_wind_create(a0, a1, a2, a3, a4, aes_global)
#define wind_delete(a0) mt_wind_delete(a0, aes_global)
#define wind_find(a0, a1) mt_wind_find(a0, a1, aes_global)
#define wind_get(a0, a1, a2, a3, a4, a5) mt_wind_get(a0, a1, a2, a3, a4, a5, aes_global)
#define wind_get_grect(a0, a1, a2) mt_wind_get_grect(a0, a1, a2, aes_global)
#define wind_new() mt_wind_new(aes_global)
#define wind_open(a0, a1, a2, a3, a4) mt_wind_open(a0, a1, a2, a3, a4, aes_global)
#define wind_set(a0, a1, a2, a3, a4, a5) mt_wind_set(a0, a1, a2, a3, a4, a5, aes_global)
#define wind_set_grect(a0, a1, a2) mt_wind_set_grect(a0, a1, a2, aes_global)
#define wind_set_str(a0, a1, a2) mt_wind_set_str(a0, a1, a2, aes_global)
#define wind_update(a0) mt_wind_update(a0, aes_global)
#endif

__END_DECLS

#endif
