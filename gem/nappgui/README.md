# NAppGUI over GEM's AES

NAppGUI's backend for GemX. GemX draws NAppGUI programs with GEM itself, as the bare-metal edition did:

- **Windows:** the AES's.
- **Controls:** NappAES's (`gem/lib/nappaes`, `libnappaes.so.0`).
- **Drawing:** cairo's, on the VDI's screen.

GTK has no part in it. NAppGUI over GTK was dropped on 2026-11-17. GTK stays for GTK's own programs.

## Where it comes from

The backend is the bare-metal edition's NAppGUI backend (draw2d, osgui and osapp) at commit 3b455dd (2026-10-31), MIT like NAppGUI. NappAES is the bare-metal edition's `gem/lib/nappaes`, GPL-2.0-or-later. Its `gtkbox.h` comes from the bare-metal edition's `gem/lib/theme` (the gtk+ box style, after FLTK).

The backend's files are named `*_gemx.*`, and their includes name the folders. So `tools/nappgui.py` puts them in NAppGUI's source tree as `<lib>/gemx`, and `draw2d/dprint.h` (printing) beside draw2d's headers.

NAppGUI's own libraries stay Linux's:

- `sewer`, `osbs` (unix, linux);
- `inet` (libcurl);
- `osmain_gtk.h`, whose `main()` is the same as the bare-metal edition's own `osmain` header.

## GemX's changes

**Platform:**

- **Paths:** they are the system's. The file selector (`osgui/oscomwin.c`) uses `/` between folders and no drive letters, as `lib/aes/fsel.c` does. The scrap folder's `SCRAP.TXT` (`osgui/osweb.c`, NappAES's `edit.c`) is a Linux path. The fonts are in `/System/Fonts` (`draw2d/osfont.c`), with the same names as the bare-metal edition's.
- **Typed characters:** they come from GEM.PRG (`osgui/oskeychar.c`), through libaes's `ot_key_char`. This replaces the bare-metal edition's `_AKP` cookie and the kernel's code-page tables.
- **Language:** the person's language comes from LANG, cut to the language alone (`"el"`), as `tools/msgpo.py` names the packs (`osapp/osapp_gemx.c`).
- **Links:** `osapp_open_url` opens a link with `/System/GEM/libexec/openurl`, the browser the person chose (D20).
- **Web view:** a web view's engine is `libnsembed.so.0` (`recipes/netsurf/embed`). This replaces the NetBSD edition's GTK web view, `recipes/nappgui/osweb.c`, which was removed.

**Colours, using GemX's new calls:**

- **Controls:** NAppGUI's colours and NappAES's shaded lines are set in RGB with NVDI 5's `vsf_fg_color`, `vsl_fg_color` and `vst_fg_color` (libvdi's `vdix.c`).
- **What this replaced:** the bare-metal edition retuned palette pens (240–242, 255) before each fill, line or text, and rounded every channel to the VDI's 0..1000.

**Fixes:**

- **Name clash:** NappAES's `button_click` (internal) is now `button_click_at`. libaes has a `button_click` of its own.
- **Item labels:** in NAppGUI's `gui/items.c` (`recipes/nappgui/src_gui_items.c.patch`), a plain-text item keeps its text when the language changes.
- **List checks:** in NAppGUI's `gui/listbox.c` (`recipes/nappgui/src_gui_listbox.c.patch`), `listbox_check` draws the check.

## Unchanged, on purpose

Some new calls bring nothing here:

- `v_bez` and the outline-font calls: cairo draws curves and text.
- G_EDIT's `edit_*`: edit fields already use the AES's editor (`aes_edit_create`).
- EdDI bitmaps: the blit already copies a 32-bit form with `vro_cpyfm`.
- WDialog's `lbox` and `xfrm_popup`: NAppGUI's list boxes are views of its own, and NappAES's popups type ahead and scroll as NAppGUI's do.
