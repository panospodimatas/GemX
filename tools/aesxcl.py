# aesxcl.py - AESXCL for GemX (X22a, D49): AES-X's components -- the VCL's controls as AES objects -- over
# GemX's libaes, libvdi and libtos
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\aesxcl.py [lib|code|sdk|gx|demos|all]
#   py -I tools\aesxcl.py aes          libaes.so.0 of this tree alone, beside the build (AESXCL_BUILD's check)
#
# AES-X (github.com/panospodimatas/AES-X, its aesxcl/) at the commit COMMIT pins, taken from a
# clone of it (AESXCL_REPO, default ClaudeSpace\AES-X) by git archive, so the clone's state does not
# matter; AESXCL_TREE instead builds a working folder as it is (AES-X's own work, unpinned).
#   - libaesxcl.so.0: AESXCL's C (aesxcl/*.c, but the Windows files *_win.c and TCodeEdit's), its descriptors
#     (ncomp/) and form files (form/), and its C++Builder layer
#     (cpp/*.cpp: libc++); GemX's side of it is ax_*_gemx.c (the scrap folder, FreeType's text) and AP_LANG,
#     AP_THEME in its loop;
#   - libaxcode.so.0 (AES-X's A7c): TCodeEdit, Scintilla drawn by AESXCL in the control -- ax_code.c,
#     ax_code_ot.c and its C++ (ax_code_sci.cxx, ax_code_plat.cxx: cairo, fontconfig; ax_code_lex.cxx), with
#     Scintilla 5.6.7's and Lexilla 5.5.4's sources as Notepad takes them (tools/axnotepad.py: GemX's packages);
#     only a program with a TCodeEdit has it (axcode.h; aesxcl-cc's -laxcode as needed);
#   - the SDK (/System/GEM/include/aesxcl, -laesxcl): aesxcl.h, aesxcl.hpp, aesxcl_comp.hpp, vcl.h, xfm.h,
#     tchar.h (a C++Builder project's), axcode.h (TCodeEdit); bin/aesxcl-cc and aesxcl-c++, cc and c++
#     with them;
#   - its demos (aesxcl/demo: FORM1.PRG, LISTS.PRG, LAYOUT.PRG ..., the C++Builder project demo/cpp as
#     CPPDEMO.PRG; CODE.PRG, TCodeEdit's) for the gate ax0, each run with AXTRACE=1: "AESXCL: form ...", "AESXCL: control ..." lines
#     (aesxcl/ax_trace.c, AES-X's doc/a7-plan.md).
# The AES's additions AESXCL uses are in gem/lib/aes (the editor object's edit_x_* in aesx_edit.h, an object's
# own font and colours in aes_obfont.h, children drawn within their parent): libaes.so.0 from tools/gemx.py gem.
# Everything goes to out\gemx\aesxcl (lib, include, bin, demos), or to AESXCL_BUILD's out and obj (a build apart:
# AES-X's own, which writes nothing of GemX's; 'aes' there gives it this tree's libaes to link with).
import importlib.util
import hashlib, os, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, hostw, pkg  # noqa: E402

