# pkgconf.py - pkg-config for the cross builds on Windows (X2; from the NetBSD edition's tools/pkgconf.py)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   pkg-config [--modversion|--cflags|--libs|--exists|--variable=NAME|--print-requires] PKG ...
#
# Run as host/bin/pkg-config.exe (tools/hostw.py: gxwrap with this script as its first argument).
# Reads PKG.pc from $PKG_CONFIG_LIBDIR (';' between folders), the sysroot's lib/pkgconfig and
# share/pkgconfig.  Enough of pkg-config's language: variables, Name/Version/Requires/Cflags/Libs,
# Requires followed for --cflags and --libs, ${pc_sysrootdir}; -I and -L paths get
# $PKG_CONFIG_SYSROOT_DIR in front, as pkg-config does.
import os, re, sys


def find(name):
    for d in os.environ.get('PKG_CONFIG_LIBDIR', '').split(';'):
        p = os.path.join(d, name + '.pc')
        if d and os.path.exists(p):
            return p
    return None


def load(name):
    p = find(name)
    if not p:
        return None
    var, field = {'pc_sysrootdir': os.environ.get('PKG_CONFIG_SYSROOT_DIR', '')}, {}
    expand = lambda s: re.sub(r'\$\{(\w+)\}', lambda m: var.get(m.group(1), ''), s)
    for line in open(p, encoding='utf-8'):
        line = line.split('#', 1)[0].rstrip()
        m = re.match(r'^(\w[\w.]*)\s*=\s*(.*)$', line)
        if m:
            var[m.group(1)] = expand(m.group(2))
            continue
        m = re.match(r'^([\w.]+)\s*:\s*(.*)$', line)
        if m:
            field[m.group(1).lower()] = expand(m.group(2))
    return var, field


SYSTEM_DIRS = ('-I/usr/include', '-L/usr/lib', '-L/lib')


def sysrooted(flags):
    """-I/usr/include -> -I<sysroot>/usr/include, the same for -L (pkg-config's sysroot rule);
    the system's own folders left out first, as pkg-config does (else meson and CMake take the
    sysroot's lib folder for an RPATH)."""
    root = os.environ.get('PKG_CONFIG_SYSROOT_DIR', '').replace('\\', '/')
    out = []
    for w in flags.split():
        if w.rstrip('/') in SYSTEM_DIRS:
            continue
        if not root:
            out.append(w)
            continue
        for p in ('-I/', '-L/'):
            if w.startswith(p) and not w[2:].startswith(root):
                w = w[:2] + root + w[2:]
        out.append(w)
    return ' '.join(out)


def requires(field):
    out = []
    for r in (field.get('requires', '') + ',' + field.get('requires.private', '')).replace(',', ' ').split():
        if re.match(r'^[A-Za-z]', r) and r not in ('>=', '<=', '=', '<', '>'):
            out.append(r)
    return out


def closure(names):
    seen, order = set(), []

    def walk(n):
        if n in seen:
            return
        seen.add(n)
        pc = load(n)
        if pc is None:
            sys.stderr.write('pkgconf: no %s\n' % n)
            sys.exit(1)
        order.append((n, pc))
        for r in requires(pc[1]):
            walk(r)
    for n in names:
        walk(n)
    return order


def vkey(v):
    return [int(x) if x.isdigit() else x for x in re.findall(r'\d+|[A-Za-z]+', v)]


def wanted(argv):
    """Package names and (name, op, version) checks; FFmpeg's configure passes 'libva >= 0.35.0'
    as one argument, meson passes them apart."""
    words = ' '.join(a for a in argv if not a.startswith('--')).replace(',', ' ').split()
    names, checks = [], []
    for i, w in enumerate(words):
        if w in ('>=', '<=', '=', '<', '>', '!=') and names and i + 1 < len(words):
            checks.append((names[-1], w, words[i + 1]))
        elif re.match(r'^[A-Za-z]', w) and not (i and words[i - 1] in ('>=', '<=', '=', '<', '>', '!=')):
            names.append(w)
    return names, checks


def main(argv):
    opts = [a for a in argv if a.startswith('--')]
    names, checks = wanted(argv)
    if '--version' in opts:
        print('2.1.0')
        return
    if any(load(n) is None for n in names):
        sys.exit(1)
    for n, op, v in checks:
        have, need = vkey(load(n)[1].get('version', '')), vkey(v)
        ok = {'>=': have >= need, '<=': have <= need, '=': have == need, '<': have < need,
              '>': have > need, '!=': have != need}[op]
        if not ok:
            sys.stderr.write('pkgconf: %s %s %s wanted\n' % (n, op, v))
            sys.exit(1)
    if '--exists' in opts:
        return
    out = []
    for o in opts:
        if o == '--modversion':
            out += [load(n)[1].get('version', '') for n in names]
        elif o.startswith('--variable='):
            out += [load(n)[0].get(o.split('=', 1)[1], '') for n in names]
        elif o == '--cflags':
            out += [sysrooted(' '.join(pc[1].get('cflags', '') for _, pc in closure(names)).strip())]
        elif o == '--libs':
            out += [sysrooted(' '.join(pc[1].get('libs', '') for _, pc in closure(names)).strip())]
        elif o == '--print-requires':
            out += requires(load(names[0])[1])
        elif o in ('--cflags-only-I', '--cflags-only-other', '--libs-only-l', '--libs-only-L', '--libs-only-other'):
            # CMake's FindPkgConfig asks for the parts apart (N12b)
            key = 'cflags' if o.startswith('--cflags') else 'libs'
            words = sysrooted(' '.join(pc[1].get(key, '') for _, pc in closure(names))).split()
            pick = {'--cflags-only-I': lambda w: w.startswith('-I'),
                    '--cflags-only-other': lambda w: not w.startswith('-I'),
                    '--libs-only-l': lambda w: w.startswith('-l'),
                    '--libs-only-L': lambda w: w.startswith('-L'),
                    '--libs-only-other': lambda w: not w.startswith(('-l', '-L'))}[o]
            out += [' '.join(w for w in words if pick(w))]
    print('\n'.join(x for x in out))


if __name__ == '__main__':
    main(sys.argv[1:])
