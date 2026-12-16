# userland.py - the listed userland: the slot's tree assembled from tools/userland.list and
# checked (D10, plan section 7; from the NetBSD edition's nbcheck.py)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\userland.py check     assemble into D:\claudelocal\gemx\out\disk\userland and check
#
# assemble(stage) puts every listed package's install tree (D:\claudelocal\gemx\out\pkg\NAME,
# from tools/pkg.py) into STAGE the D26 way: usr/bin, usr/sbin, bin and sbin into /System/bin,
# usr/lib into /System/lib, usr/libexec into /System/libexec, usr/share into /System/share, etc
# into /System/Settings.  Left out: headers, static and libtool archives, pkg-config and CMake
# files, manuals, info and docs (the Developer component's, X9), var (INIT makes Data's
# folders), the unversioned lib*.so links.  gemx-init adds INIT, the account tool, init/settings
# (into /System/Settings) and init/share (into /System/share), which replace a package's file of
# the same name.  It returns the spec lines for
# mke2fs (links, modes: programs and libraries 0755, files 0644, shadow 0600).
#
# check(stage, wanted) then fails on: a listed file missing; a link whose target isn't in the
# slot; an ELF program whose loader isn't /System/lib/ld-musl-ARCH.so.1, that has an RPATH or
# RUNPATH, that isn't position-independent, or that needs a library the slot lacks (DT_NEEDED
# by soname, in /System/lib or /System/GEM/lib, the loader's two folders); a set-uid or set-gid
# mode (none on GemX, plan section 8).
import os, posixpath, re, shutil, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw, sysroot  # noqa: E402

GEMX = hostw.GEMX
PKG = os.path.join(arch.OUT, 'pkg')          # (GEMX_ARCH's, X13a)
LIST = os.path.join(HERE, 'userland.list')
LOADER = '/System/lib/' + arch.LOADER
MAP = [('usr/bin/', 'System/bin/'), ('usr/sbin/', 'System/bin/'), ('bin/', 'System/bin/'), ('sbin/', 'System/bin/'),
       ('usr/libexec/', 'System/libexec/'), ('usr/lib/', 'System/lib/'), ('lib/', 'System/lib/'),
       ('usr/share/', 'System/share/'), ('etc/', 'System/Settings/')]
DROP_DIRS = ('usr/include/', 'usr/lib/pkgconfig/', 'usr/lib/cmake/', 'usr/share/man/', 'usr/share/info/',
             'usr/share/doc/', 'usr/share/aclocal/', 'usr/share/pkgconfig/', 'usr/share/gtk-doc/', 'var/',
             'usr/lib/icu/',                     # (ICU's build files for programs built against it, X10)
             'usr/share/help/')                  # (GNOME Help's pages: no Yelp on GemX, X11b)


def die(msg):
    sys.exit('userland: ' + msg)


def phases():
    """The list's phases a slot takes: GEMX_PHASES (X3,X8: the core before the first "# Xn:" header is X3),
    or all of them.  A new architecture (X13: arm64) grows phase by phase."""
    v = os.environ.get('GEMX_PHASES', '').replace(' ', '')
    if not v and arch.ARCH == 'riscv32':
        v = 'X3,X4,X5,X8'            # (X27g: RISC-V 32 the base system and GEM for now -- the user's limit)
    return set(v.upper().split(',')) if v else None


def skipped():
    """Packages a slot leaves out within its phases: GEMX_SKIP (wpe,gemx-wpe) -- a new architecture's piece not
    built yet, its phase's others tried meanwhile (X18: X11 on arm before ARMv7's WebKit).  Gates only."""
    v = os.environ.get('GEMX_SKIP', '').replace(' ', '')
    return set(v.split(',')) if v else set()


# packages whose line sits outside their phase's section (gemx-gem last in the list: GEM's files after the others')
PLACED = {'gemx-gem': 'X5'}


def read_list():
    """[(package, [wanted paths])] in the list's order, of the phases taken (phases()); a word "ARCH:x"
    (x86_64:intel-vaapi-driver, x86_64:/System/lib/libdrm_intel.so.1) is that architecture's alone."""
    out = []
    take, phase = phases(), 'X3'
    for line in open(LIST, encoding='utf-8'):
        m = re.match(r'#\s*(X\d+):', line)
        if m:
            phase = m.group(1)
        w = []
        for x in line.split('#', 1)[0].split():
            a = re.match(r'(x86_64|aarch64):(.*)', x)
            if a and a.group(1) != arch.ARCH:
                if not w:
                    break                           # (the package itself another architecture's)
                continue
            w.append(a.group(2) if a else x)
        if not w:
            continue
        always = w[0] in ('musl', 'llvm-runtime', 'gemx-init')
        if take is not None and PLACED.get(w[0], phase) not in take and not always:
            continue
        if w[0] in skipped():
            continue
        out.append((w[0], [(x if x.startswith('/') else '/System/bin/' + x).replace('-ARCH.', '-%s.' % arch.A.get('musl', arch.ARCH))
                           for x in w[1:]]))          # (ld-musl-ARCH.so.1: GEMX_ARCH's loader)
    return out


def slot_path(rel):
    """A package's path (usr/bin/ls) as the slot's (System/bin/ls), or None when it's left out."""
    rel = rel.replace('\\', '/')
    if any(rel.startswith(d) for d in DROP_DIRS) or rel.endswith(('.a', '.la')):
        return None
    for a, b in MAP:
        if rel.startswith(a):
            return b + rel[len(a):]
    return None


