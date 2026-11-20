# gemlibs.py - the GEM libraries beyond gemlib, from the bare-metal edition (its C9b6c-e, D86), built for GemX
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gemlibs.py [libs|demos|all]
#
# Over libaes, libvdi and libgem (tools/gemx.py's), into out\gemx\gem beside them (/System/GEM/lib):
#   - libcflib.so.0: CF-Lib (FreeMiNT's, LGPL-2.1; third_party/cflib) -- window dialogs, popups, shortcuts,
#     alerts, the font and colour selectors (the AES's own);
#   - libwindom.so.0: WinDom 2.0.1 (LGPL; third_party/windom) -- windows with their handlers, forms and
#     toolbars in windows, tabs, its objects drawn by the AES in the theme;
#   - libflydial.so.0: FlyDials (Julian F. Reschke's, MIT; third_party/flydials) -- flying dialogs, list boxes,
#     popups; Pure C sources, built by the Pure C profile (gem/lib/compat: <compat/purec.h>, Pure C's int
#     bindings of <aes.h> and <vdi.h> made by tools/gen-purec.py);
#   - libgraphics.so.0: Turbo C's BGI over GEM (the bare-metal edition's; gem/lib/bgi) -- <graphics.h> in a GEM window, its
#     keys <conio.h>'s (libtos's conio.c).
# The headers go to out\gemx\gem\include (tools/devkit.py's), the libraries' own demos, unchanged, to
# out\gemx\gemtests (gate gemlib0).  The patches the bare-metal edition made to the libraries stay under its name
# (__GEMX__, their README.GemX); GemX's AES is the bare-metal edition's, so they hold here too.
import os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, pkg  # noqa: E402

TP = os.path.join(REPO, 'third_party')
GEM = gemx.GEM
OUT = os.path.join(gemx.OUT, 'gem')
INC = os.path.join(OUT, 'include')
TESTS = os.path.join(gemx.OUT, 'gemtests')
OBJ = os.path.join(gemx.OBJ, 'gemlibs')
LIBS = ('cflib', 'windom', 'flydial', 'graphics')      # lib*.so.0 in /System/GEM/lib
QUIET = ['-w']                    # the libraries' own warnings, not GemX's to mend
WINDOM_DEMO = ['global', 'win-divr', 'win-cust', 'evnt-av', 'win-fram', 'win-tool', 'win-form', 'setup', 'util',
               'evnt-fnc', 'load-bub', 'main']
PUREC_FLAGS = ['-std=gnu89', '-Wno-implicit-int', '-Wno-implicit-function-declaration', '-Wno-int-conversion',
               '-Wno-incompatible-pointer-types', '-Wno-return-type', '-Wno-pointer-sign', '-fno-strict-aliasing']


def say(s):
    print('gemlibs: ' + s)
    sys.stdout.flush()


def base_flags():
    """gemx.py's GEM flags, gemlib's headers ahead (<gem.h>, <mint/osbind.h>), the libraries' warnings off"""
    return ['-std=gnu11', '-I' + os.path.join(GEM, 'lib', 'gemlib')] + gemx.gem_flags()[1:] + QUIET


def compile_all(env, pairs):
    objs = []
    for o, s, fl in pairs:
        os.makedirs(os.path.dirname(o), exist_ok=True)
        gemx.cc(env, env['CFLAGS'].split() + ['-fPIC'] + fl + ['-c', s, '-o', o], os.path.relpath(s, REPO))
        objs.append(o)
    return objs


def shared(env, name, objs, libs):
    so = os.path.join(OUT, 'lib%s.so.0' % name)
    gemx.cc(env, ['-shared', '-Wl,-soname,lib%s.so.0' % name, '-Wl,-z,relro,-z,now', '-Wl,--no-undefined'] + objs +
            ['-L' + OUT, '-L' + os.path.join(gemx.OUT, 'tos')] + ['-l' + l for l in libs] + ['-o', so],
            'linking lib%s.so.0' % name)
    shutil.copyfile(so, os.path.join(OUT, 'lib%s.so' % name))
    say('lib%s.so.0 (%d objects, %d bytes)' % (name, len(objs), os.path.getsize(so)))


def install(src, dst):
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    shutil.copyfile(src, dst)


