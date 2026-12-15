# inst0.py - gate inst0 (X24c): GemX installed from its ISO onto an empty disk, and the installed GemX started
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\inst0.py [ISO]
#
# Under QEMU (q35, OVMF, one firmware variable store for both starts):
#   install  the ISO (tools\mkiso.py) on a SATA CD drive, an empty 16 GiB disk (virtio, /dev/vda) and a USB stick
#            whose INSTALL.INF names that disk, its size and the first person (ann, an admin, a test password), and
#            (X28a) the installed system's language, keyboard and time zone (el_GR, GR, Europe/Athens) --
#            the live system's Desktop starts INSTALL.PRG (apps/install), which finds the file on the stick (mediad
#            mounts it), asks admind for SYSTEM install vda, and admind runs sysinstall (init/sysinstall.c): the
#            GPT, the EFI partition, GemX-A from the CD and GemX-B from GemX-A read back, Data, the firmware's
#            boot entries; INSTALL.PRG then restarts the computer (QEMU, -no-reboot, ends);
#   started  the disk alone: the firmware's GemX A entry starts the slot's kernel (PARTLABEL=GemX-A), INIT mounts
#            Data from the disk, swap, makes the first person (their LANG.INF the installer's choices), the updater
#            finds its entries already made, and
#            sessiond shows the login form (no autologin on an installed system) -- the screen in OUT\login.png.
import os, re, shutil, socket, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), 'tools'))
sys.path.insert(0, HERE)
import iso0  # noqa: E402  (QEMU's place, screendump)

LANE = int(os.environ.get('GEMX_LANE') or 0)
GEMX_OUT = os.path.join('D:\\claudelocal', 'gemx', 'out')
OUT = os.path.join('D:\\claudelocal', 'gemx', 'out-lane%d' % LANE if LANE else 'out', 'inst0')
DISK_BYTES = 16 * 1024 ** 3
PERSON, PASSWORD = 'ann', 'inst0-Ann-7'     # (test values: this gate's disk only)

checks = []
GATE = 'inst0'              # (X24e, bios1.py: 'bios1', under SeaBIOS)
BIOS = False


def check(name, ok, detail=''):
    checks.append(ok)
    print('%s: %-58s %s%s' % (GATE, name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-400:]) if detail else ''))


def stick(path):
    """a FAT stick with INSTALL.INF at its top"""
    import fat
    inf = os.path.join(OUT, 'INSTALL.INF')
    with open(inf, 'w', newline='\r\n') as f:
        f.write('; inst0: GemX installed unattended onto the empty disk\ndisk = vda\nsize = %d\nname = %s\n'
                'password = %s\nrestart = yes\nlocale = el_GR\nkeyboard = GR\nzone = Europe/Athens\n'
                % (DISK_BYTES, PERSON, PASSWORD))
    fat.make(path, 32, 'INSTALL', {'INSTALL.INF': inf})


def qemu(media, log, vars_, port):
    f = lambda p: p.replace(os.sep, '/')
    return [iso0.QEMU, '-name', 'gemx-inst0', '-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg',
            '-cpu', 'host', '-smp', '4', '-m', '2G'] + ([] if BIOS else [
            '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(iso0.QEMU_DIR, 'share', 'edk2-x86_64-code.fd')),
            '-drive', 'if=pflash,format=raw,file=%s' % f(vars_)]) + media + [
            '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
            '-display', 'none', '-vga', 'std', '-net', 'none', '-no-reboot',
            '-qmp', 'tcp:127.0.0.1:%d,server=on,wait=off' % port]


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def read(log):
    return open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '') if os.path.exists(log) else ''


