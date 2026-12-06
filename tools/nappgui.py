# nappgui.py - NAppGUI 1.6.3 over GEM's AES for GemX (X6; the bare-metal edition's C9b6b backend, the NetBSD edition's N8 build)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\nappgui.py [lib|nrc|demos|apps|all]
#
# NAppGUI (D13 of the NetBSD edition: THE modern C toolkit) is drawn by GEM itself, as in the bare-metal edition: its windows the AES's,
# its controls NappAES's (gem/lib/nappaes, libnappaes.so.0), its drawing cairo's on the VDI's screen.  GTK is
# no part of it (2026-11-17: NAppGUI over GTK dropped; GTK stays for GTK's own programs).  Its libraries are
# compiled here rather than by its CMake (whose resource compiler, nrc, would have to run on the build
# machine):
#   - nrc for Windows: NAppGUI's own sources (sewer, osbs, core, tools/nrc) with llvm-mingw, as its CMake
#     builds it for its host (host\bin\nrc.exe);
#   - libnappgui.so.1: its ten libraries and the bare-metal edition's AES backend (gem/nappgui: draw2d, osgui, osapp, put
#     in the source tree as <lib>/gemx, the folders their includes name) in one library, each library's
#     API exported (NAPPGUI_SHARED, NAPPGUI_BUILD_<LIB>_LIB), the rest hidden; sewer and osbs Linux's; the
#     patches in recipes/nappgui; its web view the backend's, on NetSurf's engine (libnsembed.so.0); its
#     headers in include/nappgui (draw2d/dprint.h, the backend's printing, among them);
#   - libpim.so.0 (lib/pim, X11d): Calendar's, Contacts' and Reminders' items, on libical;
#   - its demos hello and guihello (gate nap0);
#   - the applications in apps/ (Notepad: Scintilla 5.6.7 and Lexilla 5.5.4 on its own NAppGUI platform),
#     each a bundle Name.gbx with Name.prg, its NAME.inf and icon -- tools/userland.py puts them in
#     /System/GEM/Applications.
# Everything goes to out\gemx\nappgui: lib, include, demos, apps.
import concurrent.futures, glob, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, hostw, pkg  # noqa: E402

LIBS = ['sewer', 'osbs', 'core', 'geom2d', 'draw2d', 'osgui', 'gui', 'inet', 'osapp', 'encode']
OUT = os.path.join(gemx.OUT, 'nappgui')
OBJ = os.path.join(gemx.OBJ, 'nappgui')
NRC = os.path.join(hostw.HOST, 'bin', 'nrc.exe')
APPS = ['notepad', 'calendar', 'contacts', 'reminders', 'notes', 'preview', 'activity',  # (the rest: tools/axapps.py's)
        'archives', 'movies', 'music', 'netsurf']  # apps/NAME -> Name.gbx/Name.prg
NATURAL = {'netsurf': 'NetSurf'}            # (a name's own capitals)
# the documents each opens, its NAME.inf's types: the Desktop opens them with it (X11f0)
TYPES = {'notepad': '*.txt,*.md,*.c,*.h,*.cc,*.cpp,*.py,*.sh,*.inf,*.ini,*.conf,*.log,*.json,*.xml,*.css,*.js',
         'calendar': '*.ics', 'contacts': '*.vcf,*.vcard', 'netsurf': '*.html,*.htm,*.xhtml',
         'preview': '*.pdf,*.png,*.jpg,*.jpeg,*.gif,*.bmp,*.ico,*.tif,*.tiff,*.svg',
         'movies': '*.mp4,*.m4v,*.mkv,*.webm,*.mov,*.avi,*.mpg,*.mpeg,*.ogv,*.ts',     # (sound: Music's)
         'music': '*.mp3,*.flac,*.ogg,*.oga,*.opus,*.m4a,*.aac,*.wav,*.wma,*.aiff,*.aif',
         'archives': '*.zip,*.tar,*.tgz,*.tbz2,*.txz,*.gz,*.bz2,*.xz,*.lzma,*.7z,*.rar,*.cpio,*.iso,*.cab,*.lha,*.lzh,*.ar,*.deb'}
PIM_APPS = {'calendar', 'contacts', 'reminders'}  # (on libpim, X11d-e)
X6_APPS = ['notepad', 'netsurf']             # (X6's; the rest X11's, on its libraries: GEMX_PHASES)
NOTEPAD_LEXERS = ['LexCPP', 'LexMarkdown', 'LexPython', 'LexMake', 'LexProps', 'LexBash', 'LexBatch', 'LexDiff',
                  'LexAsm', 'LexNull']