class Stage:
    def __init__(self, root):
        self.root = root
        self.links = {}                     # slot path -> target
        self.origin = {}                    # slot path -> package

    def put_file(self, src, rel, pkg):
        d = os.path.join(self.root, *rel.split('/'))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        if rel in self.origin and self.origin[rel] != pkg and pkg != 'gemx-init':
            die('%s comes from %s and %s' % (rel, self.origin[rel], pkg))
        self.links.pop(rel, None)
        shutil.copyfile(src, d)
        self.origin[rel] = pkg

    def put_link(self, rel, target, pkg):
        if rel in self.origin and self.origin[rel] != pkg:
            die('%s comes from %s and %s' % (rel, self.origin[rel], pkg))
        self.links[rel] = target
        self.origin[rel] = pkg


def spec_path(p):
    """a path in mke2fs's spec (patches/e2fsprogs-win): a space as fstab's \\040 ("Midnight Commander.axf")"""
    return p.replace(' ', '\\040')


def foreign_locale(rel):
    """a catalogue for a language GemX doesn't speak (D19: gem/lang's, GEM's own words; English is none)"""
    if not rel.startswith('System/share/locale/') or rel.count('/') < 4:
        return False                        # (a file of the folder itself: locale.alias)
    ll = rel.split('/')[3].split('_')[0].split('@')[0].split('.')[0]
    if not hasattr(foreign_locale, 'langs'):
        foreign_locale.langs = set(os.listdir(os.path.join(REPO, 'gem', 'lang')))
    return ll not in foreign_locale.langs


def l10n_fill(st, name, dest):
    """Gnumeric's, Claws Mail's, Geany's and AbiWord's translations filled from the free desktops' translators
    (tools/l10nfill.py, recipes/l10n; the user, 2026-11-22): each language GemX speaks with additions gets its
    catalogue merged -- the package's own entries and the additions -- over the package's"""
    import l10nfill
    work = os.path.join(PKG, '..', 'l10nfill')
    for ll in l10nfill.langs():
        if name in l10nfill.MO:
            r = l10nfill.program_mo(name, dest, ll, work)
            if r:
                st.put_file(r[0], 'System/share/locale/' + r[1], name)
        else:
            po = l10nfill.abiword_po(ll, work)
            if po:
                import abiword
                out = os.path.join(work, 'abiword', ll + '.strings')
                abiword.abi_strings(po, out)
                st.put_file(out, slot_path('usr/share/abiword-3.0/strings/%s.strings' % ll), name)


def add_package(st, name):
    import json
    dest = os.path.join(PKG, name)
    meta = os.path.join(PKG, name + '.json')
    if not os.path.exists(meta):
        die('%s is not built (py -I tools\\pkg.py %s)' % (name, name))
    for root, dirs, files in os.walk(dest):
        for f in files:
            p = os.path.join(root, f)
            if os.path.islink(p):
                continue
            rel = slot_path(os.path.relpath(p, dest))
            if rel and not foreign_locale(rel):
                st.put_file(p, rel, name)
    if name in ('gnumeric', 'abiword', 'claws', 'geany', 'mc', 'gtk3', 'glib'):
        l10n_fill(st, name, dest)
    import l10nfill                         # any other package's catalogues filled (recipes/l10n/NAME/DOMAIN, 2026-11-22)
    if os.path.isdir(os.path.join(l10nfill.L10N, name)):
        for ll in l10nfill.langs():
            for f, rel in l10nfill.merge_mo(name, dest, ll, os.path.join(PKG, '..', 'l10nfill')):
                st.put_file(f, 'System/share/locale/' + rel, name)
    for line in json.load(open(meta))['links']:
        _, path, target = line.split(' ', 2)
        rel = slot_path(path.lstrip('/'))
        if not rel:
            continue
        base = posixpath.basename(rel)
        if rel.startswith('System/lib/') and base.startswith('lib') and base.endswith('.so'):
            continue                        # the unversioned development link
        if target.startswith('/'):
            target = '/' + (slot_path(target.lstrip('/')) or target.lstrip('/'))
        else:
            # a relative link whose folder moved (etc -> System/Settings is a level deeper): its
            # target found in the package's own tree, mapped, and reached again from the new place
            pkg_target = posixpath.normpath(posixpath.join(posixpath.dirname(path.lstrip('/')), target))
            mapped = slot_path(pkg_target)
            if mapped:
                target = posixpath.relpath(mapped, posixpath.dirname(rel))
                # a link in /System/Settings to outside it: absolute -- /etc is a link to it, and fontconfig
                # resolves its conf.d's links as text from /etc (../../../share became /share, X11b2)
                if rel.startswith('System/Settings/') and not mapped.startswith('System/Settings/'):
                    target = '/' + mapped
        st.put_link(rel, target, name)


def add_musl(st):
    lib = os.path.join(sysroot.SYSROOT, 'usr', 'lib', 'libc.so')
    st.put_file(lib, 'System/lib/libc.so', 'musl')
    st.put_link('System/lib/' + arch.LOADER, 'libc.so', 'musl')


