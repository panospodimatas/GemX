# abiword.py - Pages: AbiWord 3.0.8 and wv 1.2.9 without configure (X11b2; the NetBSD edition's N17b2)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# tools/pkg.py's custom recipes 'wv' and 'abiword' call build_wv() and build_abiword() here.
#
# AbiWord's archive is a git tag: no configure (its autogen.sh wants autoconf and automake, which the Windows host
# has not).  Its configuration is recipes/abiword/config.h, written by hand from configure.ac's answers; its
# sources and flags are its Makefile.am files' as automake and configure would leave them for make (class Am:
# configure.ac's conditionals true or false, its substitutions in SUBST).  wv's configuration is the NetBSD edition's kept
# one (recipes/wv: gen/config.h and its Makefile.am's lists).  Boost's headers (shared_ptr, bind, function,
# lexical_cast ...) only at build time.
import glob, os, re, shutil, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import hostw, nappgui, pkg  # noqa: E402

AM_COND = re.compile(r'(if|else|endif)\b\s*(!?)(\w*)')
AM_ASSIGN = re.compile(r'([\w@.-]+)\s*(\+=|:=|=)\s*(.*)$')
AM_REF = re.compile(r'\$[({](\w+)[)}]')
fw = lambda p: p.replace('\\', '/')


class Am:
    """an automake file read as automake and configure would leave it for make: if/else/endif by CONDS, the names
    true; include files read in place; @X@ and $(X) from the file's own variables, then SUBST (configure's)"""

    def __init__(self, path, conds, subst):
        self.conds, self.subst, self.vals = conds, subst, {}
        self.read(path)

    def read(self, path):
        text = open(path, encoding='utf-8', errors='replace').read().replace('\\\n', ' ')
        stack = []
        for line in text.split('\n'):
            if line.startswith('\t'):                       # a rule's commands
                continue
            s = line.strip()
            m = AM_COND.match(s)
            if m:
                kw, neg, name = m.groups()
                if kw == 'if':
                    stack.append((name in self.conds) != bool(neg))
                elif kw == 'else':
                    stack[-1] = not stack[-1]
                else:
                    stack.pop()
                continue
            if not all(stack) or not s or s.startswith('#'):
                continue
            m = re.match(r'-?include\s+(\S+)$', s)
            if m:
                inc = self.expand(m.group(1))
                if os.path.exists(inc):
                    self.read(inc)
                continue
            m = AM_ASSIGN.match(s)
            if m and ':' not in m.group(1):
                name = self.at(m.group(1))
                val = re.sub(r'(^|\s)#.*$', '', m.group(3))
                self.vals[name] = (self.vals.get(name, '') + ' ' + val) if m.group(2) == '+=' else val

    def at(self, s):
        return re.sub(r'@(\w+)@', lambda m: self.subst.get(m.group(1), ''), s)

    def expand(self, s, depth=0):
        s = self.at(s)
        if depth > 20:
            return s
        t = AM_REF.sub(lambda m: self.vals.get(m.group(1), self.subst.get(m.group(1), '')), s)
        return t if t == s else self.expand(t, depth + 1)

    def words(self, name):
        return self.expand(self.vals.get(name, '')).split()

    def flags(self, name):
        import shlex
        return shlex.split(self.expand(self.vals.get(name, '')))