def die(msg):
    sys.exit('nappgui: ' + msg)


def src():
    return os.path.join(pkg.unpack('nappgui'), 'src')


BACKEND = os.path.join(REPO, 'gem', 'nappgui')     # the bare-metal edition's backend over the AES: draw2d, osgui, osapp
BACKEND_LIBS = ('draw2d', 'osgui', 'osapp')


def backend(d):
    """the backend put in the source tree d as <lib>/gemx (its includes name those folders), dprint.h beside
    draw2d's headers; again each build, a file of it changed or not"""
    for l in BACKEND_LIBS:
        to = os.path.join(d, l, 'gemx')
        if os.path.isdir(to):
            hostw.rmtree(to)
        os.makedirs(to)
        for f in os.listdir(os.path.join(BACKEND, l)):
            if f == 'dprint.h':
                continue
            shutil.copy2(os.path.join(BACKEND, l, f), os.path.join(to, f))
    shutil.copy2(os.path.join(BACKEND, 'draw2d', 'dprint.h'), os.path.join(d, 'draw2d', 'dprint.h'))


def gem_cflags():
    """GEM's headers and cairo's, for the backend and the programs (<aes.h>, <vdi.h>, <nappaes.h>, <look.h>)"""
    return [f for f in gemx.gem_flags() if f.startswith('-I')] + ['-I' + os.path.join(REPO, 'gem', 'lib', 'nappaes')]


def gem_libs():
    gout = os.path.join(gemx.OUT, 'gem')
    return ['-L' + gout, '-L' + os.path.join(gemx.OUT, 'tos'), '-Wl,-rpath-link,' + gout,
            '-Wl,-rpath-link,' + os.path.join(gemx.OUT, 'tos')]


def compile_all(items, objdir):
    """items: (source, flags); C++ by its extension.  Each object once, newer than its source."""
    env = pkg.tool_env()
    os.makedirs(objdir, exist_ok=True)

    def one(it):
        s, fl = it
        # its folder and name, and a short hash of its whole path: the same name in two libraries
        # (NetSurf's utils/errors.c) two objects
        import hashlib
        tag = hashlib.sha1(os.path.abspath(s).encode()).hexdigest()[:6]
        o = os.path.join(objdir, os.path.basename(os.path.dirname(s)) + '_' + os.path.basename(s).rsplit('.', 1)[0] +
                         '_' + tag + '.o')
        cxx = s.endswith(('.cpp', '.cxx'))
        if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(s):
            return o, ''
        if cxx:                             # (a C standard in shared flags: GEM's gem_flags)
            fl = [f for f in fl if not f.startswith(('-std=gnu1', '-std=c1', '-std=gnu9', '-std=c9'))]
        cmd = env['CXX' if cxx else 'CC'].split() + env['CXXFLAGS' if cxx else 'CFLAGS'].split() + \
            (['-std=c++17'] if cxx else ['-std=gnu11']) + fl + ['-c', s, '-o', o]
        exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
        r = subprocess.run([exe] + cmd[1:], env=env, capture_output=True, text=True)
        return (o, '') if r.returncode == 0 else (s, r.stderr)
    objs = []
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        for o, err in ex.map(one, items):
            if err:
                die('%s:\n%s' % (o, err[-2500:]))
            objs.append(o)
    return objs


def link(args, what):
    env = pkg.tool_env()
    cmd = env['CXX'].split()
    exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
    r = subprocess.run([exe] + cmd[1:] + env['LDFLAGS'].split() + args, env=env, capture_output=True, text=True)
    if r.returncode:
        die('%s: the link failed:\n%s' % (what, r.stderr[-3000:]))


