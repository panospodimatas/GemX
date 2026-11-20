# objtool0.py - gate objtool0 (X2; plan section 13): the Windows objtool against Linux's
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\objtool0.py [MACHINE]
#
# The kernel's objtool runs on the Windows host from sources rewritten for LLP64 (tools/lp64.py),
# with MinGW and -mno-ms-bitfields (tools/kernel.py).  This gate proves it writes what Linux's
# writes:
#   1. objtool built for GemX from the kernel tree's sources as they are (LP64, no rewrite, no
#      winhost), with elfutils' libelf built the same way, linked statically;
#   2. vmlinux.o linked again without objtool (the ld.lld half of .vmlinux.o.cmd), out\objtool0\vmlinux.pre.o;
#   3. the Windows objtool on one copy, with the build's own arguments;
#   4. Linux's objtool on another copy, on a GemX machine (tools/gxrun.py, base0's disk);
#   5. the two results compared byte for byte; if they differ, section by section.
import hashlib, os, re, shutil, struct, subprocess, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import gxrun, hostw, kernel, pkg  # noqa: E402

GEMX = hostw.GEMX
OUT = os.path.join(GEMX, 'out', 'objtool0')
WORK = os.path.join(GEMX, 'obj', 'objtool0')

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('objtool0: %-44s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def die(msg):
    sys.exit('objtool0: ' + msg)


def cc(env, args, what):
    c = env['CC'].split()
    r = subprocess.run([shutil.which(c[0], path=env['PATH'])] + c[1:] + args, env=env)
    if r.returncode:
        die(what + ' failed')


def libelf_target(env):
    """elfutils' libelf (objtool's ELF library) for GemX: the host build's file list and
    config, without the Windows parts."""
    top = os.path.join(hostw.SRC, 'elfutils-0.193')
    if not os.path.isdir(top):
        hostw.build_libelf()
    here = os.path.join(WORK, 'libelf')
    os.makedirs(here, exist_ok=True)
    conf = open(os.path.join(hostw.WINHOST, 'libelf', 'config.h'), encoding='utf-8').read()
    conf = conf.replace('#include "winhost.h"\n', '')
    for k, v in (('MEMPCPY', 1), ('REALLOCARRAY', 1), ('MEMRCHR', 1), ('STRERROR_R', 1)):
        conf = conf.replace('#define HAVE_DECL_%s 0' % k, '#define HAVE_DECL_%s %d' % (k, v))
    open(os.path.join(here, 'config.h'), 'w', newline='\n').write(conf)
    am = open(os.path.join(top, 'libelf', 'Makefile.am'), encoding='utf-8').read()
    m = re.search(r'^libelf_a_SOURCES\s*=\s*((?:.*\\\n)*.*)', am, re.M)
    sources = [s for s in m.group(1).replace('\\\n', ' ').split() if s not in ('elf_compress.c', 'elf_compress_gnu.c')]
    extra = {'libelf_nozlib.c': os.path.join(hostw.WINHOST, 'libelf'), 'eu-search.c': os.path.join(top, 'lib')}
    objs = []
    for s in sources + list(extra):
        o = os.path.join(here, s[:-2] + '.o')
        cc(env, ['-O2', '-w', '-std=gnu11', '-DHAVE_CONFIG_H', '-I' + here, '-I' + os.path.join(top, 'libelf'),
                 '-I' + os.path.join(top, 'lib'), '-c', os.path.join(extra.get(s, os.path.join(top, 'libelf')), s),
                 '-o', o], 'libelf: ' + s)
        objs.append(o)
    lib = os.path.join(here, 'libelf.a')
    if os.path.exists(lib):
        os.remove(lib)
    subprocess.run([shutil.which('llvm-ar', path=env['PATH']), 'rcs', lib] + objs, env=env, check=True)
    inc = os.path.join(here, 'include')
    os.makedirs(inc, exist_ok=True)
    for h in ('libelf.h', 'gelf.h', 'nlist.h'):
        shutil.copyfile(os.path.join(top, 'libelf', h), os.path.join(inc, h))
    return lib, inc


def objtool_target():
    """objtool for GemX from the kernel tree's tools/ exactly as they are."""
    env = pkg.tool_env()
    lib, linc = libelf_target(env)
    t = os.path.join(kernel.srcdir(), 'tools')
    o_dir = os.path.join(WORK, 'objtool')
    inc = os.path.join(o_dir, 'include')
    os.makedirs(os.path.join(inc, 'subcmd'), exist_ok=True)
    for h in os.listdir(os.path.join(t, 'lib', 'subcmd')):
        if h.endswith('.h'):
            shutil.copyfile(os.path.join(t, 'lib', 'subcmd', h), os.path.join(inc, 'subcmd', h))
    inat = os.path.join(o_dir, 'inat-tables.c')
    with open(inat, 'wb') as f:
        r = subprocess.run([os.path.join(hostw.BIN, 'busybox.exe'), 'awk', '-f',
                            os.path.join(t, 'arch', 'x86', 'tools', 'gen-insn-attr-x86.awk'),
                            os.path.join(t, 'arch', 'x86', 'lib', 'x86-opcode-map.txt')], stdout=f, env=hostw.env())
    if r.returncode:
        die('inat-tables.c failed')
    sources = [os.path.join(t, 'objtool', s) for s in (
        'weak.c', 'check.c', 'special.c', 'builtin-check.c', 'elf.c', 'objtool.c', 'orc_gen.c', 'orc_dump.c',
        'arch/x86/special.c', 'arch/x86/decode.c', 'arch/x86/orc.c')]
    sources += [os.path.join(t, 'lib', s) for s in ('string.c', 'ctype.c', 'str_error_r.c', 'rbtree.c')]
    sources += [os.path.join(t, 'lib', 'subcmd', s + '.c') for s in (
        'exec-cmd', 'help', 'pager', 'parse-options', 'run-command', 'sigchain', 'subcmd-config')]
    flags = ['-O2', '-g0', '-std=gnu11', '-D_GNU_SOURCE', '-DBUILD_ORC', '-Wno-format', '-Wno-pointer-sign', '-w',
             '-I' + os.path.join(t, 'include'), '-I' + os.path.join(t, 'include', 'uapi'),
             '-I' + os.path.join(t, 'arch', 'x86', 'include', 'uapi'), '-I' + os.path.join(t, 'arch', 'x86', 'include'),
             '-I' + os.path.join(t, 'objtool', 'include'), '-I' + os.path.join(t, 'objtool', 'arch', 'x86', 'include'),
             '-I' + inc, '-I' + o_dir, '-isystem', linc]
    objs = []
    for s in sources:
        o = os.path.join(o_dir, os.path.relpath(s, t).replace('\\', '_').replace('/', '_')[:-2] + '.o')
        cc(env, flags + ['-c', s, '-o', o], 'objtool: ' + os.path.relpath(s, t))
        objs.append(o)
    exe = os.path.join(OUT, 'objtool')
    cc(env, ['-fPIE', '-pie'] + env['LDFLAGS'].split() + objs + [lib, '-o', exe], 'objtool: link')
    return exe


def link_pre(obj):
    """vmlinux.o again without objtool: the ld.lld command of .vmlinux.o.cmd; (path, objtool args)."""
    cmd = open(os.path.join(obj, '.vmlinux.o.cmd'), encoding='utf-8').read().split('\n')[0]
    cmd = cmd.split(':=', 1)[1]
    ld, _, ot = cmd.partition(';')
    ld = ld.split()
    i = ld.index('-o')
    pre = os.path.join(OUT, 'vmlinux.pre.o')
    ld[i + 1] = pre.replace('\\', '/')
    env = hostw.env()
    r = subprocess.run([shutil.which(ld[0], path=env['PATH'])] + ld[1:], cwd=obj, env=env)
    if r.returncode:
        die('relinking vmlinux.o failed')
    args = ot.split()
    if not args or not args[0].endswith('objtool/objtool'):
        die('no objtool step in .vmlinux.o.cmd: ' + ot)
    return pre, args[1:-1]


def sections(path):
    """{name: sha256 of contents} of an ELF64 object."""
    data = open(path, 'rb').read()
    shoff = struct.unpack_from('<Q', data, 0x28)[0]
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x3a)
    # extended numbering: past 0xff00 sections (vmlinux.o had 83,680 on 2026-11-20), e_shnum is 0 and e_shstrndx
    # SHN_XINDEX, the real values in section 0's sh_size and sh_link
    s0 = struct.unpack_from('<IIQQQQIIQQ', data, shoff)
    if shnum == 0:
        shnum = s0[5]
    if shstrndx == 0xffff:
        shstrndx = s0[6]
    secs = [struct.unpack_from('<IIQQQQIIQQ', data, shoff + i * shentsize) for i in range(shnum)]
    strtab = secs[shstrndx]
    out = {}
    for s in secs:
        name = data[strtab[4] + s[0]:data.index(b'\0', strtab[4] + s[0])].decode()
        body = b'' if s[1] == 8 else data[s[4]:s[4] + s[5]]          # SHT_NOBITS has no contents
        out.setdefault(name, []).append(hashlib.sha256(body).hexdigest()[:16] + ':%d' % s[5])
    return out