def add_llvm_runtime(st, needed):
    """libunwind, libc++abi, libc++: each only when a program in the slot needs it."""
    lib = os.path.join(sysroot.SYSROOT, 'usr', 'lib')
    for so in ('libunwind.so.1', 'libc++abi.so.1', 'libc++.so.1'):
        if so in needed:
            real = os.path.realpath(os.path.join(lib, so))
            st.put_file(real, 'System/lib/' + os.path.basename(real), 'llvm-runtime')
            if os.path.basename(real) != so:
                st.put_link('System/lib/' + so, os.path.basename(real), 'llvm-runtime')


def gemx_programs():
    """INIT, the account tool, sessiond and admind, built for GemX from init/ (plan section 9's flags)."""
    import pkg
    env = pkg.tool_env()
    out = os.path.join(arch.OBJ, 'gemx-init')
    os.makedirs(out, exist_ok=True)
    cc = env['CC'].split()
    exe = shutil.which(cc[0], path=env['PATH'])
    built = {}
    # the updater (X8c) with the system's signatures (sysseal.c) on OpenSSL and zlib
    extra = {'update': (['sysseal.c'], ['-lcrypto', '-lz']), 'bootscreen': ([], ['-lz']),
             'sysinstall': ([], ['-lcrypto', '-lz'])}
    for name in ('init', 'account', 'sessiond', 'admind', 'update', 'sandbox', 'mediad', 'bootscreen', 'sysinstall', 'doas'):
        o = os.path.join(out, name)
        more, libs = extra.get(name, ([], []))
        cmd = ([exe] + cc[1:] + env['CFLAGS'].split() + ['-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
               '-fPIE', '-pie'] + env['LDFLAGS'].split() + [os.path.join(REPO, 'init', s) for s in [name + '.c'] + more] +
               libs + ['-o', o])
        import subprocess
        if subprocess.run(cmd, env=env).returncode:
            die('building init/%s.c failed' % name)
        built[name] = o
    return built


def add_gemx_tos(st):
    """libtos (lib/tos, tools/gemx.py) in /System/GEM/lib: GEMDOS, the BIOS and the XBIOS (X3);
    EmuCon (cli/), its console, in /System/GEM/bin."""
    import gemx
    out = gemx.libtos()
    st.put_file(os.path.join(out, 'libtos.so.0'), 'System/GEM/lib/libtos.so.0', 'gemx-tos')
    st.put_file(os.path.join(out, 'libdsp56k.so.0'), 'System/GEM/lib/libdsp56k.so.0', 'gemx-tos')    # the Falcon's DSP (Hatari's)
    st.put_file(gemx.emucon(), 'System/GEM/bin/EmuCon', 'gemx-tos')


def add_gemx_gem(st):
    """GEM (gem/, tools/gemx.py): libvdi, libaes, libgem in /System/GEM/lib, GEM.PRG, the server, in
    /System/GEM/libexec (X5)."""
    import gemx
    out = gemx.gem()
    for n in ('libvdi', 'libaes', 'libgem'):
        st.put_file(os.path.join(out, n + '.so.0'), 'System/GEM/lib/%s.so.0' % n, 'gemx-gem')
    # the GEM libraries beyond gemlib, the bare-metal edition's (tools/gemlibs.py): CF-Lib, WinDom, FlyDials, BGI
    import gemlibs
    gemlibs.libs()
    for n in gemlibs.LIBS:
        st.put_file(os.path.join(out, 'lib%s.so.0' % n), 'System/GEM/lib/lib%s.so.0' % n, 'gemx-gem')
    st.put_file(os.path.join(out, 'GEM.PRG'), 'System/GEM/libexec/GEM.PRG', 'gemx-gem')
    st.put_file(os.path.join(out, 'CALC.PRG'), 'System/GEM/share/accessories/CALC.PRG', 'gemx-gem')
    st.put_file(os.path.join(out, 'GEMVDI.PRG'), 'System/GEM/libexec/GEMVDI.PRG', 'gemx-gem')
    st.put_file(os.path.join(out, 'LOGIN.PRG'), 'System/GEM/libexec/LOGIN.PRG', 'gemx-gem')
    # openurl and GIO's handler for http, https and HTML that runs it (X10e, D20)
    st.put_file(os.path.join(out, 'openurl'), 'System/GEM/libexec/openurl', 'gemx-gem')
    for f in ('gemx-web.desktop', 'mimeapps.list'):
        st.put_file(os.path.join(REPO, 'gem', 'openurl', f), 'System/share/applications/' + f, 'gemx-gem')
    st.put_file(os.path.join(out, 'VNCSRV.PRG'), 'System/GEM/libexec/VNCSRV.PRG', 'gemx-gem')
    st.put_file(os.path.join(out, 'GEM68.PRG'), 'System/GEM/libexec/GEM68.PRG', 'gemx-gem')   # (X12)
    st.put_file(os.path.join(out, 'ATARIRUN.PRG'), 'System/GEM/libexec/ATARIRUN.PRG', 'gemx-gem')   # (X15c)
    for f in ('ASSIGN.SYS', 'libmeta.so'):          # the VDI's drivers: GEMVDI's table, META.SLB
        st.put_file(os.path.join(out, f), 'System/GEM/share/vdi/' + f, 'gemx-gem')
    # the keyboards' layouts but US (built in), from EmuTOS's tables (gem/kbd, tools/mkkbd.py)
    import subprocess
    kbd = os.path.join(out, 'keymaps')
    subprocess.run([sys.executable, '-I', os.path.join(HERE, 'mkkbd.py'), kbd], check=True, capture_output=True)
    for f in sorted(os.listdir(kbd)):
        st.put_file(os.path.join(kbd, f), 'System/GEM/share/keymaps/' + f, 'gemx-gem')

    def put_tree(src, rel):
        for root, dirs, files in os.walk(src):
            sub = os.path.relpath(root, src).replace(os.sep, '/')
            for f in files:
                st.put_file(os.path.join(root, f), rel + ('' if sub == '.' else '/' + sub) + '/' + f, 'gemx-gem')

    # the Desktop (X5f): GEM's own bundle; libaes's words; the system's applications (/Applications' lower half)
    desk = gemx.desktop()
    put_tree(os.path.join(desk, 'Desktop.axf'), 'System/GEM/libexec/Desktop.axf')
    put_tree(os.path.join(desk, 'locale'), 'System/share/locale')
    st.put_file(os.path.join(desk, 'appinst'), 'System/bin/appinst', 'gemx-gem')
    st.put_file(os.path.join(desk, 'sysinfo'), 'System/bin/sysinfo', 'gemx-gem')     # (System Info as text)
    st.put_file(os.path.join(desk, 'PRINTD.PRG'), 'System/GEM/libexec/PRINTD.PRG', 'gemx-gem')
    apps = gemx.apps()
    for b in sorted(os.listdir(apps)):
        put_tree(os.path.join(apps, b), 'System/GEM/Applications/' + b)


