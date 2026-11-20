# wpegem.py - WPE WebKit on GEM (X10d; the NetBSD edition's N12b, N12b3): the platform module and NetsurfWPE
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\wpegem.py
#
#   libwpe-platform-gemx.so   gem/wpe/wpe-platform-gemx.c: the "gemx" WPEPlatform display, a GIO module
#                             WPEPlatform loads from /System/lib/wpe-platform-2.0/modules -- each WebKit view a
#                             GEM window of its own, over WPEPlatform's public API and libaes
#   netsurf-wpe               NetsurfWPE (D20): NetSurf's GTK 3 front end (tools/netsurf.py's, built again with
#                             NETSURF_WPE) on NetSurf's core, WPE WebKit as its engine (recipes/netsurf/wpe) and the
#                             WPE display for GTK programs (gem/wpe/wpe-display-gtk.c); NetSurf's resources shared
# Into out\gemx\wpe: lib/wpe-platform-2.0/modules, bin.  WPE WebKit itself is tools/pkg.py's (wpe).
import glob, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, nappgui, netsurf, pkg, sysroot  # noqa: E402

OUT = os.path.join(gemx.OUT, 'wpe')
OBJ = os.path.join(gemx.OBJ, 'wpe')
WPE = os.path.join(REPO, 'gem', 'wpe')
INC = os.path.join(sysroot.SYSROOT, 'usr', 'include')
# NetsurfWPE's own calls of NetSurf's engine interface: the program's definitions, exported so that the core's
# hotlist, history and page info reach them too (recipes/netsurf/wpe/nswpe.h)
NSWPE_EXPORTS = ('browser_window_*', 'local_history_*', 'download_context_*')


def die(msg):
    sys.exit('wpegem: ' + msg)


def wpe_flags():
    return ['-I' + os.path.join(INC, 'wpe-webkit-2.0'), '-I' + os.path.join(INC, 'wpe-webkit-2.0', 'wpe-platform'),
            '-I' + os.path.join(INC, 'libsoup-3.0')]


def module():
    gout = os.path.join(gemx.OUT, 'gem')
    fl = gemx.gem_flags() + wpe_flags() + netsurf.gtk('--cflags') + ['-std=gnu11', '-fPIC', '-fvisibility=hidden',
                                                                     '-DG_LOG_DOMAIN="WPEPlatformGemX"']
    objs = nappgui.compile_all([(os.path.join(WPE, 'wpe-platform-gemx.c'), fl)], os.path.join(OBJ, 'module'))
    mods = os.path.join(OUT, 'lib', 'wpe-platform-2.0', 'modules')
    os.makedirs(mods, exist_ok=True)
    so = os.path.join(mods, 'libwpe-platform-gemx.so')
    nappgui.link(['-shared', '-Wl,-soname,libwpe-platform-gemx.so', '-o', so] + objs +
                 ['-L' + gout, '-Wl,-rpath-link,' + gout, '-Wl,-rpath-link,' + os.path.join(gemx.OUT, 'tos'),
                  '-lWPEWebKit-2.0', '-lxkbcommon', '-lgio-2.0', '-lgobject-2.0', '-lglib-2.0', '-laes'],
                 'libwpe-platform-gemx.so')
    print('wpegem: lib/wpe-platform-2.0/modules/libwpe-platform-gemx.so (%d bytes)' % os.path.getsize(so))
    return so


def netsurf_wpe():
    root = pkg.unpack('netsurf')
    ns = os.path.join(root, 'netsurf')
    gen = os.path.join(netsurf.OBJ, 'gen')
    base, libinc, nsfl, gfl = netsurf.flags(root, gen)
    own = os.path.join(REPO, 'recipes', 'netsurf', 'wpe')
    fl = gfl + ['-DNETSURF_WPE', '-I' + own, '-I' + WPE] + wpe_flags()
    fe = nappgui.compile_all([(os.path.join(ns, 'frontends', 'gtk', f + '.c'), fl) for f in netsurf.NS_GTK],
                             os.path.join(OBJ, 'gtk'))
    mine = nappgui.compile_all([(f, fl) for f in sorted(glob.glob(os.path.join(own, '*.c')))] +
                               [(os.path.join(WPE, 'wpe-display-gtk.c'), fl)], os.path.join(OBJ, 'nswpe'))
    # every engine call the front end makes must be NetsurfWPE's: one left to libnetsurf would get NetSurf's window
    nm = os.path.join(hostw_llvm(), 'llvm-nm.exe')
    pats = tuple(p[:-1] for p in NSWPE_EXPORTS)
    defined, wanted = set(), set()
    for o in mine:
        defined |= set(l.split()[-1] for l in subprocess.run([nm, '-g', '--defined-only', o], capture_output=True,
                                                             text=True).stdout.splitlines() if l.strip())
    for o in fe:
        wanted |= set(l.split()[-1] for l in subprocess.run([nm, '-u', o], capture_output=True,
                                                            text=True).stdout.splitlines() if l.strip())
    missing = sorted(s for s in wanted if s.startswith(pats) and s not in defined)
    if missing:
        die('netsurf-wpe: the front end calls these, NetsurfWPE does not define them: %s' % ', '.join(missing))
    gout = os.path.join(gemx.OUT, 'gem')
    ld = os.path.join(netsurf.OUT, 'lib')
    exe = os.path.join(OUT, 'bin', 'netsurf-wpe')
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    nappgui.link(['-fPIE', '-pie', '-o', exe] + fe + mine + ['-Wl,--export-dynamic-symbol=' + p for p in NSWPE_EXPORTS] +
                 ['-L' + ld, '-L' + gout, '-Wl,-rpath-link,' + gout, '-Wl,-rpath-link,' + os.path.join(gemx.OUT, 'tos'), '-lnetsurf', '-lWPEWebKit-2.0', '-lsoup-3.0'] +
                 netsurf.gtk('--libs') + ['-lm'], 'netsurf-wpe')
    dyn = subprocess.run([nm, '-D', '--defined-only', exe], capture_output=True, text=True).stdout
    if ' browser_window_create' not in dyn:
        die('netsurf-wpe: browser_window_create is not exported')
    print('wpegem: bin/netsurf-wpe (%d bytes)' % os.path.getsize(exe))
    return exe


def hostw_llvm():
    import hostw
    return hostw.LLVM_MINGW


def build():
    module()
    netsurf_wpe()
    return OUT


if __name__ == '__main__':
    build()