def main(argv):
    machine = argv[0] if argv else 'qemu'
    obj = os.path.join(GEMX, 'obj', 'kernel', machine)
    os.makedirs(OUT, exist_ok=True)
    t0 = time.time()
    native = objtool_target()
    check('objtool built for GemX (LP64, as it is)', os.path.exists(native), '%d bytes' % os.path.getsize(native))
    pre, args = link_pre(obj)
    check('vmlinux.o linked without objtool', os.path.exists(pre), '%d MB; objtool %s' % (
        os.path.getsize(pre) >> 20, ' '.join(args)))
    win = os.path.join(OUT, 'vmlinux.win.o')
    shutil.copyfile(pre, win)
    r = subprocess.run([os.path.join(obj, 'tools', 'objtool', 'objtool.exe')] + args + [win],
                       capture_output=True, text=True, env=hostw.env())
    check('the Windows objtool ran', r.returncode == 0, (r.stdout + r.stderr).strip()[-300:])

    # Linux's objtool on a GemX machine
    os.environ.setdefault('GXRUN_PORT', '2232')
    gxrun.start()
    try:
        put = lambda local, remote: gxrun.ssh('cat > %s' % remote, stdin=open(local, 'rb').read())
        ok = put(native, '/tmp/objtool').returncode == 0 and put(pre, '/tmp/vmlinux.o').returncode == 0
        r = gxrun.ssh('chmod 700 /tmp/objtool && cd /tmp && ./objtool %s vmlinux.o; echo "exit $?"' % ' '.join(args))
        said = (r.stdout + r.stderr).decode(errors='replace').strip()
        check('Linux\'s objtool ran on GemX', ok and said.endswith('exit 0'), said[-300:])
        lin = os.path.join(OUT, 'vmlinux.linux.o')
        r = gxrun.ssh('cat /tmp/vmlinux.o')
        open(lin, 'wb').write(r.stdout)
    finally:
        gxrun.stop()
    a, b = open(win, 'rb').read(), open(lin, 'rb').read()
    check('objtool changed the object', a != open(pre, 'rb').read() and '.orc_unwind' not in sections(pre),
          '%d bytes before, %d after' % (os.path.getsize(pre), len(a)))
    same = a == b
    check('the two objects are identical', same, 'sha256 %s' % hashlib.sha256(a).hexdigest()[:16] if same else
          '%d and %d bytes' % (len(a), len(b)))
    sa, sb = sections(win), sections(lin)
    made = [n for n in ('.orc_unwind', '.orc_unwind_ip', '.orc_header', '.static_call_sites', '.retpoline_sites',
                        '.return_sites', '.call_sites', '.rela.orc_unwind_ip') if n in sb]
    diff = sorted(n for n in set(sa) | set(sb) if sa.get(n) != sb.get(n))
    check('objtool\'s sections the same', bool(made) and not diff, ('made: ' + ' '.join(made)) if not diff else
          'differ: ' + ' '.join(diff[:12]))
    print('objtool0: %d of %d checks passed (%.0f s)' % (sum(checks), len(checks), time.time() - t0))
    if not all(checks):
        sys.exit(1)
    print('objtool0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