COMMIT = 'e6db97019dbc9cc0b81c73d1081fb49de2f41edd'  # AES-X's commit (branch a3: gxBasic's VB6 events, the
# members every control has and each one's own, controls made while the program runs, the rest of VB6's language,
# its Dictionary, FileSystemObject, RegExp, JSON, XML, HTTP, Winsock, Database over SQLite and Printer, its Data
# control, bound controls, MDI and user controls, AESXCL's for them (printing: ax_print.c, ax_print_gemx.c by the
# VDI; MDI: ax_mdi.c), every control's OnResize, gxPascal's groups 3-4, Sockets, HTTP client, Windows, Messages, XML,
# SQLDB, FPCUnit, fpimage, fppdf and Printers units, Delphi's tree and list items, data controls, frames, data modules,
# actions, small controls, everyday properties, inherited forms, TCodeEdit, panels, resources and Registry, its newer
# units (IOUtils, JSON, Hash, Zip, Threading ...), client datasets, the database servers' connections (their clients and
# ALSA loaded at run time), task dialogs, media player, GIFs and charts (ax_more.c, ax_scroll.c, ax_link.c, ax_media.c,
# ax_taskdlg.c, undo: ax_undo.c; ax_tray.c: no icon on GemX, its calls answer 0), a form's status bar in the window's
# frame (GEM.PRG's WF_STATUSBAR), zlib-ng in libnprt.a, SQLite in libgxrt.a, the indexed members set by name)
AX_REPO = os.environ.get('AESXCL_REPO', os.path.join(os.path.expanduser('~'), 'ClaudeSpace', 'AES-X'))
BUILD = os.environ.get('AESXCL_BUILD')
OUT = os.path.join(BUILD, 'out') if BUILD else os.path.join(gemx.OUT, 'aesxcl')
OBJ = os.path.join(BUILD, 'obj') if BUILD else os.path.join(gemx.OBJ, 'aesxcl')
GEM_OUT = os.path.join(gemx.OUT, 'gem')         # libaes, libvdi (tools/gemx.py gem)
TOS_OUT = os.path.join(gemx.OUT, 'tos')
OWN_GEM = os.path.join(OUT, 'gem')              # 'aes': this tree's libaes for a build apart
CODE = ('ax_code.c', 'ax_code_ot.c')            # TCodeEdit's C: libaxcode.so.0 (code())
CODE_CXX = ('ax_code_sci.cxx', 'ax_code_plat.cxx', 'ax_code_lex.cxx')
CODE_LEXERS = ('LexCPP', 'LexPascal', 'LexVB', 'LexNull')    # (ax_code_lex.cxx's: the languages ax_code.c colours)
SKIP = CODE
HEADERS = ('aesxcl.h', 'aesxcl.hpp', 'aesxcl_comp.hpp', 'vcl.h', 'form/xfm.h', 'posix/tchar.h', 'axcode.h')
DEMOS = ('form1', 'lists', 'layout', 'views', 'tools', 'bars', 'dates', 'canvas', 'paint', 'fonts', 'rsc', 'desc',
         'lang', 'print', 'order')
WARN = ['-Wall', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-unused-function', '-Wno-missing-field-initializers',
        '-Wno-unused-variable', '-Wno-unused-but-set-variable', '-Wno-format-truncation']


def say(s):
    print('aesxcl: ' + s)
    sys.stdout.flush()


def die(s):
    sys.exit('aesxcl: ' + s)


def source():
    """AES-X's aesxcl/: the pinned commit's (a fresh copy in obj\\src), or AESXCL_TREE's as it is"""
    tree = os.environ.get('AESXCL_TREE')
    if tree:
        say('AES-X from %s (unpinned)' % tree)
        return os.path.join(tree, 'aesxcl')
    src = os.path.join(OBJ, 'src')
    stamp = os.path.join(src, '.commit')
    parts = ['aesxcl', 'lang/src', 'gx', 'lang/tests/bgiwin', 'sdk/share/colors']
    want = ' '.join([COMMIT] + parts)       # (the commit and what was taken: a copy of aesxcl/ alone is taken again)
    if os.path.exists(stamp) and open(stamp).read().strip() == want:
        return os.path.join(src, 'aesxcl')
    if os.path.isdir(src):
        hostw.rmtree(src)
    os.makedirs(src)
    tar = os.path.join(OBJ, 'aesxcl-src.tar')
    r = subprocess.run(['git', '-C', AX_REPO, 'archive', '--format=tar', '-o', tar, COMMIT] + parts,
                       capture_output=True, text=True)
    if r.returncode:
        die('git archive %s of %s: %s (AESXCL_REPO: a clone of AES-X)' % (COMMIT, AX_REPO, r.stderr.strip()))
    with tarfile.open(tar) as t:
        t.extractall(src, filter='data')
    os.remove(tar)
    open(stamp, 'w').write(want + '\n')
    say('AES-X %s' % COMMIT[:12])
    return os.path.join(src, 'aesxcl')