def purec():
    """The Pure C profile's headers: <compat/purec.h>, compat/purec/ <aes.h> and <vdi.h> (gen-purec.py over
    the native ones), <tos.h>, <ext.h>, <linea.h>, <string.h>; and <compat/turboc.h>"""
    pc = os.path.join(INC, 'compat', 'purec')
    os.makedirs(pc, exist_ok=True)
    r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'gen-purec.py'),
                        os.path.join(GEM, 'lib', 'aes', 'aes.h'), os.path.join(GEM, 'lib', 'vdi', 'vdi.h'), pc],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('gemlibs: gen-purec: ' + (r.stderr or r.stdout)[-1500:])
    comp = os.path.join(GEM, 'lib', 'compat')
    install(os.path.join(GEM, 'lib', 'gemlib', 'portab.h'), os.path.join(INC, 'portab.h'))
    for h in ('purec.h', 'turboc.h'):
        install(os.path.join(comp, h), os.path.join(INC, 'compat', h))
    for h in ('tos.h', 'ext.h', 'linea.h', 'string.h'):
        install(os.path.join(comp, 'purec', h), os.path.join(pc, h))
    return ['-I' + pc] + PUREC_FLAGS + ['-include', 'compat/purec.h', '-I' + INC]


def libs():
    env = pkg.tool_env()
    if not os.path.exists(os.path.join(OUT, 'libgem.so')):
        gemx.gem()
    if os.path.isdir(OBJ):
        shutil.rmtree(OBJ)
    base = base_flags()
    # CF-Lib: SRCFILES's COBJS
    cf = os.path.join(TP, 'cflib')
    sf = open(os.path.join(cf, 'SRCFILES'), encoding='latin-1').read()
    csrc = [os.path.join(cf, s + '.c') for s in re.findall(r'(\w+)\.c', sf[sf.index('COBJS'):sf.index('SOBJS')])]
    objs = compile_all(env, [(os.path.join(OBJ, 'cflib', os.path.basename(s)[:-2] + '.o'), s,
                              base + ['-I' + cf, '-include', os.path.join(cf, 'gemxlib.h')]) for s in csrc])
    shared(env, 'cflib', objs, ['gem', 'aes', 'vdi', 'tos'])
    install(os.path.join(cf, 'cflib.h'), os.path.join(INC, 'cflib.h'))
    # WinDom: files.mak's KERNEL
    wd = os.path.join(TP, 'windom')
    mak = open(os.path.join(wd, 'src', 'files.mak'), encoding='utf-8').read()
    wsrc = [os.path.join(wd, 'src', s + '.c') for s in re.findall(r'(\w+)\.o\b', mak[mak.index('KERNEL'):])
            if s != 'windom']
    objs = compile_all(env, [(os.path.join(OBJ, 'windom', os.path.basename(s)[:-2] + '.o'), s,
                              base + ['-I' + os.path.join(wd, 'src'), '-I' + os.path.join(wd, 'include'), '-I' + wd,
                                      '-include', os.path.join(wd, 'gemxlib.h')]) for s in wsrc])
    shared(env, 'windom', objs, ['gem', 'aes', 'vdi', 'tos'])
    for h in ('windom.h', 'mt_wndm.h', 'av.h', 'scancode.h', 'windom/list.h', 'windom/udlib.h'):
        install(os.path.join(wd, 'include', *h.split('/')), os.path.join(INC, *h.split('/')))
    # FlyDials: SOURCES, by the Pure C profile
    prof = purec()
    fd = os.path.join(TP, 'flydials')
    fsrc = [os.path.join(fd, 'src', s) for s in open(os.path.join(fd, 'SOURCES'), encoding='utf-8').read().split()]
    fsrc.append(os.path.join(fd, 'gemx.c'))
    fl = ['-x', 'c'] + prof + ['-I' + os.path.join(fd, 'include'), '-I' + os.path.join(fd, 'src'),
                               '-DATARIGEM', '-D_BEHNELIB', '-D__GEMX__', '-I' + os.path.join(REPO, 'lib', 'tos', 'include')] + \
        ['-I' + os.path.join(GEM, 'lib', d) for d in ('aes', 'vdi')] + QUIET
    objs = compile_all(env, [(os.path.join(OBJ, 'flydials', os.path.basename(s)[:-2].lower() + '.o'), s, fl)
                             for s in fsrc])
    shared(env, 'flydial', objs, ['aes', 'vdi', 'tos'])
    for h in os.listdir(os.path.join(fd, 'include', 'flydial')):
        install(os.path.join(fd, 'include', 'flydial', h), os.path.join(INC, 'flydial', h))
    # BGI over GEM
    bg = os.path.join(GEM, 'lib', 'bgi')
    objs = compile_all(env, [(os.path.join(OBJ, 'bgi', 'bgi.o'), os.path.join(bg, 'bgi.c'), base + ['-I' + bg])])
    shared(env, 'graphics', objs, ['aes', 'vdi', 'tos', 'freetype', 'm'])
    install(os.path.join(bg, 'graphics.h'), os.path.join(INC, 'graphics.h'))


