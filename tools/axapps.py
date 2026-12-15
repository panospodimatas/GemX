"""axapps.py - GemX's own applications on AESXCL (X22, D49): apps/NAME as Name.axf

    py -I tools\\axapps.py [NAME...]        the applications named, or all of them

Each application is C on AESXCL's API (aesxcl.h, AES-X's components: tools/aesxcl.py builds libaesxcl.so.0 and the
SDK's headers); its forms .xfm files beside its code where it has them.  Its bundle, /System/GEM/Applications/
Name.axf, holds Name.prg, Name.inf and its icon (tools/gemx.py system_bundle), its forms, and its words: lang/
strings.msg (the English, apps/NAME/res/res_NAME/strings.msg) and lang/po/LL.po (apps/NAME/po), which AESXCL reads
(ax_lang_load) -- the same packs the applications have always had, so every translation stays.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import glob, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import aesxcl  # noqa: E402
import gemx  # noqa: E402
import hostw  # noqa: E402
import pkg  # noqa: E402

OUT = os.path.join(gemx.OUT, 'axapps')
OBJ = os.path.join(gemx.OBJ, 'axapps')
APPS = ['screenshot', 'activity', 'archives', 'preview', 'calendar', 'contacts', 'reminders', 'notes', 'find',
        'netsurf', 'notepad', 'movies', 'music', 'install']   # apps/NAME -> Name.axf/Name.prg
NATURAL = {'netsurf': 'NetSurf'}            # (a name's own capitals)
TYPES = {'notepad': '*.txt,*.md,*.c,*.h,*.cc,*.cpp,*.py,*.sh,*.inf,*.ini,*.conf,*.log,*.json,*.xml,*.css,*.js',
         'calendar': '*.ics', 'contacts': '*.vcf,*.vcard', 'netsurf': '*.html,*.htm,*.xhtml',
         'preview': '*.pdf,*.png,*.jpg,*.jpeg,*.gif,*.bmp,*.ico,*.tif,*.tiff,*.svg',
         'movies': '*.mp4,*.m4v,*.mkv,*.webm,*.mov,*.avi,*.mpg,*.mpeg,*.ogv,*.ts',     # (sound: Music's)
         'music': '*.mp3,*.flac,*.ogg,*.oga,*.opus,*.m4a,*.aac,*.wav,*.wma,*.aiff,*.aif',
         'archives': '*.zip,*.tar,*.tgz,*.tbz2,*.txz,*.gz,*.bz2,*.xz,*.lzma,*.7z,*.rar,*.cpio,*.iso,*.cab,*.lha,*.lzh,*.ar,*.deb'}
PIM_APPS = {'calendar', 'contacts', 'reminders', 'notes', 'find'}   # (Notes and Find: libpim's search, X25b)
X6_APPS = ['notepad', 'netsurf']            # (X6's; the rest X11's, on its libraries: GEMX_PHASES)
LIBS = {'screenshot': ['-lcairo'],
        'archives': ['-larchive'],
        'movies': ['-lmpv'],
        'music': ['-lmpv', '-lavformat', '-lavutil'],
        'notepad': ['-lcairo', '-lfreetype', '-lfontconfig'],
        'notes': [],
        'activity': []}
WARN = ['-Wall', '-Wno-unused-parameter', '-Wno-sign-compare', '-Wno-missing-field-initializers',
        '-Wno-format-truncation', '-Wno-implicit-fallthrough', '-Wno-char-subscripts']


def die(msg):
    sys.exit('axapps: ' + msg)


def natural(name):
    return NATURAL.get(name, name.capitalize())


def sdk():
    """libaesxcl.so (its link name) and the SDK's headers, tools/aesxcl.py's"""
    gemx.gem()                          # (B14b: this tree's libaes, built again when gem/ changes -- not only when
                                        # missing: another tree's build left there lacks this one's functions)
    aesxcl.current()                    # (X27h: the pinned commit's, built again when the pin moves)


def pkg_config(*names):
    env = pkg.tool_env()
    r = subprocess.run([env['PKG_CONFIG'], '--cflags', '--libs'] + list(names), env=env, capture_output=True, text=True)
    if r.returncode:
        die('pkg-config %s: %s' % (' '.join(names), r.stderr))
    return r.stdout.split()


def build(name):
    """apps/NAME as OUT/Name.axf"""
    if name == 'notepad':                   # (C++ and Scintilla's sources: tools/axnotepad.py)
        import axnotepad
        return axnotepad.build()
    env = pkg.tool_env()
    d = os.path.join(REPO, 'apps', name)
    if not os.path.isdir(d):
        die('no apps/' + name)
    srcs = [os.path.join(d, f) for f in sorted(os.listdir(d)) if f.endswith('.c')]
    inc = ['-I' + os.path.join(aesxcl.OUT, 'include', 'aesxcl'), '-I' + d, '-I' + os.path.join(gemx.GEM, 'desktop')]
    libs = list(LIBS.get(name, []))
    if name == 'preview':                   # (Poppler's GLib side; gdk-pixbuf's image loaders, no GTK)
        fl = pkg_config('poppler-glib', 'gdk-pixbuf-2.0')
        inc += [f for f in fl if f.startswith('-I')]
        libs += [f for f in fl if f.startswith(('-L', '-l'))]
    if name in PIM_APPS:                    # (libpim, X11d; the accounts and the sync shared: apps/pimui)
        import pim
        pim.lib()
        ui = os.path.join(REPO, 'apps', 'pimui')
        srcs += [os.path.join(ui, 'pimui.c')]
        inc += ['-I' + os.path.join(REPO, 'lib', 'pim'), '-I' + ui]
        libs += ['-L' + pim.LIB, '-lpim', '-pthread']
    if name == 'install':                   # (admind's requests: the Desktop's adminreq.c, X24c)
        srcs += [os.path.join(gemx.GEM, 'desktop', 'appinst', 'adminreq.c')]
    if name == 'netsurf':                   # (NetSurf's engine, libnsembed.so.0: tools/netsurf.py)
        import netsurf
        if netsurf.stale():               # (missing, or older than recipes/netsurf's sources)
            netsurf.build()
        nl = os.path.join(netsurf.OUT, 'lib')
        inc += ['-I' + os.path.join(netsurf.OUT, 'include'), '-I' + os.path.join(REPO, 'recipes', 'netsurf', 'embed')]
        libs += ['-L' + nl, '-Wl,-rpath-link,' + nl, '-l:libnsembed.so.0', '-lcairo']
    obj = os.path.join(OBJ, name)
    if os.path.isdir(obj):
        hostw.rmtree(obj)
    os.makedirs(obj)
    fl = env['CFLAGS'].split() + ['-fPIE'] + gemx.gem_flags() + WARN + inc
    objs = []
    for s in srcs:
        o = os.path.join(obj, os.path.basename(s)[:-2] + '.o')
        gemx.cc(env, fl + ['-c', s, '-o', o], '%s/%s' % (name, os.path.basename(s)))
        objs.append(o)
    nat = natural(name)
    b = os.path.join(OUT, nat + '.axf')
    if os.path.isdir(b):
        hostw.rmtree(b)
    os.makedirs(b)
    exe = os.path.join(b, nat + '.prg')
    lib = os.path.join(aesxcl.OUT, 'lib')
    gemx.cc(env, env['LDFLAGS'].split() + ['-fPIE', '-pie', '-o', exe] + objs +
            ['-L' + lib, '-Wl,-rpath-link,' + lib] + aesxcl.link_dirs() + libs +
            ['-laesxcl', '-laes', '-lvdi', '-ltos', '-lm'], 'linking ' + nat + '.prg')
    # its words: AESXCL's pack folder, lang/strings.msg and lang/po/LL.po
    def words(src, dst):
        msg = os.path.join(src, 'res', 'res_' + os.path.basename(src), 'strings.msg')
        if os.path.exists(msg):
            os.makedirs(os.path.join(dst, 'po'))
            shutil.copyfile(msg, os.path.join(dst, 'strings.msg'))
            for po in sorted(glob.glob(os.path.join(src, 'po', '*.po'))):
                shutil.copyfile(po, os.path.join(dst, 'po', os.path.basename(po)))
    words(d, os.path.join(b, 'lang'))
    if name in PIM_APPS:                    # (apps/pimui's own words: lang/pimui, which pimui.c reads)
        words(os.path.join(REPO, 'apps', 'pimui'), os.path.join(b, 'lang', 'pimui'))
    for f in sorted(glob.glob(os.path.join(d, '*.xfm'))):   # its forms
        shutil.copyfile(f, os.path.join(b, os.path.basename(f)))
    if os.path.exists(os.path.join(d, 'icon.txt')):
        gemx.system_bundle(b, 'org.gemx.' + name, nat, os.path.join(d, 'icon.txt'), TYPES.get(name, ''))
    print('axapps: %s (%d bytes)' % (os.path.relpath(exe, OUT), os.path.getsize(exe)))
    return b


def apps(names=None):
    """the applications (NAMES, or all of them): OUT"""
    sdk()
    for name in names or APPS:
        build(name)
    return OUT


if __name__ == '__main__':
    apps(sys.argv[1:] or None)
