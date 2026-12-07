# Libraries and headers

This chapter lists the shared libraries on a GemX disk and the headers a program is compiled against: first
where they live, then how to link each, then GemX's own libraries, the GEM parts built into third-party
libraries, the main third-party libraries, and every header of GemX's own SDK. The calls themselves are in the
chapters on GEMDOS, the BIOS and XBIOS, MiNT, the AES and the VDI.

## Where libraries and headers live

The loader is musl's, patched so that its default search path is GemX's two library folders
(`patches/musl/gemx-paths.patch`): `/System/lib`, then `/System/GEM/lib`. No program on the slot has an RPATH
or RUNPATH; `tools/userland.py check` refuses one, and refuses a program whose loader is not
`/System/lib/ld-musl-ARCH.so.1` or that needs a library missing from those two folders.

The slot holds only the versioned files (`libaes.so.0`). The link names (`libaes.so`), the headers, the crt
files and the C library's archives belong to the Developer component (`tools/devkit.py`), which only a disk
made with it has (`tools/mkdisk.py dev0`). Without it a GemX machine runs programs but cannot build them.

| Folder | What is there | Put there by |
|---|---|---|
| `/System/lib` | musl (`libc.so`) and its loader `ld-musl-x86_64.so.1` (`ld-musl-aarch64.so.1`, `ld-musl-armhf.so.1` on the other architectures); libc++, libc++abi, libunwind; every third-party library; Turbo Vision, NetSurf's engine | `tools/userland.py` (packages from `tools/pkg.py`) |
| `/System/GEM/lib` | GEM's and the TOS layer's libraries: libtos, libdsp56k, libvdi, libaes, libgem, libcflib, libwindom, libflydial, libgraphics, libaesxcl, libpim | `tools/userland.py` (`gemx-tos`, `gemx-gem`, `gemx-aesxcl`) |
| `/System/GEM/share/vdi` | `ASSIGN.SYS` and `libmeta.so`, the VDI's metafile driver (`META.SLB`) | `tools/userland.py` |
| `/System/lib/wpe-platform-2.0/modules` | `libwpe-platform-gemx.so`, WPE WebKit's GEM platform (a GIO module) | `tools/userland.py` (`gemx-wpe`) |
| `/System/lib/gstreamer-1.0` | GStreamer's plugins (`libgstplayback.so`, `libgstva.so`, `libgstlibav.so` ...) | `tools/pkg.py` |
| `/System/lib/dri` | VA-API drivers (`i965_drv_video.so` on x86-64) | `tools/pkg.py` (`intel-vaapi-driver`) |
| `/System/lib/gbm` | Mesa's GBM back end `dri_gbm.so` | `tools/pkg.py` (`mesa`) |
| `/System/lib/gio/modules` | GIO's TLS module `libgioopenssl.so` | `tools/pkg.py` (`glib-networking`) |
| `/System/lib/gdk-pixbuf-2.0/2.10.0/loaders` | the SVG loader `libpixbufloader_svg.so` (PNG and GIF are built into gdk-pixbuf) | `tools/pkg.py` (`librsvg`) |
| `/System/libexec/wpe-webkit-2.0` | WebKit's `WPEWebProcess` and `WPENetworkProcess` | `tools/pkg.py` (`wpe`) |
| `/System/lib/clang/23` | clang's own headers, compiler-rt's builtins, `crtbegin`/`crtend` (Developer) | `tools/devkit.py` |
| `/System/include` | the SDK's headers: musl's, Linux's, libc++'s and every package's, with exact (not case-folded) names (Developer) | `tools/devkit.py` |
| `/System/include/tvision` | Turbo Vision's headers (Developer) | `tools/devkit.py` |
| `/System/GEM/include` | GEM's and libtos's headers, flat; `mint/`, `compat/`, `flydial/`, `windom/`, `aesxcl/` beneath (Developer) | `tools/devkit.py` |

The compiler on the machine reads `/System/bin/x86_64-unknown-linux-musl.cfg` (the target triple's `.cfg`, made
by `tools/devkit.py`). It sets the loader and adds `-isystem /System/GEM/include` and `-L/System/GEM/lib`, so
`cc` finds GEM's headers and libraries with no flags of your own. There are no pkg-config files on the machine:
name a package's header folder yourself, for example `-I/System/include/gtk-3.0`.