# fonts/ in /System/Fonts (D26) under the names GEM's VDI and AES know (the NetBSD edition's: 8.3, the bare-metal edition's); fontconfig
# finds them by what they hold
FONTS = [('noto/NotoSans-Regular.ttf', 'NOTOSANS.TTF'), ('noto/NotoSans-Bold.ttf', 'NOTOSANB.TTF'),
         ('noto/OFL.txt', 'OFL-NOTO.TXT'), ('unifont/unifont-18.0.01.otf', 'UNIFONT.OTF'),
         ('unifont/OFL.txt', 'OFL-UNIFONT.TXT'), ('fira/FiraCode-Regular.ttf', 'FIRACODE.TTF'),
         ('fira/FiraCode-Bold.ttf', 'FIRACODB.TTF'), ('fira/FiraCode-Light.ttf', 'FIRACODL.TTF'),
         ('fira/FiraCode-Medium.ttf', 'FIRACODM.TTF'), ('fira/FiraCode-SemiBold.ttf', 'FIRACODS.TTF'),
         ('fira/FiraCode-Retina.ttf', 'FIRACODR.TTF'), ('fira/OFL.txt', 'OFL-FIRA.TXT')]
# the Liberation fonts (OFL, 2026-11-21): Arial's, Times New Roman's and Courier New's widths, the VDI's aliases' (Arial,
# Times New Roman, Courier New); LIBSANSR, LIBSANSB, LIBSANSI, LIBSANSZ ... -- the VDI's R, B, I, Z: a style's bold
FONTS += [('liberation/Liberation%s-%s.ttf' % (fam, sty), 'LIB%s%s.TTF' % (short, k))
          for fam, short in (('Sans', 'SANS'), ('Serif', 'SERF'), ('Mono', 'MONO'))
          for sty, k in (('Regular', 'R'), ('Bold', 'B'), ('Italic', 'I'), ('BoldItalic', 'Z'))]
FONTS += [('liberation/LICENSE', 'OFL-LIB.TXT')]
# Liberation Sans Narrow (1.07.5, the last made; GPL-2 with Red Hat's font exception, 2026-11-21): Arial Narrow's and
# Helvetica Narrow's widths, the VDI's aliases'; LIBNARWR, B, I, Z
FONTS += [('liberation-narrow/LiberationSansNarrow-%s.ttf' % sty, 'LIBNARW%s.TTF' % k)
          for sty, k in (('Regular', 'R'), ('Bold', 'B'), ('Italic', 'I'), ('BoldItalic', 'Z'))]
FONTS += [('liberation-narrow/License.txt', 'GPL-LIBN.TXT'), ('liberation-narrow/COPYING', 'GPL-2.TXT')]


def add_gemx_fonts(st):
    """the fonts (FONTS) in /System/Fonts; GEM's themes (gem/themes/*.theme) in /System/GEM/share/themes, and
    their GTK pairs (D18: gem/themes/gtk/TOS-X4, Mac-OS-9) in /System/share/themes (X6)."""
    for src, name in FONTS:
        st.put_file(os.path.join(REPO, 'fonts', *src.split('/')), 'System/Fonts/' + name, 'gemx-fonts')
    themes = os.path.join(REPO, 'gem', 'themes')
    for f in sorted(os.listdir(themes)):
        if f.endswith('.theme'):
            st.put_file(os.path.join(themes, f), 'System/GEM/share/themes/' + f, 'gemx-fonts')
    gtk = os.path.join(themes, 'gtk')
    for root, dirs, files in os.walk(gtk):
        rel = os.path.relpath(root, gtk).replace(os.sep, '/')
        for f in files:
            st.put_file(os.path.join(root, f), 'System/share/themes/%s/%s' % (rel, f), 'gemx-fonts')


