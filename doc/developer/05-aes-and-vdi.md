# The AES and the VDI

GEM on GemX is the Atari's GEM, with GEM's names, numbers and argument orders, rebuilt as Linux libraries and a
display server of its own (D16). A program written for the AES and the VDI builds unchanged, except that a pointer
is 64 bits. This chapter shows how GEM is put together on GemX, then walks through a GEM program: workstations,
windows, the event loop, drawing, resources, menus, dialogs, alerts, the file selector and themes. It ends with
what GemX adds to the AES and the VDI.

## The libraries

| Library | Source | What it is |
|---|---|---|
| `libvdi.so.0` (`-lvdi`) | `gem/lib/vdi` | the VDI, drawing with cairo; also the transport to the server (`gem/lib/sys/gemsys.c`) |
| `libaes.so.0` (`-laes`) | `gem/lib/aes`, `gem/lib/theme` | the AES and the theme engine |
| `libgem.so.0` (`-lgem`) | `gem/lib/gemlib` | gemlib's interface: `<gem.h>`, the `mt_` calls, for programs written for gemlib |
| `GEM.PRG` | `gem/server` | the server: the display, the input, the windows, the menu bar, the events |

All of them are in `/System/GEM/lib` (the server in `/System/GEM/libexec`), and their headers in
`/System/GEM/include` with the Developer component. A GEM program includes `<aes.h>` and `<vdi.h>` and links
with `-laes -lvdi -ltos`. A program written for gemlib includes `<gem.h>` and links `-lgem` as well;
[The GEM libraries](#the-gem-libraries) covers gemlib and the libraries built on it.

The bindings fill GEM's parameter blocks (`AESPB`, `VDIPB`) and call `aes()` or `vdi()`. The arrays in them are
GEM's 16-bit words, but the address arrays hold 64-bit pointers; `global[]` keeps each pointer as four words.

## GEM.PRG and the transport

Each session runs one `GEM.PRG`, as the person whose session it is. It is the only program that touches the
display and the input devices:

- **The display.** GEM.PRG shows the screen through DRM/KMS on whatever display Linux has -- a GPU's driver, or
  simpledrm on the firmware's frame buffer -- with atomic modesetting where the driver offers it. It uses the mode
  chosen in Settings, else the display's preferred one, never smaller than 800x600.
- **The input.** It reads every keyboard and pointer from evdev, turns Linux's key codes into the ST's scan codes
  in the layout in force (the `.KBD` files), and draws the mouse cursor.
- **The windows.** It keeps the window list, draws the frames and the desktop under them, runs the screen
  manager (dragging, sizing, the sliders) and sends the programs their messages. It shows the menu bar of the
  program on top.

A program talks to it over an AF_UNIX socket, `/run/gem/socket` (or `$GEM_SOCKET`), made the first time the
program's AES or VDI needs the server (`gem/lib/sys/gemsys.c`):

1. The server accepts only its own person's programs (the socket's peer credentials).
1. It gives the program a slot -- its `ap_id` -- and two file descriptors over the socket (`SCM_RIGHTS`): the
  shared state, and the screen. Both are memfds, which the program maps.
1. A call that needs the server is written into the program's slot in the shared state, and a byte on the socket
  says so (`A`); the server answers in the slot and sends a byte back (`R`). A third byte (`W`) only wakes the
  server, for the cursor's changes.
1. When the connection closes -- the program ended, with `appl_exit` or not -- the server removes its windows,
  its menu bar and its locks at once.

**The screen** is a memfd of 32-bit pixels (XRGB8888) the size of the display, followed by a page of *dirty
tiles*, one byte for each 64x32 block. Every program's VDI draws straight into the screen with cairo and marks
the tiles it touched; GEM.PRG copies the marked tiles to the display, at most every 16 ms, into a buffer that is
not being shown, and flips to it at the next vertical blank. While a program holds the screen with
`wind_update(BEG_UPDATE)`, the copier waits, so a redraw appears whole.

Other things GEM shares by name -- such as GEMVDI's table -- are POSIX shared memory. `GEMVDI.PRG`, when it
runs, reads `/System/GEM/share/vdi/ASSIGN.SYS` (the font folders and the VDI's device drivers, such as
`META.SLB` for metafiles) and starts GEM.PRG; without it the VDI has the same table built in.

