# iso0.py - gate iso0 (X24a, X24b): GemX's ISO starts as a CD and as a USB stick, the live system
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\iso0.py [ISO]
#
# Boots out\iso\gemx-VERSION-x86_64.iso (tools\mkiso.py) under QEMU (q35, OVMF) twice, with no other disk:
#   cd    on a SATA CD drive -- the firmware starts El Torito's EFI image, gemxboot sees a CD and starts
#         KERNELCD.EFI: the live slot on /dev/sr0 at its place in the ISO (dm-linear), dm-verity over it;
#   stick on a USB stick (xHCI, usb-storage) -- the firmware reads the GPT, starts the EFI partition's
#         BOOTX64.EFI, gemxboot starts KERNEL.EFI: the slot by its partition, PARTLABEL=GemX-Live.
# Each: the kernel's command line is the one for where it started, the root is ext4 on dm-verity read-only,
# INIT is process 1; the live system (X24b): Data in memory, the live person made (an admin), INIT ready with
# no step failed, SSH off, and sessiond starts GEM as the live person without the login form -- the screen
# then in OUT\desktop-HOW.png.
# First (X24f), read from the image: COPYING.TXT and LICENSES.TXT at the ISO's top, and in the live slot
# /System/share/licenses/INDEX.TXT (the same) and the kernel's terms (tools/licenses.py).
import json, os, re, shutil, socket, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), 'tools'))
sys.path.insert(0, HERE)
QEMU_DIR = r'C:\Program Files\qemu'
QEMU = os.path.join(QEMU_DIR, 'qemu-system-x86_64.exe')
LANE = int(os.environ.get('GEMX_LANE') or 0)          # (X23: base0.py's lanes)
GEMX_OUT = os.path.join('D:\\claudelocal', 'gemx', 'out')
OUT = os.path.join('D:\\claudelocal', 'gemx', 'out-lane%d' % LANE if LANE else 'out', 'iso0')

checks = []
GATE = 'iso0'                                         # (bios0.py: 'bios0')


def check(name, ok, detail=''):
    checks.append(ok)
    print('%s: %-58s %s%s' % (GATE, name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-300:]) if detail else ''))


def screendump(port, path):
    """QMP's screendump to path (a PPM)"""
    with socket.create_connection(('127.0.0.1', port), 10) as sk:
        f = sk.makefile('rw', encoding='utf-8', newline='\n')
        json.loads(f.readline())
        for cmd, args in (('qmp_capabilities', {}), ('screendump', {'filename': path.replace(os.sep, '/')})):
            f.write(json.dumps({'execute': cmd, 'arguments': args}) + '\n')
            f.flush()
            while 'return' not in (r := json.loads(f.readline())) and 'error' not in r:
                pass
            if 'error' in r:
                raise RuntimeError('qmp %s: %s' % (cmd, r['error']))


def iso_root(iso):
    """the ISO's top folder: {NAME: (block, size)} (ISO 9660's root directory, as tools/mkiso.py writes it)"""
    with open(iso, 'rb') as f:
        f.seek(16 * 2048)
        pvd = f.read(2048)
        lba, size = struct.unpack_from('<I', pvd, 156 + 2)[0], struct.unpack_from('<I', pvd, 156 + 10)[0]
        f.seek(lba * 2048)
        d = f.read(size)
    out, at = {}, 0
    while at < len(d) and d[at]:
        n = d[at + 32]
        name = d[at + 33:at + 33 + n].decode('ascii', 'replace').split(';')[0]
        out[name] = struct.unpack_from('<I', d, at + 2)[0], struct.unpack_from('<I', d, at + 10)[0]
        at += d[at]
    return out


def slot_file(iso, root, path):
    """a file of the live slot (LIVE.IMG's ext4, tools/ext4cat.py), or ''"""
    lba = root.get('LIVE.IMG', (0, 0))[0]
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'ext4cat.py'), iso, str(lba * 2048 >> 20), path],
                       capture_output=True, text=True, encoding='utf-8', errors='replace')
    out = r.stdout if r.returncode == 0 else ''
    return out.split('\n', 1)[1] if out.startswith('==== ') and '\n' in out else ''       # past ext4cat's "==== PATH (N bytes)"


def licences(iso):
    """X24f: the terms on the ISO and in the slot"""
    root = iso_root(iso)
    with open(iso, 'rb') as f:
        def text(name):
            f.seek(root[name][0] * 2048)
            return f.read(root[name][1]).decode('utf-8', 'replace') if name in root else ''
        copying, index = text('COPYING.TXT'), text('LICENSES.TXT')
    check('the ISO: COPYING.TXT (the GPL) and LICENSES.TXT at its top',
          'GNU GENERAL PUBLIC LICENSE' in copying and re.search(r'^bash +GPL-3.0-or-later', index, re.M) is not None,
          ' '.join(sorted(root)))
    slot = slot_file(iso, root, 'System/share/licenses/INDEX.TXT')
    kernel = slot_file(iso, root, 'System/share/licenses/linux/COPYING')
    check('the slot: /System/share/licenses, INDEX.TXT as the ISO\'s, the kernel\'s terms',
          slot.replace('\r\n', '\n') == index.replace('\r\n', '\n') and 'Linux-syscall-note' in kernel,
          '%d and %d bytes' % (len(slot), len(kernel)))