# the system's applications whose program is a package's (X6): NAME.axf in /System/GEM/Applications, NAME.prg a
# link to the program, its NAME.inf and a TOS4 icon (recipes/PKG/icon.txt, the NetBSD edition's) -- kind = console: the
# Desktop opens it in a Console window, which closes when it ends
LINK_BUNDLES = [('Midnight Commander', 'System/bin/mc', 'org.midnight-commander.mc', 'mc', 'console',
                 'Midnight Commander, GNU mc (GPL-3.0-or-later), in a Console window'),
                # (the ported programs keep their own names, the user's decision of 2026-11-22: GemX's own apps are
                # named for what they do, a port is called what it is)
                ('Gnumeric', 'System/bin/gnumeric', 'org.gnome.gnumeric', 'gnumeric', None,
                 'Gnumeric 1.12.61 on goffice 0.10.61 (GPL-2.0-or-later); xlsx, ods, csv (D23)'),
                ('Claws Mail', 'System/bin/claws-mail', 'org.claws-mail.claws-mail', 'claws', None,
                 'Claws Mail 4.3.1 (GPL-3.0-or-later) on GnuTLS and libetpan; IMAP, POP3, SMTP, HTML (D23)'),
                ('AbiWord', 'System/bin/abiword', 'com.abisource.abiword', 'abiword', None,
                 'AbiWord 3.0.8 with wv 1.2.9 (GPL-2.0-or-later); docx, odt, rtf, doc (D23)'),
                ('NetsurfWPE', 'System/bin/netsurf-wpe', 'org.gemx.netsurf-wpe', 'netsurf-wpe', None,
                 "NetsurfWPE: NetSurf 3.11's GTK 3 front end with WPE WebKit 2.54 as its engine (D20; GPL-2.0, LGPL-2.1)")]


# the documents each opens (its NAME.inf's types: the Desktop opens them with it, X11f0)
LINK_TYPES = {'AbiWord': '*.doc,*.docx,*.odt,*.rtf,*.abw,*.wpd', 'Gnumeric': '*.xls,*.xlsx,*.ods,*.csv,*.gnumeric',
              'Claws Mail': '*.eml'}


def add_link_bundles(st):
    import mkicons
    for nat, prog, ident, pkg, kind, note in LINK_BUNDLES:
        # (the program a file or a link: links are spec lines, not in the stage -- gnumeric is one, X11b)
        if not os.path.exists(os.path.join(st.root, *prog.split('/'))) and prog not in st.links:
            continue
        b = 'System/GEM/Applications/%s.axf/' % nat
        st.put_link(b + nat + '.prg', '/' + prog, pkg)
        inf = os.path.join(arch.OBJ, 'bundles', nat + '.inf')
        os.makedirs(os.path.dirname(inf), exist_ok=True)
        open(inf, 'w', encoding='utf-8', newline='\n').write(
            '# %s\nid = %s\nname = %s\nicon = %s.ico\n%s%s' % (note, ident, nat, pkg, 'kind = %s\n' % kind if kind else '',
                                                             'types = %s\n' % LINK_TYPES[nat] if nat in LINK_TYPES else ''))
        st.put_file(inf, b + nat + '.inf', pkg)
        ico = os.path.join(arch.OBJ, 'bundles', pkg + '.ico')
        mkicons.make(os.path.join(REPO, 'recipes', pkg, 'icon.txt'), ico)
        st.put_file(ico, b + 'RESOURCE/%s.ico' % pkg, pkg)


def add_gemx_netsurf(st):
    """NetSurf's engine (tools/netsurf.py, X6): libnetsurf.so.0 and libnsembed.so.0 in /System/lib, its resources
    in /System/share/netsurf -- NetSurf.axf (apps/netsurf, an AESXCL application: gemx-aesxcl) shows its pages,
    in place of NetSurf's GTK 3 program since 2026-11-17; NetsurfWPE shares the resources"""
    import netsurf
    out = netsurf.OUT
    if netsurf.stale():                     # (missing, or older than recipes/netsurf's sources)
        netsurf.build()
    for f in ('libnetsurf.so.0', 'libnsembed.so.0'):
        st.put_file(os.path.join(out, 'lib', f), 'System/lib/' + f, 'gemx-netsurf')
    share = os.path.join(out, 'share', 'netsurf')
    for root, dirs, files in os.walk(share):
        rel = os.path.relpath(root, share).replace(os.sep, '/')
        for f in files:
            st.put_file(os.path.join(root, f), 'System/share/netsurf/' + ('' if rel == '.' else rel + '/') + f,
                        'gemx-netsurf')
    import l10nfill                         # its Messages in every language GemX speaks: the free desktops' words
    for ll in l10nfill.langs():             # where NetSurf has none (tools/l10nfill.py; the user, 2026-11-22)
        m = l10nfill.netsurf_messages(ll, os.path.join(PKG, '..', 'l10nfill'))
        if m:
            st.put_file(m, 'System/share/netsurf/%s/Messages' % ll, 'gemx-netsurf')