## Linking a program

One row per library a GemX program links: the header to include and the flags to give `cc` (or `c++`) on GemX.
The flags are those GemX's own builds and gates use (`tools/gemlibs.py`, `tools/aesxcl.py`, `tools/tvision.py`).
Give the libraries in the order shown: each needs the ones after it.

| To use | Include | Link with |
|---|---|---|
| GEMDOS, BIOS, XBIOS, MiNT calls | `<osbind.h>`, `<mintbind.h>` | `-ltos` |
| The AES and the VDI | `<aes.h>`, `<vdi.h>` | `-laes -lvdi -ltos` |
| gemlib's interface | `<gem.h>` (or `<gemx.h>`, `<mt_gem.h>`, `<mt_gemx.h>`) | `-lgem -laes -lvdi -ltos` |
| CF-Lib | `<cflib.h>` | `-lcflib -lgem -laes -lvdi -ltos` |
| WinDom | `<windom.h>` | `-lwindom -lgem -laes -lvdi -ltos` |
| FlyDials (Pure C sources) | `<flydial/flydial.h>`; compile with `-I/System/GEM/include/compat/purec -include compat/purec.h` | `-lflydial -laes -lvdi -ltos` |
| BGI (Turbo C sources) | `<graphics.h>`, `<conio.h>`; compile with `-include compat/turboc.h` | `-lgraphics -laes -lvdi -ltos` |
| Turbo C's console alone | `<conio.h>` | `-ltos` |
| AESXCL (C) | `<aesxcl.h>` | build with `aesxcl-cc`, which adds `-I/System/GEM/include/aesxcl` and `-laesxcl -laes -lvdi -ltos` |
| AESXCL (C++Builder style) | `<vcl.h>`, `<aesxcl.hpp>` | build with `aesxcl-c++` (also `-std=c++17 -fdeclspec`) |
| Turbo Vision | `<tvision/tv.h>` (a Borland program's own headers: `-I/System/include/tvision/compat/borland`) | `c++ ... -ltvision` |
| Sound streams | `<sound.h>` | `-ltos` (libtos loads `libasound.so.2` itself) |

## GemX's own libraries

These are built from GemX's tree (or from a source it vendors under `third_party/`) by GemX's own build tools,
not by `tools/pkg.py`'s recipes. "Links with" is what the tool's link line names (the library's own needs).

| Library (soname) | On the disk | What it is | Sources | Built by | Links with | Licence |
|---|---|---|---|---|---|---|
| `libtos.so.0` | `/System/GEM/lib` | the TOS layer: GEMDOS, BIOS, XBIOS and MiNT calls answered in the program over Linux calls; Line-A, conio, `<sound.h>`, `.SLB` loading, the cookie jar | `lib/tos/*.c`, `third_party/emutos-fonts` | `tools/gemx.py libtos` | (libc) | GPL-2.0-or-later |
| `libdsp56k.so.0` | `/System/GEM/lib` | the Falcon's DSP56001, emulated; libtos's `dsp.c` loads it with `dlopen` the first time a program uses the DSP | `third_party/hatari-dsp` (Hatari's core) | `tools/gemx.py libtos` | `-lm` | GPL-2.0-or-later |
| `libvdi.so.0` | `/System/GEM/lib` | the VDI on cairo, and GEM's transport to GEM.PRG (`gemsys.c`) | `gem/lib/vdi/*.c`, `gem/lib/sys/gemsys.c` | `tools/gemx.py gem` | libtos, cairo, freetype, fribidi, `-lm` | GPL-2.0-or-later |
| `libaes.so.0` | `/System/GEM/lib` | the AES (forms, objects, menus, file and font selectors, editor object, EGL windows) and the theme engine | `gem/lib/aes/*.c`, `gem/lib/theme/theme.c` | `tools/gemx.py gem` | libvdi, libtos, cairo, `-lm` | GPL-2.0-or-later (`theme.h`: MIT) |
| `libgem.so.0` | `/System/GEM/lib` | gemlib's interface: its names and `mt_` calls over libaes and libvdi | `gem/lib/gemlib/gemlib.c`, `mt.c` | `tools/gemx.py gem` | libaes, libvdi, libtos | GPL-2.0-or-later |
| `libmeta.so` | `/System/GEM/share/vdi` | the VDI's GEM metafile driver, opened as `META.SLB` through `ASSIGN.SYS` | `gem/lib/vdi/meta.c` | `tools/gemx.py gem` | (libc) | GPL-2.0-or-later |
| `libcflib.so.0` | `/System/GEM/lib` | CF-Lib: window dialogs, popups, shortcuts, alerts, font and colour selectors | `third_party/cflib` | `tools/gemlibs.py libs` | libgem, libaes, libvdi, libtos | LGPL-2.1 |
| `libwindom.so.0` | `/System/GEM/lib` | WinDom 2.0.1: windows with handlers, forms and toolbars in windows, tabs | `third_party/windom` | `tools/gemlibs.py libs` | libgem, libaes, libvdi, libtos | LGPL |
| `libflydial.so.0` | `/System/GEM/lib` | FlyDials: flying dialogs, list boxes, popups; built with the Pure C profile | `third_party/flydials` | `tools/gemlibs.py libs` | libaes, libvdi, libtos | MIT |
| `libgraphics.so.0` | `/System/GEM/lib` | Turbo C's BGI drawing in a GEM window | `gem/lib/bgi/bgi.c` | `tools/gemlibs.py libs` | libaes, libvdi, libtos, freetype, `-lm` | GPL-2.0-or-later |
| `libaesxcl.so.0` | `/System/GEM/lib` | AESXCL: the VCL's controls as AES objects, `.xfm` forms, the C++Builder layer | AES-X's `aesxcl/` at the commit `tools/aesxcl.py` pins | `tools/aesxcl.py lib` | libaes, libvdi, libtos, freetype, libc++, `-lm` | GPL-2.0-or-later |
| `libpim.so.0` | `/System/GEM/lib` | Calendar's, Contacts' and Reminders' items as files; CalDAV and CardDAV sync | `lib/pim` | `tools/pim.py` | libical, libcurl, libxml2 | GPL-2.0-or-later |
| `libtvision.so.0` | `/System/lib` | Turbo Vision (magiblot's) for programs in a terminal, with GemX's platform layer | `third_party/tvision` (`gemx/gemx.cpp` GemX's) | `tools/tvision.py lib` | libc++, `-lm` | MIT (`gemx.cpp`: GPL-2.0-or-later) |
| `libnetsurf.so.0` | `/System/lib` | NetSurf 3.11's core and libraries, shared by NetSurf.prg and NetsurfWPE | NetSurf's source, `recipes/netsurf` | `tools/netsurf.py` | libcurl, libssl, libcrypto, expat, libz, `-lm` | GPL-2.0 (core), MIT (its libraries) |
| `libnsembed.so.0` | `/System/lib` | NetSurf drawing on a cairo context a host program gives it (NetSurf.prg's page view) | `recipes/netsurf/embed` | `tools/netsurf.py` | libnetsurf, cairo, freetype, fontconfig, `-lm` | GPL-2.0-or-later |
| `libwpe-platform-gemx.so` | `/System/lib/wpe-platform-2.0/modules` | WPE WebKit's "gemx" platform: each view a GEM window | `gem/wpe/wpe-platform-gemx.c` | `tools/wpegem.py` | WPE WebKit, GIO, libxkbcommon, libaes | GPL-2.0-or-later |

### Libraries loaded at run time

Some of these are not linked: a program or library opens them when it needs them.

| File | Opened by | When |
|---|---|---|
| `libdsp56k.so.0` | libtos (`lib/tos/dsp.c`) | the first DSP call (`Dsp_*`) |
| `libasound.so.2` | libtos (`lib/tos/sound.c`) | the first sound stream; a machine without it plays nothing |
| `libmeta.so` | the VDI, through `Slbopen("META.SLB")` | a metafile workstation (`ASSIGN.SYS` device 31) |
| `libSDL3.so.0` | `libSDL2-2.0.so.0` (sdl2-compat) | an SDL 2 program (Hatari) starts |
| `libwpe-platform-gemx.so` | WPE WebKit's WPEPlatform, as a GIO module | a WebKit view is made |
| VA-API drivers in `/System/lib/dri` | libva | a program decodes video on the GPU |

`Slbopen(name, path, ...)` (`lib/tos/slb.c`) maps MagiC's shared libraries onto `dlopen`: it tries
`path/NAME` as given, then `path/libSTEM.so` with STEM the name's lower-case stem (`META.SLB` is `libmeta.so`),
then the loader's own search. It returns a negative GEMDOS error when it fails: `EFILNF` (no such library) or
`ERANGE_TOS` (too old).

## GEM inside third-party libraries

GEM's display reaches GTK, SDL, Mesa and WebKit through code of GemX's built into those libraries. A program
uses the library's ordinary API and gets GEM windows.

| GemX part | Inside | Source | How it is wired in | Licence |
|---|---|---|---|---|
| GDK's GEM backend | `libgdk-3.so.0` | `gem/gdk` | copied to `gdk/gemx` by `tools/pkg.py`'s `gtk3_gem`, `recipes/gtk3/gemx-backend.patch`, meson option `-Dgemx_backend=true` (no X11, Wayland or Broadway) | LGPL-2.1-or-later |
| GTK's side of GEM (menu bar, sliders, scrap, print dialog) | `libgtk-3.so.0` | `gem/gtk` | copied to `gtk/gemx` by `gtk3_gem` | LGPL-2.1-or-later |
| SDL3's "gem" video driver | `libSDL3.so.0` | `gem/sdl3/SDL_gemvideo.c` | `tools/pkg.py`'s `sdl3_gem`: SDL's private driver (`-DSDL_VIDEO_DRIVER_PRIVATE=ON`), the first SDL tries | Zlib |
| Mesa's `gemx` EGL platform | `libEGL.so.1` | `recipes/mesa/*.patch` | meson `-Dplatforms=gemx -Degl-native-platform=gemx` | MIT |
| WPE's GEM platform | `libwpe-platform-gemx.so` | `gem/wpe/wpe-platform-gemx.c` | a GIO module WPEPlatform loads | GPL-2.0-or-later |
| WPE views in GTK widgets | the `netsurf-wpe` program | `gem/wpe/wpe-display-gtk.c` | linked into NetsurfWPE by `tools/wpegem.py` | GPL-2.0-or-later |

The GDK and GTK backend headers (`gdkgemx.h`, `gtkgemx.h`) and `wpe-display-gtk.h` are not installed: they are
between GemX's own files, not an API for programs.

## Third-party libraries

The main libraries a GemX program links, each built by `tools/pkg.py NAME` from a pinned source
(`tools/pins.txt`) with the flags and patches of its recipe (`tools/pkg.py`'s `RECIPES`, `recipes/NAME`), and
listed in `tools/userland.list`. All are in `/System/lib` (plugins and drivers in the subfolders above); their
headers are in `/System/include` on a disk with the Developer component. Licences are upstream's, as the
package's source states them.

| Package (recipe) | Libraries (sonames) | Headers under `/System/include` | Licence |
|---|---|---|---|
| musl 1.2.5 (from the sysroot) | `libc.so`, loader `ld-musl-x86_64.so.1` | the C library's | MIT |
| LLVM 23 runtimes (`llvm-runtime`) | `libc++.so.1`, `libc++abi.so.1`, `libunwind.so.1` (only when a program on the slot needs them) | `c++/v1`, `libunwind.h` | Apache-2.0 with LLVM exception |
| `gtk3` (GTK 3.24.52) | `libgtk-3.so.0`, `libgdk-3.so.0`, `libgailutil-3.so.0` | `gtk-3.0`, `gail-3.0` | LGPL-2.1-or-later |
| `gdk-pixbuf` | `libgdk_pixbuf-2.0.so.0` | `gdk-pixbuf-2.0` | LGPL-2.1-or-later |
| `at-spi2-core` (ATK only) | `libatk-1.0.so.0` | `atk-1.0` | LGPL-2.1-or-later |
| `pango` | `libpango-1.0.so.0`, `libpangocairo-1.0.so.0`, `libpangoft2-1.0.so.0` | `pango-1.0` | LGPL-2.1-or-later |
| `glib` | `libglib-2.0.so.0`, `libgobject-2.0.so.0`, `libgio-2.0.so.0`, `libgmodule-2.0.so.0`, `libgthread-2.0.so.0`, `libgirepository-2.0.so.0` | `glib-2.0`, `gio-unix-2.0` | LGPL-2.1-or-later |
| `cairo` | `libcairo.so.2`, `libcairo-gobject.so.2`, `libcairo-script-interpreter.so.2` | `cairo` | LGPL-2.1 or MPL-1.1 |
| `pixman` | `libpixman-1.so.0` | `pixman-1` | MIT |
| `freetype` | `libfreetype.so.6` | `freetype2` | FreeType licence or GPL-2.0 |
| `fontconfig` | `libfontconfig.so.1` | `fontconfig` | MIT-style (its `COPYING`) |
| `harfbuzz` | `libharfbuzz.so.0`, `libharfbuzz-icu.so.0`, `libharfbuzz-subset.so.0` and others | `harfbuzz` | Old MIT |
| `fribidi` | `libfribidi.so.0` | `fribidi` | LGPL-2.1 |
| `libepoxy` | `libepoxy.so.0` | `epoxy` | MIT |
| `sdl3` | `libSDL3.so.0` | `SDL3` | Zlib |
| `sdl2-compat` 2.32.74 | `libSDL2-2.0.so.0` | (not used for new programs) | Zlib |
| `mesa` 26.2.5 | `libEGL.so.1`, `libGLESv2.so.2`, `libgbm.so.1`, `libgallium-26.2.5.so`; `gbm/dri_gbm.so` | `EGL`, `GLES2`, `GLES3`, `KHR`, `GL`, `gbm.h` | MIT |
| `libdrm` | `libdrm.so.2`, `libdrm_intel.so.1` and `libdrm_nouveau.so.2` (x86-64) | `libdrm`, `xf86drm.h`, `xf86drmMode.h` | MIT |
| `alsa-lib` | `libasound.so.2`, `libatopology.so.2` | `alsa`, `asoundlib.h` | LGPL-2.1 |
| `libva` 2.24.1 | `libva.so.2`, `libva-drm.so.2` | `va` | MIT |
| `ffmpeg` 8.1.3 (no `--enable-gpl`) | `libavcodec.so.62`, `libavformat.so.62`, `libavutil.so.60`, `libavfilter.so.11`, `libavdevice.so.62`, `libswscale.so.9`, `libswresample.so.6` | `libavcodec` ... `libswscale` | LGPL-2.1-or-later |
| `mpv` 0.41.0 (libmpv only) | `libmpv.so.2` | `mpv` | GPL-2.0-or-later (its `gpl` option is on) |
| `libplacebo` | `libplacebo.so.360` | `libplacebo` | LGPL-2.1-or-later |
| `libass` | `libass.so.9` | `ass` | ISC |
| `gstreamer` 1.28.6 | `libgstreamer-1.0.so.0`, `libgstbase-1.0.so.0` and others | `gstreamer-1.0` | LGPL-2.1 |
| `gst-plugins-base` | `libgstvideo-1.0.so.0`, `libgstaudio-1.0.so.0`, `libgstapp-1.0.so.0` and others | `gstreamer-1.0` | LGPL-2.1 |
| `wpe` (WPE WebKit 2.54.2) | `libWPEWebKit-2.0.so.1` (WPEPlatform included) | `wpe-webkit-2.0` | LGPL-2 and LGPL-2.1, BSD-style (per file) |
| `libsoup` | `libsoup-3.0.so.0` | `libsoup-3.0` | LGPL-2.0-or-later |
| `libxkbcommon` | `libxkbcommon.so.0` | `xkbcommon` | MIT-style (per file) |
| `libseccomp` 2.6.1 | `libseccomp.so.2` | `seccomp.h` | LGPL-2.1-or-later |
| `libxml2` | `libxml2.so.16` | `libxml2` | MIT |
| `libxslt` | `libxslt.so.1`, `libexslt.so.0` | `libxslt`, `libexslt` | MIT |
| `sqlite` | `libsqlite3.so.0` | `sqlite3.h` | public domain |
| `icu` 78 | `libicuuc.so.78`, `libicui18n.so.78`, `libicudata.so.78` and others | `unicode` | Unicode licence (ICU's `LICENSE`) |
| `openssl` 3.6.5 | `libssl.so.3`, `libcrypto.so.3` | `openssl` | Apache-2.0 |
| `curl` | `libcurl.so.4` | `curl` | curl licence (MIT-style) |
| `nghttp2` | `libnghttp2.so.14` | `nghttp2` | MIT |
| `gnutls` 3.8.13 | `libgnutls.so.30` | `gnutls` | LGPL-2.1-or-later |
| `zlib-ng` (zlib compatible) | `libz.so.1` | `zlib.h` | Zlib |
| `libpng` | `libpng16.so.16` | `libpng16`, `png.h` | PNG Reference Library License v2 |
| `libjpeg-turbo` | `libjpeg.so.62`, `libturbojpeg.so.0` | `jpeglib.h`, `turbojpeg.h` | IJG and BSD-style |
| `libwebp` | `libwebp.so.7` and its companions | `webp` | BSD-style |
| `expat` | `libexpat.so.1` | `expat.h` | MIT |
| `librsvg` 2.62 | `librsvg-2.so.2` | `librsvg-2.0` | LGPL-2.1-or-later |
| `libical` | `libical.so.3`, `libicalss.so.3`, `libicalvcal.so.3` | `libical` | LGPL-2.1 or MPL-2.0 |
| `poppler` | `libpoppler.so.161`, `libpoppler-glib.so.8` | `poppler` | GPL-2.0 |
| `libarchive` 3.8.10 | `libarchive.so.13` | `archive.h`, `archive_entry.h` | BSD-2-Clause |
| `ncurses` | `libncursesw.so.6`, `libtinfo.so.6`, `libpanelw.so.6`, `libmenuw.so.6`, `libformw.so.6` | `ncurses.h`, `curses.h` | MIT-style |

## GemX's headers

Every header of GemX's own SDK, one line each. `tools/devkit.py` copies every `.h` file of `gem/lib/aes`,
`gem/lib/vdi`, `gem/lib/theme`, `gem/lib/sys`, `gem/lib/gemlib` and `lib/tos/include` flat into
`/System/GEM/include` (the first of a name wins, in that order), the `mint/` folders into
`/System/GEM/include/mint`, and `tools/gemlibs.py`'s headers (CF-Lib, WinDom, FlyDials, BGI, the profiles)
beside them. Headers marked **internal** are copied too but are GEM's own interfaces between its parts, not
calls for programs.

### The TOS layer: lib/tos/include

| Header | Installed as | What it declares |
|---|---|---|
| `osbind.h` | `/System/GEM/include/osbind.h` | GEMDOS, BIOS and XBIOS calls by their Atari names, over libtos's three entry points |
| `mintbind.h` | `/System/GEM/include/mintbind.h` | the GEMDOS extensions on FreeMiNT's numbers: folders, processes, ids, signals |
| `basepage.h` | `/System/GEM/include/basepage.h` | the 64-bit basepage libtos builds when a program starts |
| `gemerror.h` | `/System/GEM/include/gemerror.h` | the GEMDOS and BIOS error numbers (`EFILNF`, `EACCDN` ...) |
| `gemxsys.h` | `/System/GEM/include/gemxsys.h` | the system's own calls: version, the program's path, name and data folder (`ot_appdata`), the `.INF` reader |
| `conio.h` | `/System/GEM/include/conio.h` | Turbo C's console (`gotoxy`, `getch`, `textcolor` ...) on GemX's VT52 console |
| `linea.h` | `/System/GEM/include/linea.h` | Line-A graphics drawing straight on GEM's screen, for recompiled ST programs |
| `sound.h` | `/System/GEM/include/sound.h` | sound streams (8000-50066 Hz, 8 or 16 bits) on ALSA's default device |
| `xbsound.h` | `/System/GEM/include/xbsound.h` | the XBIOS sound engine shared by libtos and GEM68 |
| `falcon.h` | `/System/GEM/include/falcon.h` | the Falcon's sound calls by their lower-case names (`locksnd` ... `buffptr`) |
| `mint/cookie.h` | `/System/GEM/include/mint/cookie.h` | `Getcookie` and the cookie jar, as MiNTLib gives them |
| `mint/falcon.h` | `/System/GEM/include/mint/falcon.h` | MiNTLib's place for `<falcon.h>` (includes it) |

libtos's own headers stay in the tree and are not installed: `lib/tos/tos.h` (libtos's internal state),
`lib/tos/kbd.h` (the keyboard tables), `lib/tos/keyb_us.h` (the built-in US layout, EmuTOS's),
`lib/tos/casefold.h` (Unicode 15.1 simple case folding for the fallback name scan). `lib/st/stnote.S` is not a
header: it is the ELF note that marks an ST-mode program (2 GB address cap), linked in by `tools/gemx.py`'s
`program(st=...)`.

### The AES: gem/lib/aes

| Header | Installed as | What it declares |
|---|---|---|
| `aes.h` | `/System/GEM/include/aes.h` | the AES calls with GEM's names, numbers and argument orders; messages, object types and flags |
| `aesx_edit.h` | `/System/GEM/include/aesx_edit.h` | AESXCL's additions to the editor object (`edit_x_*`: one-line fields, selection, password character) |
| `aes_obfont.h` | `/System/GEM/include/aes_obfont.h` | an object's own font and colours, asked for as `objc_draw` draws (AESXCL's controls) |
| `aes_int.h` | `/System/GEM/include/aes_int.h` | **internal**: between libaes's files |
| `editint.h` | `/System/GEM/include/editint.h` | **internal**: the editor object's state, shared by libaes and GEM.PRG |
| `gemmenu.h` | `/System/GEM/include/gemmenu.h` | **internal**: a program's menu flattened into shared memory for GEM.PRG |
| `gemshm.h` | `/System/GEM/include/gemshm.h` | **internal**: GEM's shared state between GEM.PRG and each program's libaes and libvdi |
| `look.h` | `/System/GEM/include/look.h` | **internal**: the theme as GEM.PRG and libaes draw it |
| `objacc.h` | `/System/GEM/include/objacc.h` | **internal**: libaes's accessors to an object tree |
| `wframe.h` | `/System/GEM/include/wframe.h` | **internal**: a window frame's parts and their places (shared by GEM.PRG and `wind_calc`) |

### The VDI: gem/lib/vdi

| Header | Installed as | What it declares |
|---|---|---|
| `vdi.h` | `/System/GEM/include/vdi.h` | the VDI calls with GEM's names, numbers and argument orders |
| `codepages.h` | `/System/GEM/include/codepages.h` | the PC code pages' bytes 80h-FFh as Unicode (generated) |
| `gemvdi.h` | `/System/GEM/include/gemvdi.h` | **internal**: GEMVDI.PRG's shared state (what `ASSIGN.SYS` said) |
| `vdi_int.h` | `/System/GEM/include/vdi_int.h` | **internal**: between libvdi's files: the screen, a workstation |

### The theme, the system, gemlib

| Header | Installed as | What it declares |
|---|---|---|
| `theme/theme.h` | `/System/GEM/include/theme.h` | **internal**: the appearance theme as data (MIT) |
| `theme/boxdraw.h` | `/System/GEM/include/boxdraw.h` | **internal**: the theme's boxes drawn a rectangle at a time |
| `theme/tosbox.h` | `/System/GEM/include/tosbox.h` | **internal**: the TOS4 theme's box style |
| `sys/gemsys.h` | `/System/GEM/include/gemsys.h` | **internal**: GEM's transport: the server's socket, memfds, shared memory |
| `gemlib/gem.h` | `/System/GEM/include/gem.h` | gemlib's header: its names, types and `mt_` calls over `<aes.h>` and `<vdi.h>` (`-lgem`) |
| `gemlib/gemx.h` | `/System/GEM/include/gemx.h` | gemlib's name for the same; includes `<gem.h>` |
| `gemlib/mt_gem.h` | `/System/GEM/include/mt_gem.h` | gemlib's name for the same; includes `<gem.h>` |
| `gemlib/mt_gemx.h` | `/System/GEM/include/mt_gemx.h` | gemlib's name for the same; includes `<gem.h>` |
| `gemlib/compiler.h` | `/System/GEM/include/compiler.h` | MiNTLib's compiler words over `<sys/cdefs.h>` |
| `gemlib/portab.h` | `/System/GEM/include/portab.h` | the Atari and PC GEM portable types (`WORD`, `LONG` ...) |
| `gemlib/mint/osbind.h` | `/System/GEM/include/mint/osbind.h` | `<osbind.h>` with MiNTLib's types (`_DTA`, `_KEYTAB`) |
| `gemlib/mint/mintbind.h` | `/System/GEM/include/mint/mintbind.h` | `<mint/osbind.h>` and the FreeMiNT calls, as MiNTLib's programs include them |

### The GEM libraries and the compiler profiles

| Header | Installed as | What it declares |
|---|---|---|
| `gem/lib/bgi/graphics.h` | `/System/GEM/include/graphics.h` | Turbo C's BGI in a GEM window (`-lgraphics`) |
| `gem/lib/compat/purec.h` | `/System/GEM/include/compat/purec.h` | the Pure C profile, included ahead of every source: `__PUREC__`, `__TOS__`, `cdecl` and `pascal` empty |
| `gem/lib/compat/turboc.h` | `/System/GEM/include/compat/turboc.h` | the Turbo C profile: its keywords made empty, `__TURBOC__`, `random`, `randomize`, `max`, `min`, `stricmp`, `ltoa` ... |
| `gem/lib/compat/purec/tos.h` | `/System/GEM/include/compat/purec/tos.h` | Pure C's `<tos.h>`: GEMDOS, BIOS and XBIOS by Pure C's names |
| `gem/lib/compat/purec/ext.h` | `/System/GEM/include/compat/purec/ext.h` | Pure C's `<ext.h>`: `max`, `min`, case-blind compares, `delay`, `sleep` ... |
| `gem/lib/compat/purec/linea.h` | `/System/GEM/include/compat/purec/linea.h` | Pure C's `<linea.h>`: libtos's Line-A by Pure C's names |
| `gem/lib/compat/purec/string.h` | `/System/GEM/include/compat/purec/string.h` | the C library's `<string.h>` and Pure C's case-blind compares |
| (generated) | `/System/GEM/include/compat/purec/aes.h`, `vdi.h` | `<aes.h>` and `<vdi.h>` with Pure C's `int` bindings, made by `tools/gen-purec.py` |
| `third_party/cflib/cflib.h` | `/System/GEM/include/cflib.h` | CF-Lib's calls |
| `third_party/windom/include/windom.h` | `/System/GEM/include/windom.h` | WinDom's calls |
| `third_party/windom/include/mt_wndm.h` | `/System/GEM/include/mt_wndm.h` | WinDom's multithread-style (`mt_`) calls |
| `third_party/windom/include/av.h` | `/System/GEM/include/av.h` | the AV protocol's messages, WinDom's |
| `third_party/windom/include/scancode.h` | `/System/GEM/include/scancode.h` | key scan codes, WinDom's |
| `third_party/windom/include/windom/list.h` | `/System/GEM/include/windom/list.h` | WinDom's lists |
| `third_party/windom/include/windom/udlib.h` | `/System/GEM/include/windom/udlib.h` | WinDom's user-defined objects |
| `third_party/flydials/include/flydial/*.h` | `/System/GEM/include/flydial/` | FlyDials: `flydial.h`, `clip.h`, `evntevnt.h`, `fdlight.h`, `fontsel.h`, `listman.h`, `slid.h`, `textprn.h`, `vditool.h`, `wk.h`, `wndl.h` |

### AESXCL

Copied by `tools/aesxcl.py sdk` from AES-X's `aesxcl/` at the pinned commit into `/System/GEM/include/aesxcl`.

| Header | What it declares |
|---|---|
| `aesxcl.h` | AESXCL's C API: forms and controls as a tree of `AxControl`s, their properties and events |
| `aesxcl.hpp` | the VCL's classes as C++Builder has them, over the C API (properties need `-fdeclspec`) |
| `aesxcl_comp.hpp` | the components' C++ classes, generated; included by `aesxcl.hpp` |
| `vcl.h` | C++Builder's `<vcl.h>`, its pragmas and macros, over `aesxcl.hpp` |
| `xfm.h` | `.xfm` form files (Delphi's text form format): objects, properties, children |
| `tchar.h` | what a C++Builder project's main file takes from Windows: UTF-8 `char` text, `_tWinMain` |

### Not installed

| Header | What it is |
|---|---|
| `lib/pim/pim.h` | libpim's API (calendar, contacts, reminders as files under `~/.local/share/gemx/pim`); GemX's own applications compile against the tree's copy; the SDK on the machine does not have it |
| `lib/pim/pimint.h` | libpim's internal helpers |
| `gem/gdk/gdkgemx.h`, `gem/gdk/gdkprivate-gemx.h` | GDK's GEM backend, exported to libgtk only |
| `gem/gtk/gtkgemx.h` | GTK's side of GEM, between its files |
| `gem/wpe/wpe-display-gtk.h` | WPE views in GTK widgets, NetsurfWPE's |
| `recipes/netsurf/embed/nsembed.h` | libnsembed's host interface, NetSurf.prg's |
