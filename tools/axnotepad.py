"""axnotepad.py - Notepad on AESXCL (X22): apps/notepad as Notepad.gbx, Scintilla and Lexilla beside it

    py -I tools\\axnotepad.py               Notepad.gbx in tools/axapps.py's OUT

Notepad is C on AESXCL (notepad.c, charset.c, otclip.c) and C++: its Scintilla platform (ScintillaOT.cxx: the
editor in an AESXCL paint box; PlatGemX.cxx: cairo, fontconfig) and its languages (otlex.cxx), with Scintilla
5.6.7's own sources (scintilla/src) and Lexilla 5.5.4's (lexlib and the lexers it uses, NOTEPAD_LEXERS) -- those
as they are, compiled once into an object folder of their own and kept (-w: their warnings are upstream's).  It is
linked by the C++ compiler, with libaesxcl and cairo, FreeType and fontconfig.  The bundle is as tools/axapps.py
makes every application's: Name.prg, its words (lang/strings.msg, lang/po), its .inf and icon.

tools/axapps.py builds it by this module (axapps.build('notepad') -> axnotepad.build()).

SPDX-License-Identifier: GPL-2.0-or-later
"""
import concurrent.futures, glob, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import aesxcl  # noqa: E402
import axapps  # noqa: E402
import gemx  # noqa: E402
import hostw  # noqa: E402
import pkg  # noqa: E402

NAME = 'notepad'
LEXERS = ['LexCPP', 'LexMarkdown', 'LexPython', 'LexMake', 'LexProps', 'LexBash', 'LexBatch', 'LexDiff',
          'LexAsm', 'LexNull']