def add_gemx_tvision(st):
    """Turbo Vision (tools/tvision.py): libtvision.so.0 in /System/lib, tvdemo, tvedit and tvhello in /System/bin
    (programs for a terminal: the Console window, an SSH session), tvdemo's help file in /System/share/tvision"""
    import tvision
    out = tvision.OUT
    if not os.path.exists(os.path.join(out, 'bin', 'tvdemo')):
        tvision.main(['all'])
    st.put_file(os.path.join(out, 'lib', 'libtvision.so.0'), 'System/lib/libtvision.so.0', 'gemx-tvision')
    for n in tvision.DEMOS:
        st.put_file(os.path.join(out, 'bin', n), 'System/bin/' + n, 'gemx-tvision')
    st.put_file(os.path.join(out, 'share', 'tvision', 'demohelp.h32'), 'System/share/tvision/demohelp.h32',
                'gemx-tvision')


def add_gemx_aesxcl(st):
    """AESXCL (tools/aesxcl.py, X22, D49): AES-X's components -- the VCL's controls as AES objects --
    libaesxcl.so.0 in /System/GEM/lib, beside libaes, and libaxcode.so.0 (TCodeEdit: Scintilla in the control); its
    headers and commands are the devkit's"""
    import aesxcl
    aesxcl.current()                    # (X27h: built again when the pin moves, not only when missing)
    so = os.path.join(aesxcl.OUT, 'lib', 'libaesxcl.so.0')
    st.put_file(so, 'System/GEM/lib/libaesxcl.so.0', 'gemx-aesxcl')
    code = os.path.join(aesxcl.OUT, 'lib', 'libaxcode.so.0')     # (TCodeEdit, AES-X's A7c: only its programs load it)
    st.put_file(code, 'System/GEM/lib/libaxcode.so.0', 'gemx-aesxcl')
    # B14b: AES-X's colour schemes, NAME.colors -- THEME.INF's `colors =`, TCodeEdit's, Notepad's, the console's
    for f in aesxcl.colors():
        st.put_file(f, 'System/GEM/share/colors/' + os.path.basename(f), 'gemx-aesxcl')
    # GemX's own applications on it (tools/axapps.py, X22): Name.axf among the system's, /System/GEM/Applications
    import axapps
    take = phases()
    names = None if take is None or 'X11' in take else [n for n in axapps.APPS if n in axapps.X6_APPS]
    if names is None:                       # (X11's apps and libpim on X11's libraries; X6 alone: Notepad, NetSurf)
        import pim
        st.put_file(pim.lib(), 'System/GEM/lib/libpim.so.0', 'gemx-aesxcl')        # (X11d: Calendar, Contacts)
        st.put_file(os.path.join(pim.LIB, 'pimsync'), 'System/bin/pimsync', 'gemx-aesxcl')
    if names == []:
        return
    out = axapps.apps(names)
    # only the bundles named (axapps' OUT keeps what earlier builds left there: the .gbx ones before D51)
    bundles = {axapps.natural(n) + '.axf' for n in (axapps.APPS if names is None else names)}
    for root, dirs, files in os.walk(out):
        rel = os.path.relpath(root, out).replace(os.sep, '/')
        if rel == '.' or rel.split('/')[0] not in bundles:
            continue
        for f in files:
            st.put_file(os.path.join(root, f), 'System/GEM/Applications/%s/%s' % (rel, f), 'gemx-aesxcl')


def add_gemx_wpe(st):
    """WPE WebKit on GEM (tools/wpegem.py, X10d): the "gemx" WPEPlatform module in
    /System/lib/wpe-platform-2.0/modules, NetsurfWPE in /System/bin (NetsurfWPE.axf a link bundle)"""
    import wpegem
    out = wpegem.OUT
    if not os.path.exists(os.path.join(out, 'bin', 'netsurf-wpe')):
        wpegem.build()
    st.put_file(os.path.join(out, 'lib', 'wpe-platform-2.0', 'modules', 'libwpe-platform-gemx.so'),
                'System/lib/wpe-platform-2.0/modules/libwpe-platform-gemx.so', 'gemx-wpe')
    st.put_file(os.path.join(out, 'bin', 'netsurf-wpe'), 'System/bin/netsurf-wpe', 'gemx-wpe')


def boot_image():
    """The boot screen (doc/images/gemx-boot.png) in bootscreen's form (tools/bootimage.py), made once for
    each version of the PNG (the same for every architecture)."""
    import bootimage, hashlib
    h = hashlib.sha256(open(bootimage.PNG, 'rb').read()).hexdigest()[:16]
    out = os.path.join(hostw.GEMX, 'obj', 'boot', 'boot-%s.img' % h)
    if not os.path.exists(out):
        bootimage.make(bootimage.PNG, out + '.tmp')
        os.replace(out + '.tmp', out)
    return out