def nrc():
    """nrc.exe for the build machine (NAppGUI's Windows sources, llvm-mingw)"""
    d = src()
    od = os.path.join(hostw.HOST, 'obj', 'nrc')
    os.makedirs(od, exist_ok=True)
    fl = ['-I' + d, '-D_WINDOWS', '-DUNICODE', '-D_UNICODE', '-D_M_AMD64', '-DNDEBUG', '-O2', '-w']
    items = []
    for lib in ('sewer', 'osbs', 'core'):
        for sub in ('', 'win'):
            items += [(f, lib, sub) for f in sorted(glob.glob(os.path.join(d, lib, sub, '*.c')) +
                                                    glob.glob(os.path.join(d, lib, sub, '*.cpp')))]
    items += [(f, 'nrc', '') for f in sorted(glob.glob(os.path.join(os.path.dirname(d), 'tools', 'nrc', '*.c')))]

    def one(t):
        f, lib, sub = t
        o = os.path.join(od, lib + ('_' + sub if sub else '') + '_' + os.path.basename(f).rsplit('.', 1)[0] + '.o')
        cc = os.path.join(hostw.LLVM_MINGW, 'clang++.exe' if f.endswith('.cpp') else 'clang.exe')
        if not (os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(f)):
            r = subprocess.run([cc] + fl + ['-I' + os.path.join(d, lib), '-c', f, '-o', o], capture_output=True, text=True)
            if r.returncode:
                return f, r.stderr
        return o, ''
    objs = []
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        for o, err in ex.map(one, items):
            if err:
                die('nrc: %s:\n%s' % (o, err[-2000:]))
            objs.append(o)
    os.makedirs(os.path.dirname(NRC), exist_ok=True)
    r = subprocess.run([os.path.join(hostw.LLVM_MINGW, 'clang++.exe'), '-o', NRC] + objs +
                       ['-static', '-lws2_32', '-lshlwapi', '-lshell32', '-lole32', '-luuid', '-ladvapi32', '-luser32',
                        '-lwinmm'], capture_output=True, text=True)
    if r.returncode:
        die('nrc: the link failed:\n' + r.stderr[-3000:])
    print('nappgui: %s' % NRC)