def demos():
    """The libraries' own programs, unchanged, for the gate: CF-Lib's demo, WinDom's first tutorial and its
    demo, FlyDials' two test programs (Pure C programs), BGITEST (a Turbo C program)"""
    if os.path.isdir(TESTS):
        shutil.rmtree(TESTS)
    os.makedirs(os.path.join(TESTS, 'windom'))
    gem = ['-I' + INC, '-I' + os.path.join(GEM, 'lib', 'gemlib')] + gemx.gem_flags()[1:] + ['-std=gnu11', '-w']
    link = ['-L' + OUT, '-Wl,-rpath-link,' + OUT]
    cf = os.path.join(TP, 'cflib', 'demo')
    wd = os.path.join(TP, 'windom')
    for exe, srcs, extra in (
            ('CFDEMO.PRG', [os.path.join(cf, 'demo.c'), os.path.join(cf, 'pdlg.c')], ['-lcflib', '-lgem']),
            ('TUT11.PRG', [os.path.join(wd, 'examples', 'tut-1-1.c')], ['-lwindom', '-lgem']),
            ('windom/WDDEMO.PRG', [os.path.join(wd, 'demo', m + '.c') for m in WINDOM_DEMO],
             ['-I' + os.path.join(wd, 'demo'), '-lwindom', '-lgem'])):
        say(exe)
        gemx.program(srcs, os.path.join(TESTS, *exe.split('/')), link + extra + ['-laes', '-lvdi'], flags=gem)
    install(os.path.join(cf, 'demo.rsc'), os.path.join(TESTS, 'DEMO.RSC'))
    for f in ('demo.rsc', 'demo.bub', 'windom.cnf'):
        install(os.path.join(wd, 'demo', f), os.path.join(TESTS, 'windom', f.upper()))
    # Pure C programs, as a programmer builds one: the profile's headers, -lflydial -laes -lvdi
    prof = ['-I' + os.path.join(INC, 'compat', 'purec')] + PUREC_FLAGS + ['-include', 'compat/purec.h', '-I' + INC,
                                                                               '-D__GEMX__', '-w'] + \
        ['-I' + os.path.join(REPO, 'lib', 'tos', 'include')] + ['-I' + os.path.join(GEM, 'lib', d) for d in ('aes', 'vdi')]
    fd = os.path.join(TP, 'flydials', 'test')
    for name in ('flytest', 'flyshow'):
        say(name.upper() + '.PRG')
        gemx.program([os.path.join(fd, name + '.c')], os.path.join(TESTS, name.upper() + '.PRG'),
                     link + ['-lflydial', '-laes', '-lvdi'], flags=prof)
    install(os.path.join(fd, 'FLYTEST.RSC'), os.path.join(TESTS, 'FLYTEST.RSC'))
    # a Turbo C program: <compat/turboc.h> ahead, <graphics.h>, <conio.h>
    say('BGITEST.PRG')
    gemx.program([os.path.join(GEM, 'lib', 'bgi', 'bgitest.c')], os.path.join(TESTS, 'BGITEST.PRG'),
                 link + ['-lgraphics', '-laes', '-lvdi', '-ltos'],
                 flags=PUREC_FLAGS + ['-funsigned-bitfields', '-include', 'compat/turboc.h', '-I' + INC, '-I' + os.path.join(REPO, 'lib', 'tos', 'include'),
                        '-w'])


def main(argv):
    what = argv[0] if argv else 'all'
    if what in ('libs', 'all'):
        libs()
    if what in ('demos', 'all'):
        demos()


if __name__ == '__main__':
    main(sys.argv[1:])