def pkgconfig(env, what, pkgs):
    r = subprocess.run([env['PKG_CONFIG'], what] + pkgs.split(), env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit('abiword: pkg-config %s %s: %s' % (what, pkgs, r.stderr))
    out = []
    for w in r.stdout.split():
        if w not in out:
            out.append(w)
    return out


def write_if_changed(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if not os.path.exists(path) or open(path, encoding='utf-8').read() != text:
        open(path, 'w', encoding='utf-8', newline='\n').write(text)


# ---- wv 1.2.9 ----

def build_wv(src, obj, dest, env, runner):
    """libwv-1.2.so.4, AbiWord's reader of Word 97-2003 files, on libgsf's OLE2 (the NetBSD edition's kept configuration)"""
    import json
    keep = os.path.join(REPO, 'recipes', 'wv')
    gen = os.path.join(obj, 'gen')
    os.makedirs(gen, exist_ok=True)
    shutil.copyfile(os.path.join(keep, 'gen', 'config.h'), os.path.join(gen, 'config.h'))
    v = json.load(open(os.path.join(keep, 'build.json'), encoding='utf-8'))['.']
    fl = ['-I' + gen, '-I' + src, '-DHAVE_CONFIG_H', '-Wno-implicit-function-declaration', '-Wno-int-conversion',
          '-Wno-incompatible-pointer-types'] + pkgconfig(env, '--cflags', 'libgsf-1 libxml-2.0 glib-2.0')
    objs = nappgui.compile_all([(os.path.join(src, f), fl) for f in v['libwv_la_SOURCES'] if f.endswith('.c')],
                               os.path.join(obj, 'o'))
    so = 'libwv-1.2.so.4'                               # -version-info 4:5:0 -release 1.2
    out = os.path.join(obj, so)
    nappgui.link(['-shared', '-Wl,-soname,' + so, '-o', out] + objs +
                 pkgconfig(env, '--libs', 'libgsf-1 gobject-2.0 glib-2.0 libxml-2.0') + ['-lz', '-lm'], so)
    pkg.put(dest, 'usr/lib/' + so, open(out, 'rb').read())
    pkg.link(dest, 'usr/lib/libwv.so', so)
    pkg.put(dest, 'usr/include/wv/wv.h', open(os.path.join(src, 'wv.h'), 'rb').read())
    pkg.put(dest, 'usr/lib/pkgconfig/wv-1.0.pc', (
        'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\nName: wv\nDescription: Word 97 reader\n'
        'Version: 1.2.9\nRequires: libgsf-1\nLibs: -L${libdir} -lwv -lz -lm\nCflags: -I${includedir}/wv\n').encode())


# ---- Boost's headers (build time only) ----

def boost_headers():
    """Boost 1.92.0's headers in obj\\pkg\\boost\\include, unpacked once (a stamp); nothing of Boost on the disk"""
    root = os.path.join(pkg.OBJ, 'boost', 'include')
    stamp = os.path.join(pkg.OBJ, 'boost', 'stamp')
    tarball = pkg.pin('boost')
    if os.path.exists(stamp) and open(stamp).read() == os.path.basename(tarball):
        return root
    if os.path.isdir(root):
        hostw.rmtree(root)
    os.makedirs(root)
    with tarfile.open(tarball) as t:
        top = t.getnames()[0].split('/')[0]
        ms = [m for m in t.getmembers() if m.name.startswith(top + '/boost/')]
        for m in ms:
            m.name = m.name[len(top) + 1:]
        t.extractall(root, members=ms, filter='data')
    open(stamp, 'w').write(os.path.basename(tarball))
    return root


# ---- AbiWord 3.0.8 ----

ABI_VER = '3.0.8'
ABI_SERIES = '3.0'
ABI_DATA = '/usr/share/abiword-' + ABI_SERIES
# configure.ac's AM_CONDITIONALs as a GTK 3 run on unix has them (spell, print, status bar, key bindings, the extra
# templates; no Hildon, Cocoa, Windows, Redland, Champlain, introspection, clipart, debugging); the OpenDocument
# plugin's crypto its own
ABI_CONDS = {'TOOLKIT_GTK', 'TOOLKIT_GTK_ALL', 'WITH_CAIRO', 'ENABLE_PRINT', 'ENABLE_SPELL', 'ENABLE_STATUSBAR',
             'ENABLE_EMACS_KEYBINDING', 'ENABLE_VI_KEYBINDING', 'ENABLE_TEMPLATES', 'ENABLE_DYNAMIC', 'HAVE_GCRYPT',
             'OPENXML_BUILTIN', 'OPENDOCUMENT_BUILTIN'}
ABI_PLUGINS = ['openxml', 'opendocument']          # built into libabiword: Word 2007's .docx, OpenDocument's .odt
ABI_PLUGIN_DIRS = {'openxml': ['common/xp', 'imp/xp', 'exp/xp'], 'opendocument': ['common/xp', 'exp/xp', 'imp/xp']}
ABI_DIRS = ['plugins', 'text/fmt/xp', 'text/ptbl/xp', 'wp/ap/gtk', 'wp/ap/xp', 'wp/impexp/xp', 'af/xap/gtk',
            'af/xap/xp', 'af/gr/gtk', 'af/gr/xp', 'af/util/unix', 'af/util/xp', 'af/ev/gtk', 'af/ev/xp',
            'wp/impexp/gtk', 'text/fmt/gtk']
ABI_PKGS = ('fribidi glib-2.0 gthread-2.0 gobject-2.0 libgsf-1 wv-1.0 libxslt enchant-2 gio-2.0 libgoffice-0.10 '
            'cairo-pdf cairo-ps pangocairo gtk+-3.0 librsvg-2.0 cairo-fc')
ABI_PO = {'no': ['nb-NO']}


def abi_strings(po, out):
    """po/ui-backport.pl reimplemented: a .po as AbiWord's .strings (the NetBSD edition's)"""
    entries, cur = [], None
    for line in open(po, encoding='utf-8', errors='replace'):
        line = line.rstrip('\n')
        if line.startswith('#~'):
            continue
        if cur is None or (line.startswith('#') and cur.get('done')):
            cur = {'ids': [], 'kind': None, 'str': None}
            entries.append(cur)
        m = re.match(r'#\.\s(\w+)', line)
        if m:
            cur['ids'].append(m.group(1))
            continue
        if re.match(r'#:\s(.*)/xap[^/.]+\.h', line):
            cur['kind'] = 'XAP'
        elif re.match(r'#:\s(.*)/ap[^/.]+\.h', line):
            cur['kind'] = 'AP'
        m = re.match(r'msgstr\s"(.*)"$', line)
        if m:
            cur['str'], cur['done'] = m.group(1), True
            continue
        m = re.match(r'"(.*)"$', line)
        if m and cur.get('done'):
            cur['str'] += m.group(1)
    cls = {'XAP': [], 'AP': []}
    for e in entries:
        if e['kind'] and e['str'] and e['ids']:
            for i in e['ids']:
                cls[e['kind']].append('%s="%s"' % (i, e['str']))
    esc = lambda s: (s.replace('&', '&amp;').replace('\\n', '&#x000a;').replace('\\"', '&quot;')
                     .replace('<', '&lt;').replace('>', '&gt;'))
    lang = os.path.basename(po)[:-3].replace('_', '-')
    text = ('<?xml version="1.0" encoding="UTF-8"?>\n<!-- AbiWord\'s strings for one language, from its %s.po '
            '(GemX: tools/abiword.py abi_strings) -->\n\n<AbiStrings ver="1.0" language="%s">\n\n' % (lang, lang))
    for k in ('XAP', 'AP'):
        text += '<Strings class="%s"\n' % k + ''.join(esc(s) + '\n' for s in sorted(cls[k])) + '/>\n\n'
    text += '</AbiStrings>\n'
    write_if_changed(out, text)
    return len(cls['XAP']) + len(cls['AP'])


def build_abiword(src, obj, dest, env, runner):
    """libabiword-3.0.so with the OpenXML (.docx) and OpenDocument (.odt) plugins built in, and abiword; its data
    in /usr/share/abiword-3.0: the dialogs' .ui files, its strings in GemX's languages, templates, profiles"""
    d = src
    gen = os.path.join(obj, 'gen')
    conf = os.path.join(REPO, 'recipes', 'abiword')          # config.h
    boost = boost_headers()
    top = fw(d)
    deps = ' '.join(pkgconfig(env, '--cflags', ABI_PKGS)) + ' -DGDK_VERSION_MIN_REQUIRED=GDK_VERSION_3_0'
    subst = {
        'top_srcdir': top, 'top_builddir': fw(gen), 'TOOLKIT': 'gtk', 'PLATFORM': 'unix', 'ABIWORD_SERIES': ABI_SERIES,
        'VERSION': ABI_VER, 'PACKAGE_NAME': 'abiword', 'prefix': '/usr', 'sysconfdir': '/etc', 'datadir': '/usr/share',
        'datarootdir': '/usr/share', 'libdir': '/usr/lib', 'ABIWORD_DATADIR': ABI_DATA, 'ABIWORD_UIDIR': ABI_DATA + '/ui',
        'ABIWORD_LIBDIR': '/usr/lib/abiword-' + ABI_SERIES, 'ABIWORD_PLUGINSDIR': '/usr/lib/abiword-%s/plugins' % ABI_SERIES,
        'ABIWORD_ICONDIR': '/usr/share/icons', 'ABIWORD_OMMLXSLTDIR': ABI_DATA + '/omml_xslt',
        'DEPS_CFLAGS': deps, 'BOOST_CPPFLAGS': '-I' + fw(boost), 'GOFFICE_BUILTIN_CPPFLAGS': '',
        'BASE_CPPFLAGS': '$(DEPS_CFLAGS) $(BOOST_CPPFLAGS) -I$(top_srcdir)',
        'AF_CPPFLAGS': '$(BASE_CPPFLAGS) ' + ' '.join('-I$(top_srcdir)/src/af/%s' % p for p in (
            'ev/gtk', 'ev/xp', 'gr/gtk', 'gr/xp', 'util/unix', 'util/xp', 'xap/gtk', 'xap/xp')),
        'TEXT_CPPFLAGS': '$(AF_CPPFLAGS) -I$(top_srcdir)/src/text/fmt/gtk -I$(top_srcdir)/src/text/fmt/xp '
                         '-I$(top_srcdir)/src/text/ptbl/xp',
        'IMPEXP_CPPFLAGS': '$(TEXT_CPPFLAGS) -I$(top_srcdir)/src/wp/impexp/gtk -I$(top_srcdir)/src/wp/impexp/xp',
        'WP_CPPFLAGS': '$(IMPEXP_CPPFLAGS) -I$(top_srcdir)/src/wp/ap/gtk -I$(top_srcdir)/src/wp/ap/xp '
                       '-I$(top_srcdir)/src/plugins',
        'PLUGIN_CFLAGS': '$(WP_CPPFLAGS) -DABI_DLL',
        'OPENXML_CFLAGS': '$(DEPS_CFLAGS) $(PLUGIN_CFLAGS) -DABI_PLUGIN_BUILTIN',
        'OPENDOCUMENT_CFLAGS': '$(DEPS_CFLAGS) $(PLUGIN_CFLAGS) -DABI_PLUGIN_BUILTIN',
    }
    # what make writes: the built-in plugins' lists, the resources, openxml's gperf table
    pgen = os.path.join(gen, 'src', 'plugins')
    write_if_changed(os.path.join(pgen, 'abi-builtin-plugins-decls.inc'), '\n' + ''.join(
        'extern "C" int abipgn_%s_register(XAP_ModuleInfo *);\n' % p for p in ABI_PLUGINS))
    write_if_changed(os.path.join(pgen, 'abi-builtin-plugins-calls.inc'), '\n' + ''.join(
        'abipgn_%s_register(pmi);\n' % p for p in ABI_PLUGINS))
    sgen = os.path.join(gen, 'src')
    for kind, out in (('--generate-header', 'abi-resources.h'), ('--generate-source', 'abi-resources.c')):
        tmp = os.path.join(sgen, out + '.new')
        r = subprocess.run([sys.executable, '-I', os.path.join(HERE, 'gresources.py'), '--sourcedir',
                            os.path.join(d, 'src'), '--target', tmp, '--c-name', 'abi', kind,
                            os.path.join(d, 'src', 'wp', 'main', 'gtk', 'resources.xml')], capture_output=True, text=True)
        if r.returncode:
            sys.exit('abiword: gresources: %s' % r.stderr)
        dest_f = os.path.join(sgen, out)
        if os.path.exists(dest_f) and open(dest_f, 'rb').read() == open(tmp, 'rb').read():
            os.remove(tmp)
        else:
            os.replace(tmp, dest_f)
    oxgen = os.path.join(gen, 'plugins', 'openxml')
    os.makedirs(oxgen, exist_ok=True)
    r = subprocess.run([os.path.join(hostw.BIN, 'gperf.exe'),
                        os.path.join(d, 'plugins', 'openxml', 'common', 'xp', 'OXML_LangToScriptConverter.gperf')],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('abiword: gperf: %s' % r.stderr)
    write_if_changed(os.path.join(oxgen, 'OXML_LangToScriptConverter.h'), r.stdout)
    # -fno-delete-null-pointer-checks: code of GCC's time that reaches a NULL test after a dereference keeps its test
    common = ['-I' + conf, '-DHAVE_CONFIG_H', '-std=gnu++14', '-Wno-deprecated-declarations', '-Wno-c++11-narrowing',
              '-Wno-register', '-Wno-reserved-user-defined-literal', '-fno-delete-null-pointer-checks', '-w',
              # libc++ has no generic char_traits: unsigned int's (UT_UCS4Char's) given here
              '-include', os.path.join(conf, 'ucs4_traits.h')]
    items, ui = [], []
    folders = [('src/' + f, None) for f in ABI_DIRS] + [('plugins/%s/%s' % (p, s), p) for p in ABI_PLUGINS
                                                           for s in ABI_PLUGIN_DIRS[p]]
    for folder, plugin in folders:
        here = os.path.join(d, *folder.split('/'))
        am = Am(os.path.join(here, 'Makefile.am'), ABI_CONDS, dict(subst, srcdir=fw(here)))
        lib = (am.words('noinst_LTLIBRARIES') or am.words('plugin_LTLIBRARIES'))[0]
        stem = re.sub(r'[^\w]', '_', lib)
        cpp = am.flags(stem + '_CPPFLAGS') or am.flags('AM_CPPFLAGS')
        fl = ['-I' + here, '-I' + os.path.join(gen, *folder.split('/')), '-I' + oxgen] + cpp
        for f in am.words(stem + '_SOURCES'):
            p = os.path.join(here, *f.split('/'))
            if not os.path.exists(p) and os.path.exists(p[:-4] + '_static.cpp'):
                p = p[:-4] + '_static.cpp'      # ap_wp_sidebar.cpp, their cdump's output: the archive's copy
            if f.endswith('.cpp'):
                items.append((p, common + fl))
            elif f.endswith('.c'):
                items.append((p, ['-I' + conf, '-DHAVE_CONFIG_H', '-w'] + fl))
        ui += [os.path.join(here, f) for f in am.words('ui_DATA')]
    am = Am(os.path.join(d, 'src', 'Makefile.am'), ABI_CONDS, dict(subst, srcdir=top + '/src'))
    lib_fl = am.flags('libabiword_%s_la_CPPFLAGS' % ABI_SERIES) + ['-I' + sgen]
    for f in am.words('libabiword_%s_la_SOURCES' % ABI_SERIES):
        p = f if os.path.isabs(f) else os.path.join(d, 'src', f)
        if f.endswith('.cpp'):
            items.append((p, common + lib_fl))
        elif f.endswith('.c'):
            items.append((os.path.join(sgen, os.path.basename(f)), ['-I' + conf, '-w'] + lib_fl))
    objs = nappgui.compile_all(items, os.path.join(obj, 'o'))
    libs = pkgconfig(env, '--libs', ABI_PKGS) + ['-lpng16', '-ljpeg', '-lz', '-lm']
    so = 'libabiword-%s.so' % ABI_SERIES               # -avoid-version
    rsp = os.path.join(obj, 'libabiword.rsp')          # (its objects: past Windows' 32 KB command line)
    open(rsp, 'w', encoding='utf-8').write('\n'.join('"%s"' % fw(o) for o in objs) + '\n')
    nappgui.link(['-shared', '-Wl,-soname,' + so, '-Wl,--export-dynamic', '-o', os.path.join(obj, so), '@' + rsp] + libs, so)
    main = nappgui.compile_all([(os.path.join(d, 'src', f) if not os.path.isabs(f) else f, common + lib_fl)
                                for f in am.words('abiword_SOURCES')], os.path.join(obj, 'main'))
    exe = os.path.join(obj, 'abiword')
    nappgui.link(['-fPIE', '-pie', '-o', exe] + main + ['-L' + obj, '-labiword-' + ABI_SERIES] + libs, 'abiword')
    pkg.put(dest, 'usr/lib/' + so, open(os.path.join(obj, so), 'rb').read())
    pkg.put(dest, 'usr/bin/abiword', open(exe, 'rb').read())
    # its data
    share = 'usr/share/abiword-' + ABI_SERIES
    for f in ui:
        pkg.put(dest, share + '/ui/' + os.path.basename(f), open(f, 'rb').read())
    for folder in ('user/wp', 'user/wp/templates', 'plugins/openxml/omml_xslt'):
        here = os.path.join(d, *folder.split('/'))
        am = Am(os.path.join(here, 'Makefile.am'), ABI_CONDS, dict(subst, srcdir=fw(here)))
        for k in list(am.vals):
            if k.endswith('_DATA'):
                where = am.expand('$(%sdir)' % k[:-len('_DATA')])
                for f in am.words(k):
                    pkg.put(dest, where.lstrip('/') + '/' + f, open(os.path.join(here, f), 'rb').read())
    pkg.put(dest, share + '/mime-info/abiword.keys', open(os.path.join(d, 'abiword.keys'), 'rb').read())
    n = 0
    for ll in sorted(os.listdir(os.path.join(REPO, 'gem', 'lang'))):
        cands = ABI_PO.get(ll, [ll, '%s-%s' % (ll, ll.upper())]) + sorted(
            os.path.basename(p)[:-3] for p in glob.glob(os.path.join(d, 'po', ll + '-*.po')))
        for c in cands:
            po = os.path.join(d, 'po', c + '.po')
            if os.path.exists(po):
                n += abi_strings(po, os.path.join(dest, *share.split('/'), 'strings', ll + '.strings'))
                break
    for f in glob.glob(os.path.join(d, 'icons', 'hicolor_apps_*')):
        theme, ctx, size, name = os.path.basename(f).split('_', 3)
        pkg.put(dest, 'usr/share/icons/%s/%s/%s/%s' % (theme, size, ctx, name), open(f, 'rb').read())
    print('abiword: %d objects, %d .ui files, %d strings' % (len(objs), len(ui), n))
