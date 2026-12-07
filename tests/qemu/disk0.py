# disk0.py - gate disk0 (X1): ext4 slots with case folding under dm-verity, Data, the D26 layout
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\disk0.py [DISK]
#
# Boots D:\claudelocal\gemx\out\disk0\disk.img (tools\mkdisk.py disk0) under QEMU (WHPX, q35,
# OVMF, virtio) and checks what tests/boot/disk0init.c printed: the root is slot A's ext4 under
# dm-verity, read-only and readable end to end; the root listing and the links are D26's; names
# fold on the slot, on Data, on the case-folded tmpfs mounts and through the two overlays, but not
# in the exact folder /System/include (D27).
import os, re, shutil, subprocess, sys, time

QEMU_DIR = r'C:\Program Files\qemu'
QEMU = os.path.join(QEMU_DIR, 'qemu-system-x86_64.exe')
LANE = int(os.environ.get('GEMX_LANE') or 0)          # (X23: base0.py's lanes)
OUT = os.path.join('D:\\claudelocal', 'gemx', 'out-lane%d' % LANE if LANE else 'out', 'disk0')
ROOT_NAMES = 'Applications Media System bin dev etc home proc run sys tmp usr var'

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('disk0: %-40s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))


def main(argv):
    disk = argv[0] if argv else os.path.join(OUT, 'disk.img')
    if not os.path.exists(disk):
        sys.exit('disk0: no %s (py -I tools\\mkdisk.py disk0)' % disk)
    log = os.path.join(OUT, 'serial.log')
    vars_ = os.path.join(OUT, 'efivars.fd')
    shutil.copy(os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd'), vars_)
    if os.path.exists(log):
        os.remove(log)
    f = lambda p: p.replace(os.sep, '/')
    args = [QEMU, '-name', 'gemx-disk0', '-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg',
            '-cpu', 'host', '-smp', '4', '-m', '1G',
            '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(QEMU_DIR, 'share', 'edk2-x86_64-code.fd')),
            '-drive', 'if=pflash,format=raw,file=%s' % f(vars_),
            '-drive', 'file=%s,format=raw,if=virtio,snapshot=on' % f(disk),
            '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
            '-display', 'none', '-vga', 'std', '-net', 'none', '-no-reboot']
    t0 = time.time()
    try:
        subprocess.run(args, capture_output=True, text=True, timeout=180)
        ended = True
    except subprocess.TimeoutExpired:
        ended = False
    secs = time.time() - t0
    text = open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '') if os.path.exists(log) else ''
    said = {}
    for l in text.splitlines():
        if l.startswith('DISK0 '):
            k, _, v = l[6:].partition(' ')
            said[k] = v
    v = lambda k: said.get(k, '')

    check('QEMU ended (process 1 powered off)', ended and v('done') == 'powering off', '%.1f s' % secs)
    check('process 1 is disk0init', v('hello') == 'pid 1')
    rm = v('root-mount').split()
    check('root: ext4 on dm-0 (verity), read-only', len(rm) == 3 and rm[0] == 'ext4' and rm[1] == v('dm-dev') and
          rm[2].split(',')[0] == 'ro', '%s; dm-0 is %s' % (v('root-mount'), v('dm-dev')))
    check('dm device is gemx-a (verity)', v('dm-name') == 'gemx-a', v('dm-name'))
    check('the whole slot reads under verity', v('verity-read').startswith('ok '), v('verity-read'))
    check('root not writable', v('root-writable') == 'no')
    check('root listing is D26\'s', v('root-listing') == ROOT_NAMES, v('root-listing'))
    check('links bin, usr, etc', (v('link-bin'), v('link-usr'), v('link-etc')) ==
          ('System/bin', 'System', 'System/Settings'), '%s %s %s' % (v('link-bin'), v('link-usr'), v('link-etc')))
    check('/System/bin/init is 755', v('init-mode') == '755', v('init-mode'))
    check('slot folders folded (+F)', v('slot-casefold-flag') == '1')
    check('slot lookups ignore case', v('slot-fold-lookup') == 'yes' and v('slot-fold-file') == 'yes')
    check('/System/include has exact names', v('exact-flag') == '0' and v('exact-two-files') == 'yes' and
          v('exact-no-fold') == 'yes')
    check('Data mounted at /var', v('data-mount').endswith(' ok'), v('data-mount'))
    check('Data folded', v('data-casefold-flag') == '1' and v('data-fold') == 'yes')
    check('/Applications overlay', v('apps-overlay') == 'ok' and v('apps-lower-seen') == 'yes' and
          v('apps-install') == 'yes', v('apps-overlay'))
    check('/System/Settings overlay', v('settings-overlay') == 'ok' and v('settings-change') == 'yes',
          v('settings-overlay'))
    check('/home bound from Data', v('home-bind') == 'yes')
    check('/tmp tmpfs folded', v('tmp-mount') == 'ok' and v('tmp-fold') == 'yes', v('tmp-mount'))
    check('/Media tmpfs folded', v('media-mount') == 'ok' and v('media-fold') == 'yes', v('media-mount'))
    check('no kernel warnings or oopses', not re.search(r'WARNING:|Oops|BUG:|Call Trace', text))

    print('disk0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        print('--- serial log tail ---')
        print('\n'.join(text.splitlines()[-40:]))
        sys.exit(1)
    print('disk0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
