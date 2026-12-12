# Other toolkits

GEM is the only display server on GemX: there is no X11 and no Wayland. Programs written for other toolkits run
because each toolkit was given a GEM back end, so that its windows are AES windows on GEM's screen. This chapter
covers what exists: GTK 3, SDL 3, the WPE WebKit web view, OpenGL ES through Mesa, video through mpv, and sound.
For a new GEM application, AESXCL is still the first choice ([Applications with AESXCL](#applications-with-aesxcl));
the toolkits here are for porting existing programs and for what AESXCL does not do (GL, a full web engine).

## How a toolkit gets a GEM window

Every back end does the same three things: it calls `appl_init` through `libaes` when the program opens its
display, it makes an AES window (`wind_create`, `wind_open`) for each toplevel window, and it asks the AES for events
(`evnt_multi`) from the toolkit's own main loop. Pixels reach the screen through the VDI, clipped to the window's
visible rectangles, so the other windows, the menu bar and the mouse pointer stay right.

So a toolkit program needs a GEM session, as any GEM program does. The Desktop recognises such a program by the
libraries it needs (`gem/desktop/appinfo.h`, `appinfo_gem`): one that needs `libaes`, `libgem`, `libgtk-3`,
`libaesxcl` or `libSDL3` is started under GEM; anything else runs in a Console window.

| Toolkit | The GEM side | What a program links | Its window |
|---|---|---|---|
| GTK 3 | `gem/gdk` (GDK's `gemx` back end), `gem/gtk` | `libgtk-3`, `libgdk-3` (pkg-config `gtk+-3.0`) | each `GtkWindow` an AES window |
| SDL 3 | `gem/sdl3/SDL_gemvideo.c` (SDL's `gem` video driver) | `-lSDL3` | each `SDL_Window` an AES window |
| SDL 2 programs | sdl2-compat over SDL 3 | `-lSDL2` | as SDL 3's |
| WPE WebKit | `gem/wpe` (the `gemx` WPEPlatform module) | `-lWPEWebKit-2.0` and GLib | each view an AES window, or a GTK widget |
| OpenGL ES (Mesa) | Mesa's `gemx` EGL platform, `gem/lib/aes/egl.c` | `-lEGL -lGLESv2 -laes` | a window surface on the program's own AES window |
| libmpv | none: the program draws mpv's frames | `-lmpv` | the program's (Movies: an AESXCL paint box) |

## GTK 3

GTK 3 runs on GEM through a GDK back end of GemX's own, `gemx` (`gem/gdk`), and a small part inside GTK
(`gem/gtk`) that joins GTK's habits to GEM's. `tools/pkg.py` builds GTK with that back end only, wired in by
`recipes/gtk3/gemx-backend.patch`: no X11, no Wayland, no Broadway. A GTK program needs no change.

What the GEM side does for a GTK program:

- **Windows.** Opening the display makes the program a GEM program (`appl_init`, then a VDI workstation); if the
  AES does not answer, GTK is told there is no display, as with any back end. The monitor's work area is the
  desktop below the menu bar.
- **The menu bar.** A window's `GtkMenuBar` is shown as the program's GEM menu bar at the top of the screen and
  hidden in the window (`gem/gtk/gtkgemx-menu.c`). The first title is the program's name
  (`g_get_application_name`), with its About item; the bar's titles follow, with accelerators written GEM's way
  (`^S`, `Shift+^F`). The bar shown is that of the program's last active window that has one.
- **Scrolling.** A window's main scrolled part gives its scroll bars to the AES window's own sliders
  (`gtkgemx-sliders.c`).
- **The clipboard.** GTK's clipboard and GEM's scrap folder are kept in step for text: a copy in a GTK program
  writes `SCRAP.TXT`, and a paste with nothing copied in the program reads it.
- **The theme twin.** Each AES theme names a GTK theme to wear with it (`gtk-theme = TOS-X4` in the theme), so GTK's
  widgets match GEM's frames. It is set when the display opens and again on `AP_THEME`, together with the text font
  the person chose in Settings. `GTK_THEME` in a program's environment overrides it for that program, as in any GTK.
- **Language.** On `AP_LANG`, `libaes` sets `LANG` and GTK's side calls `setlocale`. GTK's own words and a plain GTK
  program's gettext words are read at its start, so they follow at the program's next start.
- **Printing.** GTK's print operation uses GEM's print dialog and the VDI's printers, PDF file included
  (`gtkgemx-print.c`); GTK's page setup dialog and preview stay GTK's.

A GTK 3 program written the usual way works. Set the application name, because GEM shows it as the first title of
the menu bar:

```c
#include <gtk/gtk.h>

static void quit_activate(GtkMenuItem *item, gpointer data)
{
    gtk_main_quit();
}

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);
    g_set_application_name("Hello");

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "Hello");
    gtk_window_set_default_size(GTK_WINDOW(win), 320, 120);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *bar = gtk_menu_bar_new();          /* shown as GEM's menu bar */
    GtkWidget *file = gtk_menu_item_new_with_mnemonic("_File");
    GtkWidget *menu = gtk_menu_new();
    GtkWidget *quit = gtk_menu_item_new_with_mnemonic("_Quit");
    g_signal_connect(quit, "activate", G_CALLBACK(quit_activate), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), quit);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(file), menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), file);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), gtk_label_new("GTK 3 in a GEM window"), TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(win), box);
    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
```

GTK programs are built on the build host against the sysroot, with pkg-config's `gtk+-3.0` flags: that is how the
gates build `tests/gtk/gtkt.c` (`gtk_program` in `tests/qemu/gem0i.py`) and how `tools/pkg.py` builds the GTK
applications GemX carries (Geany, Gnumeric, AbiWord, Claws Mail). GemX's own disk has GTK's headers in
`/System/include` but not the pkg-config files, which the slot leaves out; see [Porting software](#porting-software)
for building a ported program. The example above is not compiled by the book's check, which has no GTK flags.

With `GTK_GEMX_MENU_TRACE` set, GTK's side of GEM prints `GTKGEM: ...` lines saying where it showed each menu title
and item and what was chosen, the way `AXTRACE` does for AESXCL; the gates read them.

## SDL 3

SDL 3 (`libSDL3.so.0`) has a video driver for GEM, `gem` (`gem/sdl3/SDL_gemvideo.c`), built into SDL as its
private driver, the first one SDL tries. SDL itself is not patched. An SDL window is an AES window whose work area
holds the window's pixels; keys, the shift keys and the mouse come from the AES's events. Full screen is the
program's own screen, the way a TOS game takes it: the screen and the mouse are held, and what was there is put
back afterwards. SDL's sound goes to ALSA.

SDL is built without OpenGL, OpenGL ES and Vulkan (`tools/pkg.py`'s `sdl3` recipe), so draw with SDL's renderer or
a surface; for GL, use EGL directly (below).

```c example c08_sdl3 SDL3
#include <SDL3/SDL.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        printf("sdl: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("SDL 3 on GemX", 480, 320, 0);
    SDL_Renderer *r = win ? SDL_CreateRenderer(win, NULL) : NULL;
    if (!r) {
        printf("sdl: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    for (int running = 1; running;) {
        SDL_Event e;
        while (SDL_PollEvent(&e))
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE))
                running = 0;
        SDL_FRect box = { 140, 100, 200, 120 };
        SDL_SetRenderDrawColor(r, 32, 48, 96, 255);
        SDL_RenderClear(r);
        SDL_SetRenderDrawColor(r, 240, 200, 40, 255);
        SDL_RenderFillRect(r, &box);
        SDL_RenderPresent(r);
        SDL_Delay(16);
    }
    SDL_DestroyRenderer(r);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
```

Build it with `cc -o sdlhello sdlhello.c -lSDL3`. A program written for SDL 2 links `-lSDL2`, whose library,
`libSDL2-2.0.so.0`, is sdl2-compat: SDL 2's API over SDL 3, and so over the same GEM driver. Hatari, the Atari
emulator GemX carries, runs this way. The gate gem0h runs SDL's own test programs under GEM (`tests/qemu/gem0h.py`).

## The web view

GemX has two web engines, and a program chooses by what it needs.

**NetSurf's engine** draws the system's web browser, NetSurf (`apps/netsurf`). It is `libnsembed.so.0`
(`tools/netsurf.py`), and `apps/netsurf/webview.c` puts its pages into an AESXCL paint box. It is NetSurf's own
and is not part of the SDK.

**WPE WebKit** (`libWPEWebKit-2.0.so.1`, WebKit 2.54) is a whole modern engine: JavaScript, media through
GStreamer, each web page in its own process inside WebKit's bubblewrap sandbox. GemX gives it a WPEPlatform module,
`gemx` (`gem/wpe/wpe-platform-gemx.c`, built by `tools/wpegem.py` into
`/System/lib/wpe-platform-2.0/modules/libwpe-platform-gemx.so`). WPE loads it as its default display, so each
`WebKitWebView` a program makes is a GEM window of its own, with no code for it in the program. The pages are drawn
by Skia on the CPU into shared memory and put on the window by `libaes`'s present call (`ot_egl_window_present`).
`tests/web/webwin.c` is a whole program: a view, a page loaded, its title and a JavaScript result printed; the gate
web0 runs it.

A GTK program that wants pages inside its own widgets, not in separate windows, uses the second display GemX
provides, `gem/wpe/wpe-display-gtk.c`: `wpe_gtk_display()` makes the program's display, `wpe_gtk_view_attach` puts a
view into a widget, and `wpe_gtk_view_draw` draws it in the widget's draw handler. NetsurfWPE (`netsurf-wpe`),
NetSurf's GTK front end with WebKit as its engine, is built this way. The header comment of `wpe-display-gtk.h`
shows the calls in order.

WPE programs, like GTK ones, are built on the build host against the sysroot (`tests/qemu/web0.py` builds
`webwin` with `-lWPEWebKit-2.0 -lgobject-2.0 -lglib-2.0` and WPE's include folders).

## OpenGL ES with Mesa

Mesa provides EGL and OpenGL ES 2 and 3 (`libEGL.so.1`, `libGLESv2.so.2`), and on x86-64 Vulkan too (X26a). On
x86-64 it is built on GemX's LLVM (`libLLVM.so.23.1`, in the base system) with these drivers (`tools/pkg.py`'s
`mesa` recipe):

| GPU | OpenGL ES | Vulkan |
|---|---|---|
| Intel, Broadwell and newer | iris | anv |
| Intel, GMA X3000 to Haswell | crocus | hasvk (Ivy Bridge and Haswell) |
| AMD, GCN and newer | radeonsi | radv |
| NVIDIA | nouveau | none yet: NVK is planned (X26b) |
| none, or not supported | llvmpipe (on the CPU) | lavapipe (on the CPU) |

zink (OpenGL over Vulkan) and softpipe are built too. The AMD drivers compile shaders with ACO alone, because
GemX's LLVM has no AMDGPU back end. The Raspberry Pis keep v3d and vc4 with softpipe, without LLVM or Vulkan.
Mesa's window system is GemX's own EGL platform, `gemx` (`recipes/mesa`), the only one built.

Vulkan goes through the loader, `libvulkan.so.1`; link with `-lvulkan`. Vulkan has no window system on GemX, so
use it for compute or render off screen and show the result yourself. `tests/gpu/vkcompute.c`, a compute shader
over a million values on lavapipe, is gl0's example.

A program opens its own AES window and gives its handle to EGL as the native window:
`eglCreateWindowSurface(dpy, conf, (EGLNativeWindowType)handle, NULL)`. Mesa renders each frame, and
`eglSwapBuffers` puts it on the window's visible rectangles through `libaes` (`gem/lib/aes/egl.c`), with the screen
held meanwhile so that nothing else is disturbed. The program keeps its own `evnt_multi` loop for the window's
messages.

```c example c08_gl EGL GLESv2 aes
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdio.h>
#include "aes.h"

int main(void)
{
    if (appl_init() < 0)
        return 1;
    short kind = NAME | CLOSER | MOVER, x, y, w, h;
    wind_calc(WC_BORDER, kind, 120, 80, 400, 300, &x, &y, &w, &h);
    short win = wind_create(kind, x, y, w, h);
    wind_set_str(win, WF_NAME, " GL in a GEM window ");
    wind_open(win, x, y, w, h);

    EGLDisplay dpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLint major, minor, n;
    static const EGLint cattrs[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                                     EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    static const EGLint ctxa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLConfig conf;
    if (!eglInitialize(dpy, &major, &minor) || !eglChooseConfig(dpy, cattrs, &conf, 1, &n) || n < 1)
        return 2;
    EGLSurface surf = eglCreateWindowSurface(dpy, conf, (EGLNativeWindowType)win, NULL);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLContext ctx = eglCreateContext(dpy, conf, EGL_NO_CONTEXT, ctxa);
    if (!eglMakeCurrent(dpy, surf, surf, ctx))
        return 3;
    printf("gl: EGL %d.%d, %s\n", major, minor, (const char *)glGetString(GL_RENDERER));

    for (int quit = 0, frame = 0; !quit; frame++) {
        short msg[8], mx, my, bt, ks, key, cl;
        int ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 20, &mx, &my, &bt, &ks,
                            &key, &cl);
        if ((ev & MU_MESAG) && msg[0] == WM_CLOSED && msg[3] == win)
            quit = 1;
        if ((ev & MU_MESAG) && msg[0] == WM_MOVED && msg[3] == win)
            wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        glClearColor((frame % 100) / 100.0f, 0.3f, 0.6f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        eglSwapBuffers(dpy, surf);
    }
    eglTerminate(dpy);
    wind_close(win);
    wind_delete(win);
    appl_exit();
    return 0;
}
```

Build it with `cc -o glhello glhello.c -lEGL -lGLESv2 -laes`. `tests/gpu/glwin.c`, the gate gl0's program, is the
fuller version: a lit cube, the window sized and fulled, timing. Without a window, EGL's surfaceless platform works
too (`tests/gpu/egltri.c`).

> In the sandbox ([Applications and bundles](#applications-and-bundles)) a bundle reaches the GPU's render nodes in
> `/dev/dri` whatever rights it asks for. A separate right for the GPU is planned (D42).

## Video

Video is FFmpeg (`libavcodec` and the rest) and mpv's library, `libmpv.so.2`, built without its own window system
(no GL, no EGL in mpv: `tools/pkg.py`'s `mpv` recipe). A program asks mpv for frames with its software render API
and draws them itself. This is what Movies does (`apps/movies/movies.c`), and its `start_mpv` and frame code are the
model to copy:

```c fragment c08_mpv mpv
#include <mpv/client.h>
#include <mpv/render.h>
#include <stddef.h>

/* mpv set up to hand its frames to the program (Movies' start_mpv) */
mpv_render_context *video_start(mpv_handle **out)
{
    mpv_handle *mpv = mpv_create();
    mpv_render_context *rc = NULL;
    if (!mpv)
        return NULL;
    mpv_set_option_string(mpv, "vo", "libmpv");
    mpv_set_option_string(mpv, "hwdec", "vaapi-copy");    /* the GPU decodes when it can */
    mpv_set_option_string(mpv, "ao", "alsa");
    mpv_set_option_string(mpv, "config", "no");
    mpv_set_option_string(mpv, "terminal", "no");
    if (mpv_initialize(mpv) < 0) {
        mpv_destroy(mpv);
        return NULL;
    }
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_SW },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    if (mpv_render_context_create(&rc, mpv, params) < 0) {
        mpv_destroy(mpv);
        return NULL;
    }
    *out = mpv;
    return rc;
}

/* the frame now, w x h pixels of 4 bytes into buf */
int video_frame(mpv_render_context *rc, void *buf, int w, int h)
{
    int size[2] = { w, h };
    size_t stride = (size_t)w * 4;
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_SW_SIZE, size },
        { MPV_RENDER_PARAM_SW_FORMAT, (void *)"bgr0" },
        { MPV_RENDER_PARAM_SW_STRIDE, &stride },
        { MPV_RENDER_PARAM_SW_POINTER, buf },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    return mpv_render_context_render(rc, params);
}
```

A file is then played with `mpv_command` (`"loadfile"`). mpv calls the update callback
(`mpv_render_context_set_update_callback`) from its own threads; set a flag there and draw from your main loop, as
Movies does from an AESXCL timer.

**Hardware decoding** is VA-API (`libva.so.2`). On x86-64 the driver is Intel's i965 (`i965_drv_video.so`, in
`/System/lib/dri`), for Intel GPUs of generations 4 to 9; on the Mac mini's HD 5000 it decodes H.264, MPEG-2, VC-1
and JPEG. With `hwdec` set to `vaapi-copy`, mpv decodes on the GPU when the driver can and copies the
frames back for the software renderer; otherwise FFmpeg decodes on the CPU, and the program does not notice. Other
GPUs' VA-API drivers are planned. GStreamer (with its VA-API plugin) is there too, for WebKit's media.

## Sound

Sound is ALSA. `alsa-lib`'s default device is `dmix` (`recipes/alsa-lib/default-dmix.patch`), which mixes every
program's streams, so there is no sound server and several programs can play at once. Pick by what you have:

| You want | Use | Link with |
|---|---|---|
| to play PCM samples simply | `<sound.h>`, libtos's streams over ALSA (`lib/tos/sound.c`) | `-ltos` |
| ALSA itself (a ported program) | `<alsa/asoundlib.h>`, the `default` device | `-lasound` |
| sound in an SDL program | SDL 3's audio (its ALSA driver) | `-lSDL3` |
| films and music files | libmpv (`ao` = `alsa`) | `-lmpv` |
| an Atari program's XBIOS sound | GEM68 and libtos's XBIOS sound engine (`<xbsound.h>`) | (the emulation's) |

`<sound.h>` is the simplest: `snd_open(rate, channels, bits)` opens a stream (8000 to 50066 Hz, 1 or 2 channels,
8-bit unsigned or 16-bit signed samples), `snd_write` queues samples and waits for room, `snd_drain` waits until
they have played, `snd_volume` sets the stream's own volume (0 to 256), and `snd_output` names the card.

```c example c08_sound tos
#include <math.h>
#include <sound.h>
#include <stdint.h>
#include <stdio.h>

int main(void)
{
    static int16_t buf[44100];                  /* one second, mono */
    int s = snd_open(44100, 1, 16);
    if (s < 0) {
        printf("no sound device\n");
        return 1;
    }
    for (int k = 0; k < 44100; k++)
        buf[k] = (int16_t)(8000 * sin(2 * M_PI * 440 * k / 44100.0));
    snd_write(s, buf, sizeof(buf));
    snd_drain(s);
    snd_close(s);
    return 0;
}
```

Build it with `cc -o beep beep.c -ltos -lm`. `tests/gem/sndt.c`, the gate snd0's program, plays two streams at once
and changes a stream's volume. [The TOS layer](#the-tos-layer) has more on libtos's sound and the XBIOS's.
