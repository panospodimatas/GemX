# tvision.py - Turbo Vision for GemX: magiblot's tvision (MIT) in a terminal -- the Console window, an SSH session
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\tvision.py [lib|demos|all]
#
# Turbo Vision as the bare-metal edition has it (its tvision/, D137; third_party/tvision, README.GemX), on GemX's terminals:
#   - libtvision.so.0: upstream's source/tvision and the platform files that need no terminal library, with
#     GemX's platform layer (third_party/tvision/gemx/gemx.cpp: the screen ANSI, the keys and the mouse an
#     xterm's, the terminal raw by termios) where upstream's is ncurses' -- GemX has no terminfo database; its
#     headers in include/tvision (<tvision/tv.h>, the SDK's: /System/include/tvision), -ltvision;
#   - tvdemo, tvedit and tvhello (upstream's examples and hello.cpp) for /System/bin, tvdemo's help file for
#     /System/share/tvision.
# Clang and libc++, as every C++ program of GemX's.  Everything goes to out\gemx\tvision: lib, include, bin,
# share.
import os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, nappgui  # noqa: E402

TV = os.path.join(REPO, 'third_party', 'tvision')
OUT = os.path.join(gemx.OUT, 'tvision')
OBJ = os.path.join(gemx.OBJ, 'tvision')
# upstream's platform files that need no terminal library (the bare-metal edition's list), and its POSIX signal handler
PLATFORM = ('ansiwrit', 'base64', 'codepage', 'colors', 'dir', 'dispbuff', 'events', 'far2l', 'findfrst',
            'hardware', 'mutex', 'platfchr', 'sighandl', 'strings', 'termio', 'ttext', 'utf8', 'win32con',
            'winwidth')
DEMOS = {'tvdemo': 'examples/tvdemo', 'tvedit': 'examples/tvedit', 'tvhello': None}


def say(s):
    print('tvision: ' + s)
    sys.stdout.flush()


def inc_flags(inc):
    """its headers, and the compatibility ones its examples and old programs use (<dir.h>, <dos.h>, ...)"""
    return ['-I' + inc, '-I' + os.path.join(inc, 'tvision')] + \
        ['-I' + os.path.join(inc, 'tvision', 'compat', d) for d in ('borland', 'windows', 'malloc')]


def lib():
    """libtvision.so.0 and its headers"""
    fl = ['-std=c++17', '-O2', '-fPIC', '-w', '-D__GEMX__', '-I' + os.path.join(TV, 'source')] + \
        inc_flags(os.path.join(TV, 'include'))
    src = os.path.join(TV, 'source', 'tvision')
    items = [(os.path.join(src, f), fl) for f in sorted(os.listdir(src)) if f.endswith('.cpp') and f != 'geninc.cpp']
    items += [(os.path.join(TV, 'source', 'platform', n + '.cpp'), fl) for n in PLATFORM]
    items.append((os.path.join(TV, 'gemx', 'gemx.cpp'), fl))
    objs = nappgui.compile_all(items, os.path.join(OBJ, 'lib'))
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    so = os.path.join(ld, 'libtvision.so.0')
    rsp = os.path.join(OBJ, 'libtvision.rsp')     # (its objects: past Windows' 32 KB command line)
    open(rsp, 'w', encoding='utf-8').write('\n'.join('"%s"' % o.replace(os.sep, '/') for o in objs) + '\n')
    nappgui.link(['-shared', '-Wl,-soname,libtvision.so.0', '-Wl,--no-undefined', '-o', so, '@' + rsp, '-lm'],
                 'libtvision.so.0')
    shutil.copyfile(so, os.path.join(ld, 'libtvision.so'))
    inc = os.path.join(OUT, 'include')
    if os.path.isdir(inc):
        shutil.rmtree(inc)
    shutil.copytree(os.path.join(TV, 'include', 'tvision'), os.path.join(inc, 'tvision'))
    say('libtvision.so.0 (%d objects, %d bytes)' % (len(objs), os.path.getsize(so)))
    return so


def demos():
    """tvdemo, tvedit, tvhello; tvdemo's help file"""
    if not os.path.exists(os.path.join(OUT, 'lib', 'libtvision.so')):
        lib()
    fl = ['-std=c++17', '-O2', '-w', '-D__GEMX__'] + inc_flags(os.path.join(OUT, 'include'))
    bd = os.path.join(OUT, 'bin')
    os.makedirs(bd, exist_ok=True)
    for name, d in DEMOS.items():
        srcs = ([os.path.join(TV, d, f) for f in sorted(os.listdir(os.path.join(TV, d))) if f.endswith('.cpp')]
                if d else [os.path.join(TV, 'hello.cpp')])
        objs = nappgui.compile_all([(s, fl + (['-I' + os.path.join(TV, d)] if d else [])) for s in srcs],
                                   os.path.join(OBJ, name))
        exe = os.path.join(bd, name)
        nappgui.link(['-fPIE', '-pie', '-o', exe] + objs + ['-L' + os.path.join(OUT, 'lib'), '-ltvision', '-lm'], name)
        say('%s (%d bytes)' % (name, os.path.getsize(exe)))
    sh = os.path.join(OUT, 'share', 'tvision')
    os.makedirs(sh, exist_ok=True)
    shutil.copyfile(os.path.join(TV, 'examples', 'tvdemo', 'demohelp.h32'), os.path.join(sh, 'demohelp.h32'))
    return OUT


def main(argv):
    what = argv[0] if argv else 'all'
    if what in ('lib', 'all'):
        lib()
    if what in ('demos', 'all'):
        demos()
    if what not in ('lib', 'demos', 'all'):
        sys.exit('usage: tvision.py [lib|demos|all]')


if __name__ == '__main__':
    main(sys.argv[1:])