def add_gemx_init(st):
    built = gemx_programs()
    st.put_file(built['init'], 'System/libexec/init', 'gemx-init')
    st.put_file(built['account'], 'System/libexec/account', 'gemx-init')
    st.put_file(built['sessiond'], 'System/libexec/sessiond', 'gemx-init')
    st.put_file(built['admind'], 'System/libexec/admind', 'gemx-init')
    st.put_file(built['doas'], 'System/bin/doas', 'gemx-init')          # (an admin's command as root, by admind: X28g)
    st.put_file(built['update'], 'System/libexec/update', 'gemx-init')
    st.put_file(built['sysinstall'], 'System/libexec/sysinstall', 'gemx-init')     # (the installer's, X24c)
    st.put_file(built['sandbox'], 'System/libexec/sandbox', 'gemx-init')
    st.put_file(built['mediad'], 'System/libexec/mediad', 'gemx-init')
    st.put_file(built['bootscreen'], 'System/libexec/bootscreen', 'gemx-init')
    st.put_file(boot_image(), 'System/share/boot/boot.img', 'gemx-init')
    if arch.A['efi_boot'] and arch.ARCH != 'riscv64':   # (the ESP's boot program; the updater copies it from
        import efiboot                      # here; the 32-bit Pis start from their firmware, X18; RISC-V 64: mkdisk.py)
        st.put_file(efiboot.build(), 'System/share/boot/GEMXBOOT.EFI', 'gemx-init')
    if arch.PC:                             # (X24e: GemX's BIOS code, which the updater writes on the disk)
        import biosboot
        mbr, loader = biosboot.build()
        st.put_file(mbr, 'System/share/boot/biosmbr.bin', 'gemx-init')
        st.put_file(loader, 'System/share/boot/gemxbios.bin', 'gemx-init')
        import macicon                      # (X24d: the Mac's boot picker's icon, the updater keeps it on the ESP)
        st.put_file(macicon.build(os.path.join(arch.OBJ, 'macicon', 'VolumeIcon.icns')),
                    'System/share/boot/VolumeIcon.icns', 'gemx-init')
    st.put_link('System/bin/poweroff', '../libexec/init', 'gemx-init')
    st.put_link('System/bin/reboot', '../libexec/init', 'gemx-init')
    # the machine's time zone (X11d0): /etc/localtime, a link to admind's TIMEZONE setting in Data; none: UTC
    st.put_link('System/Settings/localtime', '/var/db/gem/localtime', 'gemx-init')
    for sub, to in (('settings', 'System/Settings/'), ('share', 'System/share/')):
        top = os.path.join(REPO, 'init', sub)
        for root, dirs, files in os.walk(top):
            for f in files:
                rel = os.path.relpath(os.path.join(root, f), top).replace(os.sep, '/')
                st.put_file(os.path.join(root, f), to + rel, 'gemx-init')


# ---- ELF ----------------------------------------------------------------------------------------
def elf_info(path):
    """None for a file that isn't an ELF of the machine's class (64-bit; 32-bit on 32-bit ARM, X18); else
    {type, interp, needed, soname, rpath}."""
    with open(path, 'rb') as f:
        data = f.read()
    wide = arch.WIDE
    if data[:4] != b'\x7fELF' or data[4] != (2 if wide else 1):
        return None
    e_type = struct.unpack_from('<H', data, 16)[0]
    phoff = struct.unpack_from('<Q' if wide else '<I', data, 32 if wide else 28)[0]
    phentsize, phnum = struct.unpack_from('<HH', data, 54 if wide else 42)
    info = {'type': e_type, 'interp': None, 'needed': [], 'soname': None, 'rpath': False, 'wx': False,
            'execstack': False}
    loads, dyn = [], None
    for i in range(phnum):
        if wide:
            p_type, p_flags, p_offset, p_vaddr, _, p_filesz, _, _ = struct.unpack_from('<IIQQQQQQ', data,
                                                                                     phoff + i * phentsize)
        else:                                           # (ELF32: the flags after the sizes)
            p_type, p_offset, p_vaddr, _, p_filesz, _, p_flags, _ = struct.unpack_from('<IIIIIIII', data,
                                                                                     phoff + i * phentsize)
        if p_type == 1 and (p_flags & 3) == 3:         # X8d's W^X: a segment both writable and executable
            info['wx'] = True
        if p_type == 0x6474e551 and p_flags & 1:        # PT_GNU_STACK asking for an executable stack
            info['execstack'] = True
        if p_type == 3:
            info['interp'] = data[p_offset:p_offset + p_filesz].rstrip(b'\0').decode()
        elif p_type == 1:
            loads.append((p_vaddr, p_offset, p_filesz))
        elif p_type == 2:
            dyn = (p_offset, p_filesz)
    if not dyn:
        return info
    entries, strtab = [], None
    for k in range(0, dyn[1], 16 if wide else 8):
        tag, val = struct.unpack_from('<qQ' if wide else '<iI', data, dyn[0] + k)
        if tag == 0:
            break
        entries.append((tag, val))
        if tag == 5:
            strtab = val
    off = next((o + strtab - v for v, o, s in loads if v <= strtab < v + s), None)
    s = lambda v: data[off + v:data.index(b'\0', off + v)].decode()
    for tag, val in entries:
        if tag == 1:
            info['needed'].append(s(val))
        elif tag == 14:
            info['soname'] = s(val)
        elif tag in (15, 29):
            info['rpath'] = True
    return info


# ---- assembling, checking -----------------------------------------------------------------------
def walk_files(root):
    for r, dirs, files in os.walk(root):
        for f in files:
            yield os.path.relpath(os.path.join(r, f), root).replace(os.sep, '/')