def colors():
    """B14b: the colour schemes AES-X ships (sdk/share/colors/NAME.colors, its B14a), the pinned commit's: their paths,
    for /System/GEM/share/colors"""
    d = os.path.join(os.path.dirname(source()), 'sdk', 'share', 'colors')
    return [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.colors')]


def built_from():
    """what OUT's files are to be built from: the pinned commit, or AESXCL_TREE's folder (unpinned: built once); and
    GemX's theme.h, which AESXCL compiles against (B14b: its colors and THEME_HAS_COLORS, ax_colors_theme's)"""
    tree = os.environ.get('AESXCL_TREE')
    theme = open(os.path.join(gemx.GEM, 'lib', 'theme', 'theme.h'), 'rb').read().replace(b'\r\n', b'\n')
    return ('tree ' + os.path.abspath(tree) if tree else COMMIT) + ' theme.h ' + hashlib.sha1(theme).hexdigest()[:12]


def mark(part):
    """OUT's part (lib, code, sdk, gx) built from built_from(): OUT\\.built-PART"""
    open(os.path.join(OUT, '.built-' + part), 'w').write(built_from() + '\n')


def fresh(part, path):
    """OUT's part there and built from built_from() (a part without its mark: built before the marks, again)"""
    m = os.path.join(OUT, '.built-' + part)
    return os.path.exists(path) and os.path.exists(m) and open(m).read().strip() == built_from()


def current():
    """libaesxcl.so.0, libaxcode.so.0 (linked to it) and the SDK as COMMIT's: each part built again when missing or
    built from another commit (X27h: built only when missing, each architecture's out kept an older AES-X's -- RISC-V
    64's had no ax_form_scrollbar for Preview)"""
    built = False
    if not fresh('lib', os.path.join(OUT, 'lib', 'libaesxcl.so.0')):
        lib()
        built = True
    if built or not fresh('code', os.path.join(OUT, 'lib', 'libaxcode.so.0')):
        code()
    if not fresh('sdk', os.path.join(OUT, 'include', 'aesxcl', 'aesxcl.h')):
        sdk()


def gem_libs():
    """where libaes.so and libvdi.so are: this tree's own ('aes') first, then tools/gemx.py's"""
    for d in (OWN_GEM, GEM_OUT):
        if os.path.exists(os.path.join(d, 'libaes.so')):
            return d
    die('no libaes.so (py -I tools\\gemx.py gem)')


def link_dirs():
    g = gem_libs()
    return ['-L' + g, '-L' + GEM_OUT, '-L' + TOS_OUT, '-Wl,-rpath-link,' + g, '-Wl,-rpath-link,' + GEM_OUT,
            '-Wl,-rpath-link,' + TOS_OUT]


def aes():
    """libaes.so.0 of this tree's gem/lib/aes (with AESXCL's additions), beside a build apart: AES-X's
    check that libaesxcl links against the AES it will have, before tools/gemx.py gem makes the real one"""
    if not BUILD:
        die("'aes' is for a build apart (AESXCL_BUILD); GemX's own libaes is tools/gemx.py gem's")
    env = pkg.tool_env()
    if not os.path.exists(os.path.join(GEM_OUT, 'libvdi.so')):
        die('no libvdi.so (py -I tools\\gemx.py gem)')
    objs = gemx.compile_all(env, [os.path.join(gemx.GEM, *s.split('/')) for s in gemx.AES_SRC],
                            os.path.join(OBJ, 'libaes'), ['-fPIC'] + gemx.gem_flags())
    os.makedirs(OWN_GEM, exist_ok=True)
    so = os.path.join(OWN_GEM, 'libaes.so.0')
    gemx.cc(env, ['-shared', '-Wl,-soname,libaes.so.0', '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs +
            ['-L' + GEM_OUT, '-L' + TOS_OUT, '-lvdi', '-ltos', '-lcairo', '-lm', '-o', so], 'linking libaes.so.0')
    shutil.copyfile(so, os.path.join(OWN_GEM, 'libaes.so'))
    say('libaes.so.0 of this tree (%d bytes) in %s' % (os.path.getsize(so), OWN_GEM))


def flags(ax):
    return gemx.gem_flags() + WARN + ['-I' + ax, '-I' + os.path.join(ax, 'form'), '-I' + os.path.join(ax, 'ncomp')]


def lib():
    """libaesxcl.so.0 and its link name"""
    env = pkg.tool_env()
    ax = source()
    obj = os.path.join(OBJ, 'lib')
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    fl = flags(ax)
    objs = []
    srcs = [os.path.join(ax, f) for f in sorted(os.listdir(ax))
            if f.endswith('.c') and not f.endswith('_win.c') and f not in SKIP]
    srcs += [os.path.join(ax, d, f) for d in ('ncomp', 'form') for f in sorted(os.listdir(os.path.join(ax, d)))
             if f.endswith('.c')]
    for s in srcs:
        o = os.path.join(obj, os.path.relpath(s, ax).replace(os.sep, '_')[:-2] + '.o')
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIC'] + fl + ['-c', s, '-o', o], 'aesxcl/' + os.path.relpath(s, ax))
        objs.append(o)
    cxx = env['CXX'].split()
    cxxfl = env['CXXFLAGS'].split() + ['-fPIC', '-std=c++17', '-fdeclspec', '-Wall', '-Wno-unknown-pragmas'] + \
        [f for f in gemx.gem_flags() if f.startswith('-I') or f.startswith('-D')] + ['-I' + ax]
    for f in sorted(os.listdir(os.path.join(ax, 'cpp'))):
        if f.endswith('.cpp'):
            o = os.path.join(obj, 'cpp_' + f[:-4] + '.o')
            run(env, cxx + cxxfl + ['-c', os.path.join(ax, 'cpp', f), '-o', o], 'aesxcl/cpp/' + f)
            objs.append(o)
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    so = os.path.join(ld, 'libaesxcl.so.0')
    rsp = os.path.join(OBJ, 'libaesxcl.rsp')   # (past Windows' 32 KB command line)
    open(rsp, 'w', encoding='utf-8').write('\n'.join('"%s"' % o.replace(os.sep, '/') for o in objs) + '\n')
    run(env, cxx + env['LDFLAGS'].split() + ['-shared', '-Wl,-soname,libaesxcl.so.0', '-Wl,--no-undefined', '@' + rsp] +
        link_dirs() + ['-laes', '-lvdi', '-ltos', '-lfreetype', '-lm', '-o', so], 'linking libaesxcl.so.0')
    shutil.copyfile(so, os.path.join(ld, 'libaesxcl.so'))
    mark('lib')
    say('libaesxcl.so.0 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))
    return so


def code():
    """libaxcode.so.0 (TCodeEdit) and its link name: AES-X's files and Scintilla's and Lexilla's (as Notepad's,
    their objects kept between builds: upstream's sources do not change)"""
    import axnotepad
    env = pkg.tool_env()
    ax = source()
    if not all(os.path.exists(os.path.join(ax, f)) for f in CODE + CODE_CXX):
        die('no TCodeEdit for GemX in %s (AES-X before A7c)' % ax)
    if not os.path.exists(os.path.join(OUT, 'lib', 'libaesxcl.so')):
        lib()
    obj = os.path.join(OBJ, 'code')
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    sci, lex = axnotepad.sources()
    inc = axnotepad.includes()
    objs = []
    for f in CODE:
        o = os.path.join(obj, f[:-2] + '.o')
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIC'] + flags(ax) + inc + ['-c', os.path.join(ax, f), '-o', o],
                'aesxcl/' + f)
        objs.append(o)
    fl = axnotepad._cxx_flags(env['CFLAGS'].split() + ['-fPIC'] + gemx.gem_flags()) + ['-I' + ax] + inc
    own, said = axnotepad.compile_cxx(env, [(os.path.join(ax, f), fl + axnotepad.CXXWARN) for f in CODE_CXX], obj, False)
    for w in said:
        print(w)
    upstream = [os.path.join(sci, 'src', f) for f in sorted(os.listdir(os.path.join(sci, 'src'))) if f.endswith('.cxx')]
    upstream += [os.path.join(lex, 'lexlib', f) for f in sorted(os.listdir(os.path.join(lex, 'lexlib')))
                 if f.endswith('.cxx')]
    upstream += [os.path.join(lex, 'lexers', l + '.cxx') for l in CODE_LEXERS]
    up, _ = axnotepad.compile_cxx(env, [(s, fl + ['-w']) for s in upstream], os.path.join(OBJ, 'code-scintilla'), True)
    objs += own + up
    ld = os.path.join(OUT, 'lib')
    so = os.path.join(ld, 'libaxcode.so.0')
    rsp = os.path.join(OBJ, 'libaxcode.rsp')
    open(rsp, 'w', encoding='utf-8').write('\n'.join('"%s"' % o.replace(os.sep, '/') for o in objs) + '\n')
    run(env, env['CXX'].split() + env['LDFLAGS'].split() + ['-shared', '-Wl,-soname,libaxcode.so.0', '-Wl,--no-undefined',
                                                         '@' + rsp, '-L' + ld, '-Wl,-rpath-link,' + ld] +
        link_dirs() + ['-laesxcl', '-laes', '-lvdi', '-ltos', '-lcairo', '-lfontconfig', '-lfreetype', '-lm', '-o', so],
        'linking libaxcode.so.0')
    shutil.copyfile(so, os.path.join(ld, 'libaxcode.so'))
    mark('code')
    say('libaxcode.so.0 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))
    return so


def run(env, args, what):
    if subprocess.run([shutil.which(args[0], path=env['PATH'])] + args[1:], env=env).returncode:
        die(what + ' failed')


CC_SH = '''#!/bin/sh
# %s: %s with AESXCL (AES-X's components, the VCL's controls as AES objects; tools/aesxcl.py)
exec %s %s-I/System/GEM/include/aesxcl "$@" -Wl,--as-needed -laxcode -Wl,--no-as-needed -laesxcl -laes -lvdi -ltos
'''


def sdk():
    """the headers (include/aesxcl) and the commands (bin/aesxcl-cc, aesxcl-c++)"""
    ax = source()
    inc = os.path.join(OUT, 'include', 'aesxcl')
    if os.path.isdir(inc):
        hostw.rmtree(inc)
    os.makedirs(inc)
    for h in HEADERS:
        shutil.copyfile(os.path.join(ax, *h.split('/')), os.path.join(inc, os.path.basename(h)))
    bd = os.path.join(OUT, 'bin')
    os.makedirs(bd, exist_ok=True)
    for name, cc, extra in (('aesxcl-cc', 'cc', ''), ('aesxcl-c++', 'c++', '-std=c++17 -fdeclspec ')):
        open(os.path.join(bd, name), 'w', encoding='utf-8', newline='\n').write(CC_SH % (name, cc, cc, extra))
    mark('sdk')
    say('SDK: %d headers, aesxcl-cc, aesxcl-c++' % len(HEADERS))


def demos():
    """AESXCL's demos, GEM programs (demos/NAME.PRG), and the C++Builder project as CPPDEMO.PRG with its form beside it"""
    env = pkg.tool_env()
    ax = source()
    if not os.path.exists(os.path.join(OUT, 'lib', 'libaesxcl.so')):
        lib()
    dd = os.path.join(OUT, 'demos')
    if os.path.isdir(dd):
        hostw.rmtree(dd)
    os.makedirs(dd)
    links = ['-L' + os.path.join(OUT, 'lib'), '-Wl,-rpath-link,' + os.path.join(OUT, 'lib')] + link_dirs()
    fl = flags(ax)
    for name in DEMOS:
        say(name)
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIE', '-pie'] + env['LDFLAGS'].split() + fl +
                [os.path.join(ax, 'demo', name + '.c')] + links + ['-laesxcl', '-laes', '-lvdi', '-ltos', '-lm',
                                                                    '-o', os.path.join(dd, name.upper() + '.PRG')], name)
    shutil.copytree(os.path.join(ax, 'demo', 'lang'), os.path.join(dd, 'lang'))
    cxx = env['CXX'].split()
    cpp = os.path.join(ax, 'demo', 'cpp')
    say('cppdemo')
    run(env, cxx + env['CXXFLAGS'].split() + ['-fPIE', '-pie', '-std=c++17', '-fdeclspec'] + env['LDFLAGS'].split() +
        [f for f in gemx.gem_flags() if f.startswith('-I') or f.startswith('-D')] + ['-I' + ax, '-I' + os.path.join(ax, 'posix')] +
        [os.path.join(cpp, f) for f in sorted(os.listdir(cpp)) if f.endswith('.cpp')] + links +
        ['-laesxcl', '-laes', '-lvdi', '-ltos', '-o', os.path.join(dd, 'CPPDEMO.PRG')], 'cppdemo')
    for f in os.listdir(cpp):
        if f.endswith('.dfm'):
            shutil.copyfile(os.path.join(cpp, f), os.path.join(dd, f))
    if os.path.exists(os.path.join(OUT, 'lib', 'libaxcode.so')):    # TCodeEdit's (code())
        say('code')
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIE', '-pie'] + env['LDFLAGS'].split() + fl +
                [os.path.join(ax, 'demo', 'code.c')] + links + ['-laxcode', '-laesxcl', '-laes', '-lvdi', '-ltos', '-lm',
                                                             '-o', os.path.join(dd, 'CODE.PRG')], 'code')
    # (AES-X A11 G5) WINKEYS.PRG: the BGI's window -- a C program with graphics.h and libbgi.a (gx()) -- played by ax0's
    # case bgi-window
    winkeys = os.path.join(os.path.dirname(ax), 'lang', 'tests', 'bgiwin', 'winkeys.c')
    if os.path.exists(winkeys):
        if not os.path.exists(os.path.join(OUT, 'lib', 'libbgi.a')):
            gx()
        say('winkeys')
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIE', '-pie'] + env['LDFLAGS'].split() + fl +
                ['-I' + os.path.join(OUT, 'include'), winkeys] + links + ['-lbgi', '-laes', '-lvdi', '-ltos', '-lm',
                                                                          '-o', os.path.join(dd, 'WINKEYS.PRG')], 'winkeys')