LIBS = ['-lcairo', '-lfreetype', '-lfontconfig']
SCI_OBJ = os.path.join(gemx.OBJ, 'axapps-scintilla')     # (kept between builds: upstream's sources do not change)
CXXWARN = ['-Wall', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers']


def die(msg):
    sys.exit('axnotepad: ' + msg)


def sources():
    """(scintilla, lexilla): their unpacked trees"""
    return pkg.unpack('scintilla'), pkg.unpack('lexilla')


def includes():
    """Scintilla's and Lexilla's headers (notepad.c's Scintilla.h, SciLexer.h too)"""
    sci, lex = sources()
    return ['-I' + os.path.join(sci, 'include'), '-I' + os.path.join(sci, 'src'),
            '-I' + os.path.join(lex, 'include'), '-I' + os.path.join(lex, 'lexlib')]


def _run(env, cmd, what):
    exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
    r = subprocess.run([exe] + cmd[1:], env=env, capture_output=True, text=True)
    out = (r.stdout + r.stderr).strip()
    if r.returncode:
        die('%s failed:\n%s' % (what, out[-3000:]))
    return out


def _cxx_flags(base):
    """the C flags (gemx.gem_flags, the SDK's headers) for C++: no C standard, C++17"""
    return [f for f in base if not f.startswith(('-std=gnu1', '-std=c1', '-std=gnu9', '-std=c9'))] + ['-std=c++17']


def compile_cxx(env, items, objdir, keep):
    """items: (source, flags); each object in objdir.  keep: an object newer than its source (and of the same
    flags) is used again.  The compilers' words returned (our own sources' warnings)."""
    os.makedirs(objdir, exist_ok=True)

    def one(it):
        s, fl = it
        cmd = env['CXX'].split() + env['CXXFLAGS'].split() + fl + ['-c', s]
        tag = hashlib.sha1((os.path.abspath(s) + '\0' + '\0'.join(cmd)).encode()).hexdigest()[:8]
        o = os.path.join(objdir, os.path.basename(s).rsplit('.', 1)[0] + '_' + tag + '.o')
        if keep and os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(s):
            return o, ''
        exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
        r = subprocess.run([exe] + cmd[1:] + ['-o', o], env=env, capture_output=True, text=True)
        if r.returncode:
            die('%s:\n%s' % (os.path.relpath(s, REPO) if s.startswith(REPO) else s, (r.stdout + r.stderr)[-3000:]))
        return o, (r.stdout + r.stderr).strip()
    objs, said = [], []
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        for o, words in ex.map(one, items):
            objs.append(o)
            if words:
                said.append(words)
    return objs, said


def objects(env, objdir, cflags):
    """Notepad's C++ (apps/notepad/*.cxx, in objdir, its warnings on) and Scintilla's and Lexilla's (in SCI_OBJ,
    kept): their objects; cflags: the C flags the application's C is compiled with (its headers)"""
    sci, lex = sources()
    d = os.path.join(REPO, 'apps', NAME)
    fl = _cxx_flags(cflags) + includes()
    upstream = [os.path.join(sci, 'src', f) for f in sorted(os.listdir(os.path.join(sci, 'src'))) if f.endswith('.cxx')]
    upstream += [os.path.join(lex, 'lexlib', f) for f in sorted(os.listdir(os.path.join(lex, 'lexlib')))
                 if f.endswith('.cxx')]
    upstream += [os.path.join(lex, 'lexers', l + '.cxx') for l in LEXERS]
    up, _ = compile_cxx(env, [(s, fl + ['-w']) for s in upstream], SCI_OBJ, True)
    own_src = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.cxx')]
    own, said = compile_cxx(env, [(s, fl + CXXWARN) for s in own_src], objdir, False)
    for w in said:
        print(w)
    return own + up


def link(env, args, what):
    """a C++ link (libc++ with it)"""
    out = _run(env, env['CXX'].split() + env['LDFLAGS'].split() + args, what)
    if out:
        print(out)


def build():
    """apps/notepad as axapps.OUT/Notepad.gbx"""
    axapps.sdk()
    env = pkg.tool_env()
    d = os.path.join(REPO, 'apps', NAME)
    obj = os.path.join(axapps.OBJ, NAME)
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    inc = ['-I' + os.path.join(aesxcl.OUT, 'include', 'aesxcl'), '-I' + d, '-I' + os.path.join(gemx.GEM, 'desktop')]
    fl = env['CFLAGS'].split() + ['-fPIE'] + gemx.gem_flags() + axapps.WARN + inc + includes()
    objs = []
    for s in [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.c')]:
        o = os.path.join(obj, os.path.basename(s)[:-2] + '.o')
        gemx.cc(env, fl + ['-c', s, '-o', o], '%s/%s' % (NAME, os.path.basename(s)))
        objs.append(o)
    objs += objects(env, obj, env['CFLAGS'].split() + ['-fPIE'] + gemx.gem_flags() + inc)
    nat = axapps.natural(NAME)
    b = os.path.join(axapps.OUT, nat + '.gbx')
    if os.path.isdir(b):
        hostw.rmtree(b)
    os.makedirs(b)
    exe = os.path.join(b, nat + '.prg')
    lib = os.path.join(aesxcl.OUT, 'lib')
    link(env, ['-fPIE', '-pie', '-o', exe] + objs + ['-L' + lib, '-Wl,-rpath-link,' + lib] + aesxcl.link_dirs() +
         LIBS + ['-laesxcl', '-laes', '-lvdi', '-ltos', '-lm'], 'linking ' + nat + '.prg')
    # its words: AESXCL's pack folder, lang/strings.msg and lang/po/LL.po
    msg = os.path.join(d, 'res', 'res_' + NAME, 'strings.msg')
    if os.path.exists(msg):
        os.makedirs(os.path.join(b, 'lang', 'po'))
        shutil.copyfile(msg, os.path.join(b, 'lang', 'strings.msg'))
        for po in sorted(glob.glob(os.path.join(d, 'po', '*.po'))):
            shutil.copyfile(po, os.path.join(b, 'lang', 'po', os.path.basename(po)))
    for f in sorted(glob.glob(os.path.join(d, '*.xfm'))):
        shutil.copyfile(f, os.path.join(b, os.path.basename(f)))
    if os.path.exists(os.path.join(d, 'icon.txt')):
        gemx.system_bundle(b, 'org.gemx.' + NAME, nat, os.path.join(d, 'icon.txt'), axapps.TYPES.get(NAME, ''))
    print('axnotepad: %s (%d bytes)' % (os.path.relpath(exe, axapps.OUT), os.path.getsize(exe)))
    return b


if __name__ == '__main__':
    build()
