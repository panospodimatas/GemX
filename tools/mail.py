# mail.py - Mail: libetpan 1.9.4 without configure (X11c; the NetBSD edition's N17c)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# tools/pkg.py's custom recipe 'libetpan' calls build_etpan() here.  Claws Mail itself, GMP, nettle, GnuTLS and
# gumbo are ordinary pkg.py recipes (their archives carry configure or meson.build).
#
# libetpan's archive is a git tag: no configure (its autogen.sh wants autoconf, automake and libtool).  Its
# configuration is recipes/libetpan/config.h, written by hand from configure.ac's answers; its sources and flags
# are its Makefile.am files' (abiword.Am), from src/ down their SUBDIRS; libetpan-config.h is made as its make
# makes it, and its public headers gathered in include/libetpan as its "prepare" step links them.
import os, re, shlex, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import nappgui, pkg  # noqa: E402
from abiword import Am, write_if_changed  # noqa: E402

fw = lambda p: p.replace('\\', '/')

ETPAN_VER = '1.9.4'
ETPAN_API = {'API_CURRENT': '25', 'API_REVISION': '0', 'API_COMPATIBILITY': '20', 'VERSION_MAJOR': '1',
             'VERSION_MINOR': '9', 'REENTRANT': '1'}


def build_etpan(src, obj, dest, env, runner):
    """libetpan.so.20 (libtool's Linux numbering of -version-info 25:0:5: current - age), Claws Mail's IMAP, POP3,
    NNTP and SMTP, on OpenSSL and zlib"""
    so = 'libetpan.so.20'
    gen = os.path.join(obj, 'gen')
    hdir = os.path.join(gen, 'include', 'libetpan')
    os.makedirs(hdir, exist_ok=True)
    write_if_changed(os.path.join(gen, 'config.h'),
                     open(os.path.join(REPO, 'recipes', 'libetpan', 'config.h'), encoding='utf-8').read())
    ver = open(os.path.join(src, 'src', 'main', 'libetpan_version.h.in'), encoding='utf-8').read()
    write_if_changed(os.path.join(gen, 'src', 'main', 'libetpan_version.h'),
                     re.sub(r'@(\w+)@', lambda m: ETPAN_API[m.group(1)], ver))
    # libetpan-config.h: cat libetpan-config.h.in | $(CPP) -I. - | sed '/^#/d;/^[ \t]*$/d;s/^@/#/'
    cc = env['CC'].split()
    exe = pkg.shutil.which(cc[0], path=env['PATH']) or cc[0]
    r = subprocess.run([exe] + cc[1:] + ['-E', '-I' + gen, '-x', 'c', os.path.join(src, 'libetpan-config.h.in')],
                       env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit('mail: libetpan-config.h: %s' % r.stderr[-1500:])
    cfg = ''.join('#' + l[1:] if l.startswith('@') else l
                  for l in r.stdout.splitlines(True) if not l.startswith('#') and l.strip())
    write_if_changed(os.path.join(hdir, 'libetpan-config.h'), cfg)
    write_if_changed(os.path.join(gen, 'libetpan-config.h'), cfg)      # its make writes it at the top too
    # forward slashes: the flags are split as the shell would, where a backslash quotes
    subst = {'top_srcdir': fw(src), 'top_builddir': fw(gen), 'LIBSUFFIX': ''}
    items, headers = [], {}

    def walk(rel):
        here = os.path.join(src, *rel.split('/'))
        am = Am(os.path.join(here, 'Makefile.am'), set(), subst)
        for h in am.words('etpaninclude_HEADERS'):
            g = os.path.join(gen, *rel.split('/'), h)
            headers[h] = g if os.path.exists(g) else os.path.join(here, h)
        fl = ['-DHAVE_CONFIG_H', '-D_REENTRANT', '-I' + gen, '-I' + here, '-I' + os.path.join(gen, *rel.split('/')),
              '-Wno-implicit-function-declaration', '-Wno-int-conversion', '-Wno-incompatible-pointer-types'] + \
            shlex.split(am.expand(am.vals.get('AM_CPPFLAGS', '')))
        for k in sorted(am.vals):
            if k.endswith('_la_SOURCES'):
                items.extend((os.path.join(here, f), fl) for f in am.words(k) if f.endswith('.c'))
        for sub in am.words('SUBDIRS'):
            walk(rel + '/' + sub)

    walk('src')
    for h, p in headers.items():
        write_if_changed(os.path.join(hdir, h), open(p, encoding='utf-8', errors='replace').read())
    objs = nappgui.compile_all(items, os.path.join(obj, 'o'))
    out = os.path.join(obj, so)
    nappgui.link(['-shared', '-Wl,-soname,' + so, '-Wl,--no-undefined', '-o', out] + objs +
                 ['-lssl', '-lcrypto', '-lz', '-lpthread'], 'libetpan')
    pkg.put(dest, 'usr/lib/' + so, open(out, 'rb').read())
    pkg.link(dest, 'usr/lib/libetpan.so', so)
    for f in sorted(os.listdir(hdir)):
        pkg.put(dest, 'usr/include/libetpan/' + f, open(os.path.join(hdir, f), 'rb').read())
    pkg.put(dest, 'usr/include/libetpan.h', open(os.path.join(src, 'src', 'main', 'libetpan.h'), 'rb').read())
    # (Claws' configure looks for libetpan by pkg-config; libetpan's own make writes no .pc)
    pkg.put(dest, 'usr/lib/pkgconfig/libetpan.pc', (
        'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\nName: libetpan\n'
        'Description: mail library\nVersion: %s\nLibs: -L${libdir} -letpan\nCflags: -I${includedir}\n'
        % ETPAN_VER).encode())
    print('mail: libetpan: %d sources, %d headers' % (len(items), len(headers) + 1))