# (AES-X A11 G3) gxBasic's and gxPascal's run times and forms, static libraries a Basic or Pascal program for GemX links
# with (AESBuilder's gemx-x64, B11): AES-X's lang/src and gx/ at the same commit, as its linux\cross.py makes them for
# Linux and the BSDs
GX_LIBS = (('gxrt', ['lang/src/gxrt']), ('nprt', ['lang/src/nprt']), ('bgi', ['lang/src/bgi']), ('gx', ['gx']),
           ('gxbasic', ['gx/basic', 'lang/src/ncomp/ncdialog.c']), ('gxpgui', ['gx/pascal']))
GX_HEADERS = (('gxrt', ['lang/src/gxrt/gxrt.h', 'lang/src/gxrt/gxrt.inl']), ('nprt', ['lang/src/nprt/nprt.h']),
              ('osapp', ['gx/include/osapp/osmain.h']),
              ('ncomp', ['aesxcl/ncomp/ncomp.h', 'aesxcl/ncomp/ncompc.h', 'gx/include/ncomp/ncomprt.h']),
              ('', ['lang/src/bgi/graphics.h']))


def third(top):
    """the C libraries libnprt.a carries, AES-X's own list of them (lang/src/third/third.py): [(name, sources, flags)]"""
    spec = importlib.util.spec_from_file_location('third', os.path.join(top, 'lang', 'src', 'third', 'third.py'))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m.groups('linux')                # (GemX's kit too)


