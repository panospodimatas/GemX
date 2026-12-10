"""pim.py - libpim.so.0 (lib/pim, X11d): Calendar's, Contacts' and Reminders' items in pim.db (SQLite, X25a),
on libical; their CalDAV/CardDAV sync on libcurl and libxml2 (X11d4); its API alone exported (pim.h); pimsync
beside it

    py -I tools\\pim.py                     out\\gemx\\pim\\lib: libpim.so.0, libpim.so, pimsync

(X22: these were the old toolkit build's, gone with it.)

SPDX-License-Identifier: GPL-2.0-or-later
"""
import os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import cc  # noqa: E402
import gemx  # noqa: E402
import pkg  # noqa: E402

OUT = os.path.join(gemx.OUT, 'pim')
OBJ = os.path.join(gemx.OBJ, 'pim')
LIB = os.path.join(OUT, 'lib')


def build():
    """libpim.so.0 and pimsync in LIB; libpim.so.0's path"""
    d = os.path.join(REPO, 'lib', 'pim')
    fl = ['-I' + d, '-fvisibility=hidden', '-O2', '-Wall', '-Wextra', '-Wno-unused-parameter', '-Wno-format-truncation']
    fl += ['-I' + os.path.join(pkg.sysroot.SYSROOT, 'usr', 'include', 'libxml2')]
    objs = cc.compile_all([(os.path.join(d, f), fl) for f in ('pim.c', 'store.c', 'search.c', 'vcard.c', 'todo.c', 'sync.c')],
                          os.path.join(OBJ, 'lib'))
    os.makedirs(LIB, exist_ok=True)
    so = os.path.join(LIB, 'libpim.so.0')
    cc.link(['-shared', '-Wl,-soname,libpim.so.0', '-Wl,--no-undefined', '-o', so] + objs +
            ['-lical', '-lcurl', '-lxml2', '-lsqlite3'], 'libpim.so.0')
    shutil.copyfile(so, os.path.join(LIB, 'libpim.so'))
    # pimsync (X11d4): the sync from the command line, /System/bin/pimsync
    tool = cc.compile_all([(os.path.join(d, 'pimsync.c'), ['-I' + d, '-O2', '-Wall'])], os.path.join(OBJ, 'pimsync'))
    cc.link(['-fPIE', '-pie', '-o', os.path.join(LIB, 'pimsync')] + tool + ['-L' + LIB, '-lpim'], 'pimsync')
    print('pim: libpim.so.0 (%d bytes), pimsync' % os.path.getsize(so))
    return so


def lib():
    """libpim.so.0's path, up to date (its objects newer than their sources kept: cc.compile_all)"""
    return build()


if __name__ == '__main__':
    build()
