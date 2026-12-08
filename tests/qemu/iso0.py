# iso0.py - gate iso0 (X24a): GemX's ISO starts as a CD and as a USB stick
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
# INIT is process 1 and takes its first steps.  (Data in memory, the live system, is X24b's.)
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), 'tools'))
QEMU_DIR = r'C:\Program Files\qemu'
QEMU = os.path.join(QEMU_DIR, 'qemu-system-x86_64.exe')
LANE = int(os.environ.get('GEMX_LANE') or 0)          # (X23: base0.py's lanes)
GEMX_OUT = os.path.join('D:\\claudelocal', 'gemx', 'out')
OUT = os.path.join('D:\\claudelocal', 'gemx', 'out-lane%d' % LANE if LANE else 'out', 'iso0')

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('iso0: %-58s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-300:]) if detail else ''))


def boot(iso, how):
    """the ISO started as how ('cd' or 'stick'): the serial console's text"""
    log = os.path.join(OUT, 'serial-%s.log' % how)
    vars_ = os.path.join(OUT, 'efivars-%s.fd' % how)
    shutil.copy(os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd'), vars_)
    if os.path.exists(log):
        os.remove(log)
    f = lambda p: p.replace(os.sep, '/')
    media = (['-drive', 'file=%s,format=raw,if=none,id=cd,media=cdrom,readonly=on' % f(iso),
              '-device', 'ide-cd,drive=cd,bootindex=0'] if how == 'cd' else
             ['-device', 'qemu-xhci,id=xhci', '-drive', 'file=%s,format=raw,if=none,id=st,readonly=on' % f(iso),
              '-device', 'usb-storage,bus=xhci.0,drive=st,removable=on,bootindex=0'])
    args = [QEMU, '-name', 'gemx-iso0', '-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg',
            '-cpu', 'host', '-smp', '4', '-m', '2G',
            '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(QEMU_DIR, 'share', 'edk2-x86_64-code.fd')),
            '-drive', 'if=pflash,format=raw,file=%s' % f(vars_)] + media + [
            '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
            '-display', 'none', '-vga', 'std', '-net', 'none', '-no-reboot']
    p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    text, t0 = '', time.time()
    try:
        while time.time() - t0 < 240 and p.poll() is None:
            time.sleep(2)
            if os.path.exists(log):
                text = open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '')
            if re.search(r'^GemX INIT: (ready|.*Data)', text, re.M):
                time.sleep(3)
                break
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
    for how, place, dm in (('cd', '/dev/sr0', 'dm-1'), ('stick', 'PARTLABEL=GemX-Live', 'dm-0')):
        text = boot(iso, how)
        cmd = re.search(r'Kernel command line: (.*)', text)
        cmd = cmd.group(1) if cmd else ''
        check('%s: gemxboot started the %s kernel' % (how, how), ('dm-mod.waitfor=%s ' % place) in cmd, cmd)
        check('%s: root /dev/%s, ext4 on dm-verity, read-only' % (how, dm),
              ('root=/dev/%s ' % dm) in cmd and re.search(r'VFS: Mounted root \(ext4 filesystem\) readonly', text)
              is not None, '\n'.join(l for l in text.splitlines() if 'device-mapper' in l or 'VFS' in l))
        check('%s: INIT is process 1' % how, 'Run /System/libexec/init as init process' in text and
              re.search(r'^GemX INIT: ', text, re.M) is not None,
              '\n'.join(text.splitlines()[-8:]))
    n, bad = len(checks), checks.count(False)
    print('iso0: %d of %d checks passed' % (n - bad, n))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