def lib():
    """libnappgui.so.1 and its headers"""
    d = src()
    backend(d)
    gout = os.path.join(gemx.OUT, 'gem')
    if not os.path.exists(os.path.join(gout, 'libnappaes.so')):
        gemx.gem()
    base = ['-I' + d, '-D__GEMX__', '-D_GNU_SOURCE', '-DNAPPGUI_SHARED', '-DNDEBUG', '-fvisibility=hidden', '-w'] + \
        gem_cflags() + ['-I' + os.path.join(REPO, 'recipes', 'netsurf', 'embed')] + \
        ['-DNAPPGUI_BUILD_%s_LIB' % l.upper() for l in LIBS]
    items = []
    for l in LIBS:
        for sub in ('', 'unix', 'linux', 'gemx'):
            for f in sorted(glob.glob(os.path.join(d, l, sub, '*.c')) + glob.glob(os.path.join(d, l, sub, '*.cpp'))):
                if l == 'osbs' and sub == 'gemx':
                    continue                # (none: osbs is Linux's)
                items.append((f, base + ['-I' + os.path.join(d, l)] + (['-fno-exceptions'] if f.endswith('.cpp') else [])))
    objs = compile_all(items, os.path.join(OBJ, 'lib'))
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    so = os.path.join(ld, 'libnappgui.so.1')
    # its web view's engine, libnsembed.so.0, loaded when a program shows one (dlopen: no link to it)
    link(['-shared', '-Wl,-soname,libnappgui.so.1', '-Wl,--no-undefined', '-o', so] + objs + gem_libs() +
         ['-lnappaes', '-laes', '-lvdi', '-ltos', '-lcairo', '-lfreetype', '-lcurl', '-lm', '-pthread', '-ldl'],
         'libnappgui.so.1')
    shutil.copyfile(so, os.path.join(ld, 'libnappgui.so'))
    inc = os.path.join(OUT, 'include', 'nappgui')
    if os.path.isdir(inc):
        hostw.rmtree(inc)
    for l in LIBS + ['']:
        for f in glob.glob(os.path.join(d, l, '*.h')) + glob.glob(os.path.join(d, l, '*.h[a-z]*')):
            t = os.path.join(inc, l, os.path.basename(f)) if l else os.path.join(inc, os.path.basename(f))
            os.makedirs(os.path.dirname(t), exist_ok=True)
            shutil.copyfile(f, t)
    print('nappgui: libnappgui.so.1 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))


def pim():
    """libpim.so.0 (lib/pim, X11d1): the calendar's and the contacts' items as files, on libical; their
    CalDAV/CardDAV sync on libcurl and libxml2 (X11d4); its API alone exported (pim.h); pimsync beside it"""
    d = os.path.join(REPO, 'lib', 'pim')
    fl = ['-I' + d, '-fvisibility=hidden', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-format-truncation']
    fl += ['-I' + os.path.join(pkg.sysroot.SYSROOT, 'usr', 'include', 'libxml2')]
    objs = compile_all([(os.path.join(d, f), fl) for f in ('pim.c', 'vcard.c', 'todo.c', 'sync.c')],
                       os.path.join(OBJ, 'pim'))
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    so = os.path.join(ld, 'libpim.so.0')
    link(['-shared', '-Wl,-soname,libpim.so.0', '-Wl,--no-undefined', '-o', so] + objs + ['-lical', '-lcurl', '-lxml2'],
         'libpim.so.0')
    shutil.copyfile(so, os.path.join(ld, 'libpim.so'))
    # pimsync (X11d4): the sync from the command line, /System/bin/pimsync
    tool = compile_all([(os.path.join(d, 'pimsync.c'), ['-I' + d, '-O2', '-Wall'])], os.path.join(OBJ, 'pimsync'))
    link(['-fPIE', '-pie', '-o', os.path.join(ld, 'pimsync')] + tool + ['-L' + ld, '-lpim'], 'pimsync')
    print('nappgui: libpim.so.0 (%d bytes), pimsync' % os.path.getsize(so))
    return so


def program(name, srcs, exe, extra_inc=(), libs=(), packs_from=None, res_from=()):
    """a NAppGUI program: srcs ((path, extra flags) or paths) and its res/res_* folders made into C by nrc --
    packs_from (an app's folder with po/): its language packs first (tools/msgpo.py, D19); res_from: other
    folders whose res/res_* and po/ come with it (a module shared by programs: apps/pimui)"""
    import msgpo
    if not os.path.exists(NRC):
        nrc()
    src_dir = os.path.dirname(srcs[0] if isinstance(srcs[0], str) else srcs[0][0])
    gen = os.path.join(OBJ, name, 'res')
    os.makedirs(gen, exist_ok=True)
    items = [(s, []) if isinstance(s, str) else s for s in srcs]
    res = [(rd, packs_from) for rd in sorted(glob.glob(os.path.join(src_dir, 'res', 'res_*')))]
    for d in res_from:
        res += [(rd, d) for rd in sorted(glob.glob(os.path.join(d, 'res', 'res_*')))]
    for rd, pf in res:
        if not os.path.isdir(rd):
            continue
        c = os.path.join(gen, os.path.basename(rd) + '.c')
        if os.path.exists(c):
            os.remove(c)                    # (nrc fails a C file it finds up to date)
        what = msgpo.packs(rd, os.path.join(pf, 'po'), os.path.join(gen, 'src')) if pf else rd
        r = subprocess.run([NRC, '-dc', what, c], capture_output=True, text=True)
        if r.returncode or not os.path.exists(c):
            die('%s: nrc %s:\n%s' % (name, os.path.basename(rd), (r.stdout + r.stderr)[-1500:]))
        items.append((c, []))
    fl = ['-I' + os.path.join(OUT, 'include', 'nappgui'), '-I' + src_dir, '-I' + gen, '-D__GEMX__',
          '-DNAPPGUI_SHARED', '-DNDEBUG'] + gem_cflags() + list(extra_inc)
    objs = compile_all([(s, fl + e) for s, e in items], os.path.join(OBJ, name))
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    link(['-fPIE', '-pie', '-o', exe] + objs + ['-L' + os.path.join(OUT, 'lib'), '-lnappgui'] + list(libs) +
         gem_libs() + ['-lm'], name)
    print('nappgui: %s (%d bytes)' % (os.path.relpath(exe, OUT), os.path.getsize(exe)))
    return exe


def demos():
    """NAppGUI's own demos and the NetBSD edition's web-view test (tests/nappgui/webt), for gate nap0"""
    d = os.path.join(os.path.dirname(src()), 'demo')
    for demo in ('hello', 'guihello'):
        program(demo, sorted(glob.glob(os.path.join(d, demo, '*.c'))), os.path.join(OUT, 'demos', demo))
    t = os.path.join(REPO, 'tests', 'nappgui', 'webt')
    program('webt', sorted(glob.glob(os.path.join(t, '*.c'))), os.path.join(OUT, 'demos', 'webt'))


def apps(names=None):
    """the NAppGUI applications (NAMES, or all), apps/NAME as Name.gbx (Notepad: Scintilla and Lexilla beside it)"""
    gout = os.path.join(gemx.OUT, 'gem')
    if not os.path.exists(os.path.join(gout, 'libaes.so')):
        gemx.gem()
    out = os.path.join(OUT, 'apps')
    for name in names or APPS:
        d = os.path.join(REPO, 'apps', name)
        srcs = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith(('.c', '.cxx'))]
        extra_inc, libs = [], ['-L' + gout, '-L' + os.path.join(gemx.OUT, 'tos'), '-laes', '-lvdi', '-ltos']
        if name == 'notepad':
            sci, lex = pkg.unpack('scintilla'), pkg.unpack('lexilla')
            srcs += [(os.path.join(sci, 'src', f), ['-w']) for f in sorted(os.listdir(os.path.join(sci, 'src')))
                     if f.endswith('.cxx')]
            srcs += [(os.path.join(lex, 'lexlib', f), ['-w']) for f in sorted(os.listdir(os.path.join(lex, 'lexlib')))
                     if f.endswith('.cxx')]
            srcs += [(os.path.join(lex, 'lexers', l + '.cxx'), ['-w']) for l in NOTEPAD_LEXERS]
            extra_inc = ['-I' + os.path.join(sci, 'include'), '-I' + os.path.join(sci, 'src'),
                         '-I' + os.path.join(lex, 'include'), '-I' + os.path.join(lex, 'lexlib')]
            libs += ['-lcairo', '-lfreetype', '-lfontconfig']
        res_from = ()
        if name == 'preview':               # (Poppler's GLib side, X11f1; gdk-pixbuf's image loaders, no GTK)
            env = pkg.tool_env()
            r = subprocess.run([env['PKG_CONFIG'], '--cflags', '--libs', 'poppler-glib', 'gdk-pixbuf-2.0'], env=env,
                               capture_output=True, text=True)
            if r.returncode:
                die('preview: pkg-config poppler-glib gdk-pixbuf-2.0: ' + r.stderr)
            flags = r.stdout.split()
            extra_inc += [f for f in flags if f.startswith('-I')]
            libs += [f for f in flags if f.startswith(('-L', '-l'))]
        if name == 'archives':              # (libarchive, X11f4)
            libs += ['-larchive']
        if name == 'screenshot':            # (cairo's PNG files)
            libs += ['-lcairo']
        if name == 'movies':                # (libmpv, X11g)
            libs += ['-lmpv']
        if name == 'music':                 # (libmpv's sound; FFmpeg's libavformat for the songs' tags)
            libs += ['-lmpv', '-lavformat', '-lavutil']
        if name in PIM_APPS:
            if not os.path.exists(os.path.join(OUT, 'lib', 'libpim.so.0')):
                pim()
            ui = os.path.join(REPO, 'apps', 'pimui')     # (the accounts and the sync: shared, X11d4)
            srcs += [os.path.join(ui, 'pimui.c')]
            extra_inc = ['-I' + os.path.join(REPO, 'lib', 'pim'), '-I' + ui]
            libs += ['-lpim', '-pthread']
            res_from = (ui,)
        if name == 'netsurf':               # (NetSurf's engine, libnsembed.so.0: tools/netsurf.py, 2026-11-17)
            import netsurf
            if not os.path.exists(os.path.join(netsurf.OUT, 'lib', 'libnsembed.so.0')):
                netsurf.build()
            nl = os.path.join(netsurf.OUT, 'lib')
            extra_inc += ['-I' + os.path.join(netsurf.OUT, 'include'),
                          '-I' + os.path.join(REPO, 'recipes', 'netsurf', 'embed')]
            libs += ['-L' + nl, '-Wl,-rpath-link,' + nl, '-l:libnsembed.so.0', '-lcairo']
        nat = NATURAL.get(name, name.capitalize())      # natural names (the user's decision, 2026-11-13)
        b = os.path.join(out, nat + '.gbx')
        program(name, srcs, os.path.join(b, nat + '.prg'),
                extra_inc=gemx.gem_flags() + extra_inc + ['-I' + d, '-I' + os.path.join(gemx.GEM, 'desktop'),
                                                          '-Wno-format-truncation', '-Wno-implicit-fallthrough',
                                                          '-Wno-char-subscripts'],
                libs=libs, packs_from=d, res_from=res_from)
        if os.path.exists(os.path.join(d, 'icon.txt')):
            gemx.system_bundle(b, 'org.gemx.' + name, nat, os.path.join(d, 'icon.txt'), TYPES.get(name, ''))
    return out


def main(argv):
    what = argv[0] if argv else 'all'
    steps = {'nrc': nrc, 'lib': lib, 'pim': pim, 'demos': demos, 'apps': apps}
    if what == 'all':
        for s in ('lib', 'pim', 'demos', 'apps'):
            steps[s]()
    elif what in steps:
        steps[what]()
    else:
        die('usage: nappgui.py [lib|nrc|pim|demos|apps|all]')


if __name__ == '__main__':
    main(sys.argv[1:])
