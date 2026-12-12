# llvmconfig.py - llvm-config for GemX's LLVM in a cross build (X26a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   python -I tools\llvmconfig.py --sysroot=DIR --components-file=FILE [llvm-config's options...]
#
# Mesa's meson asks llvm-config how to build against LLVM (llvmpipe, lavapipe).  GemX's llvm-config is a GemX
# program, so the cross file names this script instead (tools/pkg.py): it answers for the libLLVM.so.23.1 and the
# headers tools/pkg.py's llvm package put into the sysroot, from LLVM's own component table (FILE, one name a
# line).  Shared only, as GemX has it: no static archives, no RTTI (LLVM's default).
import sys

VERSION = '23.1.4'
TARGETS = 'X86 AArch64 ARM WebAssembly'      # (tools/devkit.py's TARGETS)


def main(argv):
    sysroot = comps = None
    rest = []
    for a in argv:
        if a.startswith('--sysroot='):
            sysroot = a.split('=', 1)[1].rstrip('/')
        elif a.startswith('--components-file='):
            comps = a.split('=', 1)[1]
        else:
            rest.append(a)
    if not sysroot or not comps:
        sys.exit('llvmconfig: --sysroot= and --components-file= first')
    inc, lib = sysroot + '/usr/include', sysroot + '/usr/lib'
    cppflags = ['-I' + inc, '-D_GNU_SOURCE', '-D__STDC_CONSTANT_MACROS', '-D__STDC_FORMAT_MACROS',
                '-D__STDC_LIMIT_MACROS']
    answers = {
        '--version': [VERSION], '--components': open(comps).read().split(), '--cppflags': cppflags,
        '--cflags': cppflags, '--cxxflags': cppflags + ['-std=c++17', '-fno-exceptions', '-funwind-tables', '-fno-rtti'],
        '--shared-mode': ['shared'], '--libdir': [lib], '--includedir': [inc], '--bindir': [sysroot + '/usr/bin'],
        '--prefix': [sysroot + '/usr'], '--has-rtti': ['NO'], '--build-mode': ['Release'],
        '--assertion-mode': ['OFF'], '--targets-built': TARGETS.split(), '--host-target': ['x86_64-gemx-linux-musl'],
        '--ldflags': ['-L' + lib], '--libs': ['-lLLVM'], '--libnames': ['libLLVM.so'],
        '--libfiles': [lib + '/libLLVM.so'], '--system-libs': [], '--link-shared': [], '--link-static': None,
    }
    out = []
    for a in rest:
        if not a.startswith('-'):
            continue                            # (a component's name: one libLLVM has them all)
        if a not in answers or answers[a] is None:
            sys.stderr.write('llvmconfig: %s: not for GemX\'s shared LLVM\n' % a)
            return 1
        out += answers[a]
    print(' '.join(out))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