def gx():
    """lib/libgxrt.a, libnprt.a, libbgi.a, libgx.a, libgxbasic.a, libgxpgui.a and their headers (include/gxrt, nprt,
    osapp, ncomp, graphics.h): gxbasic's and gxpascal's C -- made on Windows with -T gemx-x64 -- compiled with them"""
    env = pkg.tool_env()
    ax = source()
    top = os.path.dirname(ax)
    # (-fPIC: in a PIE; -ffp-contract=off: no fused a*b+c, a real's result as on Windows and the other targets)
    fl = env['CFLAGS'].split() + ['-fPIC', '-std=gnu11', '-fwrapv', '-ffp-contract=off', '-w'] + gemx.gem_flags() + \
        ['-I' + os.path.join(top, 'lang', 'src'), '-I' + os.path.join(top, 'gx', 'include'), '-I' + ax,
         '-I' + os.path.join(ax, 'form'), '-I' + os.path.join(ax, 'ncomp'), '-I' + os.path.join(ax, 'posix')]
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    for name, parts in GX_LIBS:
        obj = os.path.join(OBJ, 'gx_' + name)
        if os.path.isdir(obj):
            hostw.rmtree(obj)
        os.makedirs(obj)
        srcs = []
        for p in parts:
            f = os.path.join(top, *p.split('/'))
            srcs += [os.path.join(f, s) for s in sorted(os.listdir(f)) if s.endswith('.c')] if os.path.isdir(f) else [f]
        todo = [(s, []) for s in srcs]
        if name == 'nprt':                  # (gxPascal's group 4: zlib-ng, linked when used)
            for _, tsrcs, tflags in third(top):
                todo += [(s, tflags) for s in tsrcs]
        objs = []
        for s, own in todo:
            o = os.path.join(obj, os.path.relpath(s, top).replace(os.sep, '_')[:-2] + '.o')
            gemx.cc(env, fl + own + ['-c', s, '-o', o], os.path.relpath(s, top))
            objs.append(o)
        a = os.path.join(ld, 'lib%s.a' % name)
        if os.path.exists(a):
            os.remove(a)
        run(env, ['llvm-ar', 'rcs', a] + objs, 'lib%s.a' % name)
    inc = os.path.join(OUT, 'include')
    for sub, files in GX_HEADERS:
        os.makedirs(os.path.join(inc, sub), exist_ok=True)
        for f in files:
            shutil.copyfile(os.path.join(top, *f.split('/')), os.path.join(inc, sub, os.path.basename(f)))
    mark('gx')                              # (devvm.py builds them again only when they are another commit's)
    say("gx's libraries: %s" % ', '.join('lib%s.a' % n for n, _ in GX_LIBS))


def main(argv):
    what = argv[0] if argv else 'all'
    if what == 'aes':
        aes()
        return
    if what in ('lib', 'all'):
        lib()
    if what in ('code', 'all'):
        code()
    if what in ('sdk', 'all'):
        sdk()
    if what in ('gx', 'all'):
        gx()
    if what in ('demos', 'all'):
        demos()


if __name__ == '__main__':
    main(sys.argv[1:])