def assemble(stage):
    """The slot's userland into STAGE (which the caller made with the D26 folders); returns
    (spec lines, wanted paths)."""
    st = Stage(stage)
    wanted = []
    names = read_list()
    for name, want in names:
        wanted += want
        if name == 'musl':
            add_musl(st)
        elif name == 'gemx-tos':
            add_gemx_tos(st)
        elif name == 'gemx-fonts':
            add_gemx_fonts(st)
        elif name == 'gemx-gem':
            add_gemx_gem(st)
        elif name == 'gemx-netsurf':
            add_gemx_netsurf(st)
        elif name == 'gemx-wpe':
            add_gemx_wpe(st)
        elif name == 'gemx-tvision':
            add_gemx_tvision(st)
        elif name == 'gemx-aesxcl':
            add_gemx_aesxcl(st)
        elif name not in ('gemx-init', 'llvm-runtime'):
            add_package(st, name)
    if any(n == 'gemx-init' for n, _ in names):
        add_gemx_init(st)                   # last: its settings replace the packages' files
    import licenses, mkdisk                 # X24f: every part's terms, /System/share/licenses
    print('userland: licenses: %d files' % licenses.stage(st, licenses.parts([n for n, _ in names]), mkdisk.SYSTEM_VERSION))
    add_link_bundles(st)
    # X6: every package's GSettings schemas compiled into one gschemas.compiled (tools/gschemas.py: GLib's
    # glib-compile-schemas, which a cross build doesn't run)
    sdir = os.path.join(stage, 'System', 'share', 'glib-2.0', 'schemas')
    if os.path.isdir(sdir) and any(f.endswith('.gschema.xml') for f in os.listdir(sdir)):
        import subprocess
        subprocess.run([sys.executable, '-I', os.path.join(HERE, 'gschemas.py'), '--targetdir', sdir, sdir], check=True)
        st.origin['System/share/glib-2.0/schemas/gschemas.compiled'] = 'gemx-init'
    needed = set()
    for rel in walk_files(stage):
        info = elf_info(os.path.join(stage, *rel.split('/')))
        if info:
            needed.update(info['needed'])
    if any(n == 'llvm-runtime' for n, _ in names):
        add_llvm_runtime(st, needed)
    spec = []
    for rel in sorted(walk_files(stage)):
        p = os.path.join(stage, *rel.split('/'))
        mode = '0644'
        if rel.startswith(('System/bin/', 'System/libexec/', 'System/GEM/bin/', 'System/GEM/libexec/')) or \
                elf_info(p) is not None or open(p, 'rb').read(2) == b'#!':
            mode = '0755'
        if rel == 'System/Settings/shadow':
            mode = '0600'
        spec.append('m /%s %s 0 0' % (spec_path(rel), mode))
    for rel, target in sorted(st.links.items()):
        spec.append('l /%s %s' % (spec_path(rel), spec_path(target)))
    st.spec = spec
    return st, wanted


def check(st, wanted):
    stage = st.root
    files = set(walk_files(stage))
    links = st.links
    problems = []

    def exists(rel, depth=0):
        if rel in files:
            return True
        if rel in links and depth < 16:
            t = links[rel]
            nxt = t.lstrip('/') if t.startswith('/') else posixpath.normpath(posixpath.join(posixpath.dirname(rel), t))
            for a, b in (('usr/', 'System/'), ('bin/', 'System/bin/'), ('etc/', 'System/Settings/')):
                if nxt.startswith(a):
                    nxt = b + nxt[len(a):]
            return exists(nxt, depth + 1)
        return os.path.isdir(os.path.join(stage, *rel.split('/')))

    for w in wanted:
        if not exists(w.lstrip('/')):
            problems.append('listed but missing: ' + w)
    for rel in links:
        # (a link into Data, /var: what it names is the machine's, made there -- /etc/localtime, X11d0)
        if links[rel].startswith('/var/'):
            continue
        if not exists(rel):
            problems.append('link to nothing: /%s -> %s' % (rel, links[rel]))
    libs = {posixpath.basename(r) for r in files | set(links) if r.startswith(('System/lib/', 'System/GEM/lib/'))}
    elves = 0
    for rel in sorted(files):
        info = elf_info(os.path.join(stage, *rel.split('/')))
        if not info:
            continue
        elves += 1
        if info['interp'] and info['interp'] != LOADER:
            problems.append('/%s: loader %s' % (rel, info['interp']))
        if info['type'] != 3:
            problems.append('/%s: not position-independent (ELF type %d)' % (rel, info['type']))
        if info['rpath']:
            problems.append('/%s: has an RPATH/RUNPATH' % rel)
        # W^X (X8d, measured 2026-11-16: none of the slot's 445 programs and libraries needed either):
        # held at the build, since mainline has no PaX MPROTECT; JITs map their code twice (X10)
        if info['wx']:
            problems.append('/%s: a segment both writable and executable' % rel)
        if info['execstack']:
            problems.append('/%s: asks for an executable stack' % rel)
        for n in info['needed']:
            if n not in libs:
                problems.append('/%s needs %s, not in the slot' % (rel, n))
    for line in st.spec:
        if line.startswith('m ') and int(line.split()[2], 8) & 0o6000:
            problems.append('set-uid/set-gid: ' + line)
    return problems, elves


def main(argv):
    if argv != ['check']:
        die('usage: userland.py check')
    stage = os.path.join(arch.OUT, 'disk', 'userland')
    if os.path.isdir(stage):
        hostw.rmtree(stage)
    os.makedirs(stage)
    st, wanted = assemble(stage)
    problems, elves = check(st, wanted)
    for p in problems:
        print('userland: ' + p)
    print('userland: %d files, %d links, %d ELF files; %s' % (len(set(walk_files(stage))), len(st.links), elves,
                                                           'FAILED' if problems else 'checked'))
    sys.exit(1 if problems else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