## Where a call is answered

Most of GEM runs inside your program; only what involves other programs or the screen as a whole goes to the
server.

| Answered in your program | Answered by GEM.PRG |
|---|---|
| every VDI call: drawing, text, fonts, raster operations, attributes | the programs: `appl_find`, `appl_write`, `appl_search`, `shel_write` |
| objects: `objc_draw`, `objc_find`, `objc_change`, `objc_edit` | the events: `evnt_multi` and the others wait in the server |
| resources: `rsrc_load`, `rsrc_gaddr` | windows: `wind_create`, `wind_open`, `wind_set`, `wind_get`, `wind_update` |
| forms and alerts: `form_do`, `form_alert`, `form_center` | the menu bar shown and its drop-downs; `MN_SELECTED` |
| the file selector, the font selector, window dialogs | the mouse cursor's form (`graf_mouse`) |
| `menu_popup`, `wind_calc`, the `graf_` calls that follow the mouse | -- |

This is why a GEM program on GemX is fast: drawing never crosses a process boundary.

## Starting up: the application and the workstation

Every GEM program starts the same way:

```c fragment c05_startup aes vdi
#include <aes.h>
#include <vdi.h>

short vdi_handle, screen_w, screen_h;

int gem_start(void)
{
    short ap_id = appl_init();                  /* the connection to GEM.PRG; -1: no GEM */
    if (ap_id < 0)
        return -1;
    short wchar, hchar, wbox, hbox;
    vdi_handle = graf_handle(&wchar, &hchar, &wbox, &hbox);    /* the AES's workstation, the cell's size */
    short work_in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, work_out[57];
    v_opnvwk(work_in, &vdi_handle, work_out);   /* a virtual workstation of our own on the screen */
    screen_w = (short)(work_out[0] + 1);
    screen_h = (short)(work_out[1] + 1);
    return ap_id;
}

void gem_end(void)
{
    v_clsvwk(vdi_handle);
    appl_exit();
}
```

- `appl_init` answers the program's `ap_id`, or -1 when no GEM server runs for this person (a program started
  over SSH outside a session, for example).
- `graf_handle` answers the AES's own workstation and the size of a character cell (8x16 with the system font).
  Pass that handle to `v_opnvwk`, which replaces it with your own virtual workstation.
- `work_in[10]` = 2 asks for raster coordinates: (0, 0) is the top left pixel. That is the only kind GemX's VDI has.
- Each workstation keeps its own attributes and clipping. All of them share the screen and its palette of 256
  pens, which `vs_color` sets in GEM's units of 0-1000.

## Windows and the event loop

A window has a *kind* (which parts its frame has), an outer rectangle (`WF_CURRXYWH`) and a work area
(`WF_WORKXYWH`) inside the frame. `wind_calc` converts between the two for a given kind. The frame is GEM.PRG's
to draw; the work area is yours, and you draw it only when the AES says so.

| Kind | Frame part | Message it sends |
|---|---|---|
| `NAME` | the title bar | -- |
| `MOVER` | dragging the title | `WM_MOVED` |
| `CLOSER` | the close box | `WM_CLOSED` |
| `FULLER` | the full box | `WM_FULLED` |
| `SIZER` | the size box | `WM_SIZED` |
| `INFO` | the information line | -- |
| `UPARROW`, `DNARROW`, `VSLIDE`, `LFARROW`, `RTARROW`, `HSLIDE` | arrows and sliders | `WM_ARROWED`, `WM_VSLID`, `WM_HSLID` |

`evnt_multi` waits for any of several events and answers which came (`MU_MESAG`, `MU_KEYBD`, `MU_BUTTON`, `MU_M1`,
`MU_M2`, `MU_TIMER`). A message is eight words: `msg[0]` its kind, `msg[1]` the sender, `msg[3]` usually the
window, `msg[4..7]` a rectangle.