def boot(iso, how, bios=False):
    """the ISO started as how ('cd' or 'stick') by UEFI (OVMF) or (X24e) a BIOS (QEMU's SeaBIOS): the serial
    console's text; the screen in OUT\\desktop-[bios-]HOW.png"""
    name = ('bios-' if bios else '') + how
    log = os.path.join(OUT, 'serial-%s.log' % name)
    if os.path.exists(log):
        os.remove(log)
    f = lambda p: p.replace(os.sep, '/')
    firmware = []
    if not bios:
        vars_ = os.path.join(OUT, 'efivars-%s.fd' % how)
        shutil.copy(os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd'), vars_)
        firmware = ['-drive', 'if=pflash,format=raw,readonly=on,file=%s' %
                    f(os.path.join(QEMU_DIR, 'share', 'edk2-x86_64-code.fd')), '-drive', 'if=pflash,format=raw,file=%s' % f(vars_)]
    media = (['-drive', 'file=%s,format=raw,if=none,id=cd,media=cdrom,readonly=on' % f(iso),
              '-device', 'ide-cd,drive=cd,bootindex=0'] if how == 'cd' else
             ['-device', 'qemu-xhci,id=xhci', '-drive', 'file=%s,format=raw,if=none,id=st,readonly=on' % f(iso),
              '-device', 'usb-storage,bus=xhci.0,drive=st,removable=on,bootindex=0'])
    args = [QEMU, '-name', 'gemx-iso0', '-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg',
            '-cpu', 'host', '-smp', '4', '-m', '2G'] + firmware + media + [
            '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
            '-display', 'none', '-vga', 'std', '-net', 'none', '-no-reboot']
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        port = s.getsockname()[1]
    args += ['-qmp', 'tcp:127.0.0.1:%d,server=on,wait=off' % port]
    p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    text, t0 = '', time.time()
    try:
        while time.time() - t0 < 300 and p.poll() is None:
            time.sleep(2)
            if os.path.exists(log):
                text = open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '')
            if re.search(r'^GemX SESSION: (GEM started|GEM for|.*no such person|.*does not start)', text, re.M) or \
               re.search(r'^GemX INIT: ready.*\n(.*\n)*.*GEM off', text, re.M):
                time.sleep(15)          # (the Desktop drawn)
                break
        if p.poll() is None:
            import base0
            ppm = os.path.join(OUT, 'desktop-%s.ppm' % name)
            try:
                screendump(port, ppm)
                base0.png_from_ppm(ppm, os.path.join(OUT, 'desktop-%s.png' % name))
            except (OSError, RuntimeError) as e:
                print('iso0: %s: no screen (%s)' % (name, e))
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    return open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '') if os.path.exists(log) else ''


def main(argv):
    import mkdisk
    iso = argv[0] if argv else os.path.join(GEMX_OUT, 'iso', 'gemx-%s-x86_64.iso' % mkdisk.SYSTEM_VERSION)
    if not os.path.exists(iso):
        sys.exit('iso0: no %s (py -I tools\\mkiso.py)' % iso)
    os.makedirs(OUT, exist_ok=True)
    licences(iso)
    live_boots(iso)
    n, bad = len(checks), checks.count(False)
    print('%s: %d of %d checks passed' % (GATE, n - bad, n))
    sys.exit(1 if bad else 0)


def live_boots(iso, bios=False):
    """the ISO started as a CD and as a stick, by UEFI or (X24e, bios0) a BIOS: the live system's checks"""
    loader = 'GemX\'s BIOS loader' if bios else 'gemxboot'
    for how, place, dm in (('cd', '/dev/sr0', 'dm-1'), ('stick', 'PARTLABEL=GemX-Live', 'dm-0')):
        text = boot(iso, how, bios)
        cmd = re.search(r'Kernel command line: (.*)', text)
        cmd = cmd.group(1) if cmd else ''
        check('%s: %s started the %s kernel' % (how, loader, how), ('dm-mod.waitfor=%s ' % place) in cmd, cmd)
        if bios:
            check('%s: simpledrm on the VESA mode the loader chose' % how,
                  re.search(r'Initialized simpledrm .* for simple-framebuffer', text) is not None,
                  '\n'.join(l for l in text.splitlines() if 'drm' in l)[-300:])
        check('%s: root /dev/%s, ext4 on dm-verity, read-only' % (how, dm),
              ('root=/dev/%s ' % dm) in cmd and re.search(r'VFS: Mounted root \(ext4 filesystem\) readonly', text)
              is not None, '\n'.join(l for l in text.splitlines() if 'device-mapper' in l or 'VFS' in l))
        check('%s: INIT is process 1' % how, 'Run /System/libexec/init as init process' in text and
              re.search(r'^GemX INIT: ', text, re.M) is not None,
              '\n'.join(text.splitlines()[-8:]))
        init = '\n'.join(l for l in text.splitlines() if l.startswith(('GemX INIT: ', 'GemX SESSION: ')))
        check('%s: Data in memory (the live system)' % how, 'GemX INIT: Data: in memory (the live system)' in init, init)
        check('%s: the live person, an admin' % how, 'GemX INIT: first person: live, an admin' in init, init)
        check('%s: INIT ready, no step failed' % how, re.search(r'^GemX INIT: ready$', init, re.M) is not None and
              'FAILED' not in init, init)
        check('%s: SSH off, GEM by sessiond' % how, re.search(r'^GemX INIT: .*; SSH off; GEM by sessiond$', init, re.M)
              is not None, init)
        check('%s: GEM started as live, no login form' % how, 'GemX SESSION: GEM started as live' in init and
              'the login form shown' not in init, init)


if __name__ == '__main__':
    main(sys.argv[1:])