def main(argv):
    import mkdisk
    iso = argv[0] if argv else os.path.join(GEMX_OUT, 'iso', 'gemx-%s-x86_64.iso' % mkdisk.SYSTEM_VERSION)
    if not os.path.exists(iso):
        sys.exit('inst0: no %s (py -I tools\\mkiso.py)' % iso)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    f = lambda p: p.replace(os.sep, '/')
    target, st, vars_ = os.path.join(OUT, 'disk.img'), os.path.join(OUT, 'stick.img'), os.path.join(OUT, 'efivars.fd')
    with open(target, 'wb') as t:
        t.truncate(DISK_BYTES)
    stick(st)
    shutil.copy(os.path.join(iso0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), vars_)
    disk = ['-drive', 'file=%s,format=raw,if=none,id=hd' % f(target), '-device', 'virtio-blk-pci,drive=hd']

    # 1. the install, from the CD
    log = os.path.join(OUT, 'serial-install.log')
    media = ['-drive', 'file=%s,format=raw,if=none,id=cd,media=cdrom,readonly=on' % f(iso),
             '-device', 'ide-cd,drive=cd,bootindex=0'] + disk + [
            '-device', 'qemu-xhci,id=xhci', '-drive', 'file=%s,format=raw,if=none,id=st' % f(st),
            '-device', 'usb-storage,bus=xhci.0,drive=st,removable=on']
    p = subprocess.Popen(qemu(media, log, vars_, free_port()), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    t0 = time.time()
    try:
        while time.time() - t0 < 1800 and p.poll() is None:
            time.sleep(3)
            text = read(log)
            if re.search(r'^GemX INSTALL: done', text, re.M) and time.time() - t0 > 0:
                try:
                    p.wait(180)         # (INSTALL.PRG restarts the computer: QEMU ends, -no-reboot)
                except subprocess.TimeoutExpired:
                    pass
                break
    finally:
        restarted = p.poll() is not None
        if not restarted:
            p.kill()
            p.wait()
    text = read(log)
    ins = '\n'.join(l for l in text.splitlines() if l.startswith(('GemX INSTALL: ', 'GemX INIT: ', 'GemX SESSION: ')))
    check('install: the live system up, GEM as live', 'GemX SESSION: GEM started as live' in text, ins)
    check('install: on /dev/vda, 16384 MB', 'GemX INSTALL: installing on /dev/vda (16384 MB) from sr0' in text, ins)
    check('install: the five partitions', re.search(r'^GemX INSTALL: partitions: vda1 vda2 vda3 vda4 vda5$', text, re.M)
          is not None, ins)
    check('install: GemX-A read back as the medium\'s slot',
          'GemX INSTALL: GemX-A read back: the same as the medium\'s slot' in text, ins)
    check('install: Data with the first person', 'GemX INSTALL: Data made, the first person %s (an admin)' % PERSON in text,
          ins)
    check('install: the language, keyboard and time zone (el_GR, GR, Europe/Athens) on Data (X28a)',
          'GemX INSTALL: the live session\'s language el_GR, keyboard GR, for %s' % PERSON in text and
          'GemX INSTALL: Data: the time zone Europe/Athens' in text, ins)
    check('install: the firmware\'s boot entries', 'GemX INSTALL: the firmware\'s boot entries made, GemX A first' in text,
          ins)
    check('install: done, the computer restarted', 'GemX INSTALL: done: GemX is on /dev/vda' in text and restarted, ins)
    # X24e: GemX's BIOS code and its boot block on the disk too, whatever the machine (update entries)
    with open(target, 'rb') as d:
        mbr, block, loader = d.read(512), (d.seek(40 * 512), d.read(512))[1], (d.seek(48 * 512), d.read(64))[1]
    check('install: GemX\'s BIOS code, the boot block (A first)',
          mbr[2:8] == b'GXMBR1' and mbr[450] == 0xEE and loader[8:16] == b'GXBIOS1\0' and
          loader[32:36] == b'\x28\0\0\0' and block[:9] == b'GEMXBOOT\x01' and block[9] == 0 and block[10] == 0xFF and
          block[12:16] == b'\0\x08\0\0', '%r %r %r' % (mbr[:16], loader[:40], block[:16]))

    # 2. the installed GemX, the disk alone
    log = os.path.join(OUT, 'serial-installed.log')
    port = free_port()
    p = subprocess.Popen(qemu(disk, log, vars_, port), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    t0 = time.time()
    try:
        while time.time() - t0 < 400 and p.poll() is None:
            time.sleep(2)
            text = read(log)
            if re.search(r'^GemX SESSION: (the login form shown|GEM started|.*does not start)', text, re.M):
                time.sleep(10)          # (the form drawn)
                break
        if p.poll() is None:
            import base0
            ppm = os.path.join(OUT, 'login.ppm')
            try:
                iso0.screendump(port, ppm)
                base0.png_from_ppm(ppm, os.path.join(OUT, 'login.png'))
            except (OSError, RuntimeError) as e:
                print('%s: no screen (%s)' % (GATE, e))
    finally:
        if p.poll() is None:
            p.kill()
            p.wait()
    text = read(log)
    cmd = re.search(r'Kernel command line: (.*)', text)
    cmd = cmd.group(1) if cmd else ''
    init = '\n'.join(l for l in text.splitlines() if l.startswith(('GemX INIT: ', 'GemX SESSION: ', 'GemX UPDATE: ')))
    check('installed: slot A\'s kernel (PARTLABEL=GemX-A)', 'dm-mod.waitfor=PARTLABEL=GemX-A ' in cmd and
          'gemx-live' not in cmd, cmd)
    check('installed: root ext4 on dm-verity, read-only', re.search(r'VFS: Mounted root \(ext4 filesystem\) readonly', text)
          is not None, '\n'.join(text.splitlines()[-8:]))
    check('installed: Data from the disk', 'GemX INIT: Data: /dev/vda5 on /var' in init and 'in memory' not in init, init)
    check('installed: swap on GemX-Swap', re.search(r'^GemX INIT: swap: .* through dm-crypt on (/dev/)?vda4', init, re.M) is not None,
          init)
    check('installed: the first person made, an admin', 'GemX INIT: first person: %s, an admin' % PERSON in init, init)
    check('installed: the first person\'s language and keyboard (el_GR, GR)',
          'GemX INIT: first person: language el_GR, keyboard GR' in init, init)
    check('installed: INIT ready, no step failed', re.search(r'^GemX INIT: ready$', init, re.M) is not None and
          'FAILED' not in init, init)
    check('installed: running GemX-A, its boot entries kept', 'GemX UPDATE: running GemX-A' in init and
          'boot entry Boot0A00' not in init, init)
    check('installed: the login form (no autologin)', 'GemX SESSION: the login form shown' in init and
          'GEM started as' not in init, init)
    n, bad = len(checks), checks.count(False)
    print('%s: %d of %d checks passed' % (GATE, n - bad, n))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