| Message | What to do |
|---|---|
| `WM_REDRAW` | draw the rectangle `msg[4..7]` of the window, through its rectangle list |
| `WM_TOPPED` | `wind_set(w, WF_TOP, ...)` |
| `WM_MOVED`, `WM_SIZED` | `wind_set(w, WF_CURRXYWH, msg[4..7])` (check the size first) |
| `WM_FULLED` | switch between `WF_FULLXYWH` and `WF_PREVXYWH` |
| `WM_CLOSED` | close the window (or ask first) |
| `MN_SELECTED` | the menu item `msg[4]` of the title `msg[3]` was chosen; `menu_tnormal` the title afterwards |
| `AP_TERM` | the system asks the program to end |

**Redrawing.** Other windows may cover parts of yours, so the AES keeps a *rectangle list*: the visible pieces of
the work area. A redraw walks it with `wind_get(w, WF_FIRSTXYWH, ...)` and `WF_NEXTXYWH` until a piece of width
or height 0, draws each piece that meets the rectangle asked for, and does it all between
`wind_update(BEG_UPDATE)` and `END_UPDATE`, with the mouse hidden. The program below has the pattern in its
`redraw` function; copy it.

## A whole GEM program

This program opens a sizeable window and draws a circle wherever you click in it. It has a menu bar (made with
GemX's `ot_menu_simple`, see [What GemX adds](#what-gemx-adds)), an alert for About, Ctrl+Q to quit, and it
handles every window message. Build it as any GEM program: `cc -O2 -Wall -o shapes.prg shapes.c -laes -lvdi -ltos`.

```c example c05_shapes aes vdi tos
#include <stddef.h>
#include <stdio.h>
#include <aes.h>
#include <vdi.h>

#define MAXDOTS 64
static short vh, win, ndots, dots[MAXDOTS][2];

static int meet(GRECT *a, const GRECT *b)       /* a becomes a and b's common part; 0 if none */
{
    short x = a->g_x > b->g_x ? a->g_x : b->g_x, y = a->g_y > b->g_y ? a->g_y : b->g_y;
    short x2 = a->g_x + a->g_w < b->g_x + b->g_w ? a->g_x + a->g_w : b->g_x + b->g_w;
    short y2 = a->g_y + a->g_h < b->g_y + b->g_h ? a->g_y + a->g_h : b->g_y + b->g_h;
    *a = (GRECT){ x, y, (short)(x2 - x), (short)(y2 - y) };
    return x2 > x && y2 > y;
}

static void draw(const GRECT *work, const GRECT *clip)
{
    short c[4] = { clip->g_x, clip->g_y, (short)(clip->g_x + clip->g_w - 1), (short)(clip->g_y + clip->g_h - 1) };
    short all[4] = { work->g_x, work->g_y, (short)(work->g_x + work->g_w - 1), (short)(work->g_y + work->g_h - 1) };
    vs_clip(vh, 1, c);
    vsf_interior(vh, FIS_SOLID);
    vsf_color(vh, WHITE);
    v_bar(vh, all);                             /* the background */
    vst_color(vh, BLACK);
    v_gtext(vh, (short)(work->g_x + 8), (short)(work->g_y + 20), "Click to draw a circle.");
    for (int i = 0; i < ndots; i++) {
        vsf_color(vh, (short)(2 + i % 6));      /* red, green, blue, cyan, yellow, magenta */
        v_circle(vh, (short)(work->g_x + dots[i][0]), (short)(work->g_y + dots[i][1]), 12);
    }
    vs_clip(vh, 0, c);
}

static void redraw(const GRECT *area)           /* the area through the window's rectangle list */
{
    GRECT work, r;
    wind_get(win, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(win, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w > 0 && r.g_h > 0) {
        if (meet(&r, area))
            draw(&work, &r);
        wind_get(win, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

static void click(short mx, short my)
{
    GRECT work;
    wind_get(win, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    if (wind_find(mx, my) != win || ndots == MAXDOTS || mx < work.g_x || my < work.g_y ||
        mx >= work.g_x + work.g_w || my >= work.g_y + work.g_h)
        return;
    dots[ndots][0] = (short)(mx - work.g_x);
    dots[ndots][1] = (short)(my - work.g_y);
    ndots++;
    redraw(&(GRECT){ (short)(mx - 13), (short)(my - 13), 27, 27 });
}

int main(void)
{
    if (appl_init() < 0)
        return 1;
    short wc, hc, wb, hb;
    vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57];
    v_opnvwk(in, &vh, out);
    graf_mouse(ARROW, NULL);
    ot_menu_simple("About Shapes...", "File", "Quit");

    const short kind = NAME | MOVER | CLOSER | FULLER | SIZER | INFO;
    short x, y, w, h;
    wind_calc(WC_BORDER, kind, 120, 120, 480, 320, &x, &y, &w, &h);    /* a 480x320 work area */
    win = wind_create(kind, 0, 0, (short)(out[0] + 1), (short)(out[1] + 1));
    if (win < 0) {
        form_alert(1, "[3][No window left.][ OK ]");
        appl_exit();
        return 1;
    }
    wind_set_str(win, WF_NAME, "Shapes");
    wind_set_str(win, WF_INFO, "A GEM program on GemX");
    wind_open(win, x, y, w, h);

    for (int running = 1; running;) {
        short msg[8], mx, my, mb, ks, key, clicks;
        short ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 0,
                              &mx, &my, &mb, &ks, &key, &clicks);
        if (ev & MU_KEYBD && (key & 0xFF) == 0x11)      /* Ctrl+Q */
            running = 0;
        if (ev & MU_BUTTON)
            click(mx, my);
        if (!(ev & MU_MESAG))
            continue;
        switch (msg[0]) {
        case MN_SELECTED:
            if (msg[4] == OT_MENU_ABOUT)
                form_alert(1, "[1][Shapes|A GEM program on GemX.][ OK ]");
            else if (msg[4] == OT_MENU_EXIT)
                running = 0;
            ot_menu_simple_done(msg[3]);        /* the title shown normal again */
            break;
        case WM_REDRAW:
            redraw(&(GRECT){ msg[4], msg[5], msg[6], msg[7] });
            break;
        case WM_TOPPED:
            wind_set(win, WF_TOP, 0, 0, 0, 0);
            break;
        case WM_MOVED:
            wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
            break;
        case WM_SIZED:
            wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6] < 160 ? 160 : msg[6], msg[7] < 120 ? 120 : msg[7]);
            break;
        case WM_FULLED: {
            GRECT now, full;
            wind_get(win, WF_CURRXYWH, &now.g_x, &now.g_y, &now.g_w, &now.g_h);
            wind_get(win, WF_FULLXYWH, &full.g_x, &full.g_y, &full.g_w, &full.g_h);
            if (now.g_w == full.g_w && now.g_h == full.g_h)
                wind_get(win, WF_PREVXYWH, &full.g_x, &full.g_y, &full.g_w, &full.g_h);
            wind_set(win, WF_CURRXYWH, full.g_x, full.g_y, full.g_w, full.g_h);
            break;
        }
        case WM_CLOSED:
        case AP_TERM:
            running = 0;
            break;
        }
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
```

Notes on the program:

- `evnt_multi`'s button arguments `1, 1, 1` wait for one click of the left button, pressed. The timer is not
  asked for, so the program sleeps in the server until something happens: no polling.
- A click draws only the circle's square, through the same `redraw` as `WM_REDRAW`, so a click on a half-covered
  window never draws over the window on top.
- The key word's low byte is the character (0x11 is Ctrl+Q); its high byte is the ST scan code. For the
  character as Unicode, call `ot_key_unicode()` right after the event.

## Drawing with the VDI

The VDI draws with cairo into the shared screen (`gem/lib/vdi/vdi.c`). What to know:

- **Lines and fills are pixels.** GEM's lines, rectangles, polygons and fills are drawn with cairo's antialiasing
  off, so drawings line up on pixels as GEM programs expect. Text is antialiased.
- **Colours.** The 16 standard pens are GEM's (`WHITE` 0, `BLACK` 1, `RED` 2 ... in `<vdi.h>`); there are 256 pens,
  set with `vs_color` in 0-1000 per gun. The screen itself is 32-bit, so any colour can be shown; NVDI's and
  MATRIX's true-colour calls are there too (`gem/lib/vdi/vdix.c`).
- **Writing modes**: replace, transparent, XOR and reverse transparent, as GEM had them.
- **Fill patterns** are GemX's own, made by formula (dithers, hatches and decorative patterns); `vsf_udpat` takes
  your own.
- **Text.** A string is UTF-8; a byte that is not UTF-8 is read in GemX's PC code page (`CODEPAGE`, 858 by default),
  so an old program's own strings still show. Font 1, the system font, is GNU Unifont, monospaced, 8x16.
  `vst_load_fonts` adds every TrueType and OpenType face in `/System/Fonts` and the person's `~/Fonts`, each style
  a font of its own; `vqt_name` lists them and `vst_font` picks one. `vst_point` sets the size in points at 96
  dpi; `vst_height` in pixels.
- **Clipping** is per workstation (`vs_clip`). Always clip to the rectangle you were asked to draw.
- **Raster operations.** `vro_cpyfm` and `vrt_cpyfm` copy between memory forms (MFDBs); an MFDB whose `fd_addr` is
  NULL is the screen, which has 32 planes.

Choosing a font by its name:

```c fragment c05_fonts vdi
#include <string.h>
#include <vdi.h>

/* the first loaded font whose name contains want, at points; its id, or 1 (the system font) */
short use_font(short vh, const char *want, short points)
{
    short extra = vst_load_fonts(vh, 0), id = 1;
    char name[33];
    for (short i = 2; i <= extra + 1; i++) {
        short fid = vqt_name(vh, i, name);
        if (strstr(name, want)) {
            id = fid;
            break;
        }
    }
    short cw, ch, bw, bh;
    vst_font(vh, id);
    vst_point(vh, points, &cw, &ch, &bw, &bh);
    return id;
}
```

`vqt_xname`, GemX's, answers a font's family and style apart, with its weight and whether it is italic or
monospaced. For printing, `v_opnwk` on a printer device draws pages with the same calls; "Print to PDF" is
always the first printer (D47), and `v_page_cairo` gives a toolkit the page's cairo context.

## Resources

A `.RSC` file holds a program's object trees -- menus, dialogs, alerts' strings -- made with a resource editor.
`rsrc_load` (`gem/lib/aes/rsrc.c`) reads one into native structures:

- **Either byte order.** A file from an Atari (big-endian) or from a PC (little-endian) is read the way that makes
  sense of its header, and its image words are put in the machine's order.
- **Pointers become 64 bits.** Objects are 32 bytes in memory (`OBJECT` in `<aes.h>`), whatever they were in the
  file.
- **Strings become UTF-8.** An old file's strings, in its machine's character set (an Atari's or a PC code page),
  are converted as they are read.
- **Places become pixels** by the AES's 8x16 cell (`rsrc_obfix`).
- **One resource at a time**, as in GEM, of up to 64 KB.

`rsrc_load(name)` tries the name as given (a relative name from the current folder), then the same name in the
program's own folder. So keep a program's resource beside the program.

```c fragment c05_resource aes
#include <aes.h>

enum { T_MENU = 0, T_DIALOG = 1 };              /* the tree numbers the resource editor wrote */

OBJECT *menu_tree, *dialog_tree;

int load_resources(void)
{
    if (!rsrc_load("SHAPES.RSC")) {
        form_alert(1, "[3][SHAPES.RSC is missing.][Quit]");
        return 0;
    }
    rsrc_gaddr(R_TREE, T_MENU, &menu_tree);
    rsrc_gaddr(R_TREE, T_DIALOG, &dialog_tree);
    menu_bar(menu_tree, MENU_SHOW);
    return 1;
}
```

`rsrc_free` lets the resource go; `rsrc_rcfix` takes a resource already in memory (a resource compiled into the
program as an array).

## Menus

`menu_bar(tree, MENU_SHOW)` gives your menu tree to GEM.PRG, which shows it while one of your windows is on top,
opens its drop-downs and sends `MN_SELECTED` with the title and the item. After handling the item, call
`menu_tnormal(tree, title, 1)` to show the title normally again.

- `menu_icheck`, `menu_ienable` and `menu_text` change an item's tick, its state and its words; GEM.PRG gets the
  changed copy at once.
- `menu_bar(tree, MENU_CHANGED)` (GemX's) gives GEM.PRG a new tree for the program's bar -- after its words were
  translated again, for example.
- `menu_popup` shows a menu where you ask and waits for the choice; `menu_attach` hangs submenus off items.
- `ot_menu_title(title)` sets the name shown for your program in the menu bar.
- `ot_menu_simple(about, file, exit)` makes the bar of a program that has no menu of its own: a first menu with
  your About item, and File with an Exit item. The items come as `MN_SELECTED` with `OT_MENU_ABOUT` and
  `OT_MENU_EXIT`; `ot_menu_simple_done(title)` shows the title normally again.

## Dialogs and forms

A dialog is an object tree: a box at its root, with strings, buttons and editable fields in it. Make it with a
resource editor, or build it in code as here. `form_center` places it in the middle of the screen, `form_dial`
keeps and gives back what is under it, `objc_draw` draws it, and `form_do` runs it until an exit button is
pressed.

```c fragment c05_dialog aes
#include <aes.h>

enum { D_ROOT, D_TEXT, D_SAVE, D_CANCEL, D_N };

static OBJECT dlg[D_N] = {
    { -1, D_TEXT, D_CANCEL, G_BOX, OF_NONE, OS_OUTLINED, { .index = 0x00021100L }, 0, 0, 320, 112 },
    { D_SAVE, -1, -1, G_STRING, OF_NONE, OS_NORMAL, { .free_string = "Save the changes?" }, 24, 24, 272, 16 },
    { D_CANCEL, -1, -1, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT, OS_NORMAL, { .free_string = "Save" },
      64, 68, 88, 24 },
    { D_ROOT, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, OS_NORMAL, { .free_string = "Cancel" },
      168, 68, 88, 24 },
};

/* 1 if the person chose Save */
int ask_save(void)
{
    short x, y, w, h;
    form_center(dlg, &x, &y, &w, &h);
    wind_update(BEG_UPDATE);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(dlg, D_ROOT, MAX_DEPTH, x, y, w, h);
    short choice = (short)(form_do(dlg, 0) & 0x7FFF);  /* 0: no editable field to start in */
    dlg[choice].ob_state &= (unsigned short)~OS_SELECTED;
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    wind_update(END_UPDATE);
    return choice == D_SAVE;
}
```

The objects' positions are pixels when you build a tree in code, and relative to their parent. Each object's
`ob_next`, `ob_head` and `ob_tail` link the tree; the last object has `OF_LASTOB`. The AES draws every object in
the system's theme, so a dialog looks like the rest of the system with no work of yours.

For a dialog that stays open beside the program's windows, use MagiC's window dialogs (`wdlg_create`,
`wdlg_open`, `wdlg_evnt`), which `<aes.h>` has with their list boxes (`lbox_`), the font selector (`fnts_`), the
print dialog (`pdlg_`) and the editor object (`edit_`).

## Alerts

`form_alert(default_button, text)` shows an alert and answers the button chosen, 1 to 3. The text is GEM's
format: an icon number in brackets (0 none, 1 note, 2 question, 3 stop), then up to five lines separated by `|`,
then up to three buttons separated by `|`.

```c fragment c05_alert aes
#include <aes.h>

int confirm_delete(void)
{
    return form_alert(2, "[2][Delete the selected file?|It cannot be undone.][Delete|Cancel]") == 1;
}
```

`form_error(code)` shows the system's alert for a GEMDOS error. The alerts' icons are GemX's own drawings, in the
theme.

## The file selector

`fsel_exinput(path, file, &button, title)` runs the system's file selector. On GemX the paths are the system's:
`/` between folders and no drive letter. Pass the folder and a mask in `path` (`/home/me/Documents/*.txt`) and a
proposed name in `file`; it gives back the folder and mask the person ended in, the name chosen, and `button` 1
for OK or 0 for Cancel. Folders in the list have a `/` after them.

```c fragment c05_fsel aes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>

/* the file the person picked, into out; 1 if they chose OK */
int pick_file(char *out, size_t n)
{
    char path[1024], file[256] = "";
    const char *home = getenv("HOME");
    snprintf(path, sizeof path, "%s/Documents/*.txt", home ? home : "");
    short button = 0;
    if (!fsel_exinput(path, file, &button, "Open a text file") || !button || !file[0])
        return 0;
    char *slash = strrchr(path, '/');           /* the mask off, the name on */
    if (slash)
        slash[1] = 0;
    snprintf(out, n, "%s%s", path, file);
    return 1;
}
```

MagiC's `fslx_` calls add several patterns, sorting, choosing more than one file and a selector in a window of
its own.

## Themes

The look of GEM -- the menu bar, the window frames, the objects, the dialogs, AESXCL's controls and the Desktop --
comes from one *theme*, read by one engine (`gem/lib/theme`) compiled into GEM.PRG, libaes and AESXCL, so all of
them agree:

| Where | What |
|---|---|
| `/System/GEM/share/themes/NAME.theme` | the themes (`key = value` lines) |
| `/System/GEM/share/themes/current` | the machine's choice |
| `~/.config/gemx/THEME.INF` | the person's choice, written by Settings: `theme`, `scheme` (light or dark), `accent` |
| `OT_THEME`, `OT_SCHEME`, `OT_ACCENT` | in the environment, a theme, scheme or accent outright (for testing) |

Every key has a compiled-in default, so a missing file or key falls back to the default look. When the person
chooses another theme, GEM.PRG tells every program with an `AP_THEME` message. libaes reloads the theme's colours
before it hands the message on, and GEM.PRG then sends the `WM_REDRAW`s, so **a program that draws on
`WM_REDRAW` follows the theme with no code of its own**. Act on `AP_THEME` only if you keep colours or images of
your own made from the theme.

The theme decides what the system draws and GEM's paper, ink, selection and buttons. Colours your program sets
on its own VDI pens are yours. A library that draws its own objects (a `G_USERDEF`) can draw them in the theme
with `ot_objc_styled`, and `ot_color_do` runs the system's colour selector.

## What GemX adds

GemX's additions use names starting `ot_` (and `OT_`), and new message numbers that do not clash with GEM's.

| Addition | What it does |
|---|---|
| `AP_THEME` (0x4154) | message: the theme was chosen again (libaes has already reloaded its colours) |
| `AP_LANG` (0x414C) | message: the language was chosen again; `msg[4..7]` hold the locale, `el_GR`. libaes sets `LANG` and the message locale first |
| `AP_INPUT` (0x4149) | message: the double-click speed or the cursor's blink was chosen again |
| `MENU_CHANGED` | `menu_bar` mode: a new tree for the program's bar |
| `ot_menu_title`, `ot_menu_simple`, `ot_menu_simple_done` | the program's name in the bar; a simple bar for a program without one |
| `ot_key_unicode()`, `ot_key_char(key)` | the last key's character as Unicode; the character of a key word as Unicode |
| `ot_key_pc()` | the last key as a PC key: its Linux key code and the PC's modifiers; asking also brings the PC's own keys (F11, F12 ...) |
| `ot_screen_own(on)` | a full-screen program's drawing shown as it is done |
| `ot_objc_styled`, `OT_G_TAB`, `OT_G_TABPAGE` | an object drawn in the theme; tabs and their pages |
| `ot_color_do` | the colour selector |
| `ot_theme_changed`, `ot_lang_changed` | ask GEM.PRG to tell every program (what Settings calls) |
| `vqt_xname` | a font's family, style, weight, italic and monospaced |
| `v_page_cairo` | a printer page's cairo context |

`AP_LANG` matters if your program has words of its own: make your menus and windows again in the new language,
as the Desktop does ([Languages and keyboards](#languages-and-keyboards)).

GemX also answers the calls of the AES's and VDI's other dialects, so programs written for them build:
MagiC's, GEM/3's and GEM/4's, GEM/XM's, FreeGEM's, ViewMAX's, N.AES's, MyAES's, MultiGEM's, XaAES's and Geneva's
AES calls (`gem/lib/aes/aesx.c`); NVDI's colours, bitmaps, Bezier curves and font calls, MATRIX's true colour,
EdDI's off-screen bitmaps, SpeedoGDOS's and the printers' escapes (`gem/lib/vdi/vdix.c`). Where such a call
changed something inside its own AES's kernel, GemX answers as that AES did when the thing was not there: nothing
changed. `doc/tos-hyp-coverage.html` lists what is covered.
