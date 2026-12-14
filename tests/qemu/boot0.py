# boot0.py - gate boot0 (X0): the first GemX kernel boots on q35 with OVMF and runs process 1
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\boot0.py [DISK]
#
# Boots claudelocal\gemx\out\boot0\disk.img (tools\mkdisk.py boot0) under QEMU (WHPX, 4 CPUs,
# UEFI from OVMF with a fresh variable store, the disk on virtio), reads the serial line until
# QEMU ends (process 1 powers the machine off), and checks what boot0init printed and the
# kernel's configuration (claudelocal\gemx\out\kernel\pc\config).
import os, re, shutil, subprocess, sys, time

ARCH = os.environ.get('GEMX_ARCH', 'x86_64')     # (X13a: aarch64 boots QEMU's virt machine)
# X18: 32-bit ARM boots one of QEMU's machines -- raspi1ap (the Pi 1's ARM1176), raspi2b (the Pi 2's four
# Cortex-A7) or virt (a Cortex-A7, virtio) -- with the kernel and the board's device tree given directly
# (QEMU runs no Pi firmware); BOOT0_BOARD chooses, raspi2b by default
BOARD = os.environ.get('BOOT0_BOARD', 'raspi2b') if ARCH == 'arm' else None
PI_DTB = {'raspi1ap': 'bcm2835-rpi-a-plus.dtb', 'raspi2b': 'bcm2836-rpi-2-b.dtb'}

QEMU_DIR = r'C:\Program Files\qemu'
# (X27e: the 32-bit PC on QEMU's x86-64 build -- its i386 one has no WHPX and no -cpu host; IA-32 OVMF starts the
# same either way)
QEMU = os.path.join(QEMU_DIR, 'qemu-system-%s.exe' % ('x86_64' if ARCH == 'i386' else ARCH))
LOCAL = os.path.join('D:\\claudelocal', 'gemx')
LANE = int(os.environ.get('GEMX_LANE') or 0)     # (X23: base0.py's lanes; X27: every architecture's)
LOCAL_OUT = os.path.join(LOCAL, ('out-lane%d' % LANE if LANE else 'out') if ARCH == 'x86_64' else
                         'out-' + ARCH + ('-lane%d' % LANE if LANE else ''))
OUT = os.path.join(LOCAL_OUT, 'boot0')
MACHINE = {'x86_64': 'pc', 'aarch64': 'arm64', 'arm': 'rpi', 'i386': 'pc32', 'riscv64': 'rv64', 'riscv32': 'rv32'}[ARCH]
IMAGE = {'x86_64': 'bzImage', 'aarch64': 'Image', 'arm': 'zImage', 'i386': 'bzImage'}.get(ARCH, 'Image')
# (X27g: QEMU's virt, OpenSBI, the kernel given directly -- rv32 has no UEFI.  X27h: RISC-V 64 the same for now;
# GEMX_RV64_UEFI=1 starts it by QEMU's edk2-riscv instead, as arm64's: boot0 22/22 since the kernel has ACPI (edk2
# hands the stub ACPI alone, no device tree -- without ACPI of_parse_and_init_cpus found no boot hart, X27h))
RISCV = ARCH == 'riscv32' or (ARCH == 'riscv64' and not os.environ.get('GEMX_RV64_UEFI'))
FW = {'riscv64': 'riscv'}.get(ARCH, ARCH)
CPUS = 1 if BOARD == 'raspi1ap' else 4

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('boot0: %-38s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))


def main(argv):
    disk = argv[0] if argv else os.path.join(OUT, 'disk.img')
    if not os.path.exists(disk):
        sys.exit('boot0: no %s (py -I tools\\mkdisk.py boot0)' % disk)
    log = os.path.join(OUT, 'serial.log')
    vars_ = os.path.join(OUT, 'efivars.fd')
    if ARCH != 'arm' and not RISCV:
        shutil.copy(os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd' if ARCH in ('x86_64', 'i386') else
                                 'edk2-riscv-vars.fd' if ARCH == 'riscv64' else 'edk2-arm-vars.fd'), vars_)
    if os.path.exists(log):
        os.remove(log)
    f = lambda p: p.replace(os.sep, '/')
    if ARCH in ('x86_64', 'i386'):          # (X27e: the 32-bit PC, IA-32 OVMF)
        machine = ['-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg', '-cpu', 'host']
    elif ARCH == 'aarch64':                 # (no WHPX for arm64: TCG, the CPU with every feature, its
        machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-cpu', 'max,pauth-impdef=on']  # cheap PAC)
    elif ARCH == 'riscv64':
        machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-bios', 'default']
    if RISCV:
        machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-bios', 'default']
    if ARCH == 'arm' or RISCV:              # the kernel and the board's device tree straight from out-arm
        kdir = os.path.join(LOCAL_OUT, 'kernel', MACHINE)
        # (X27: the disk's own kernel, mkdisk's copy beside it -- out\kernel's is the last disk's command line)
        own = os.path.join(os.path.dirname(os.path.abspath(disk)), IMAGE)
        boot = ['-kernel', f(own if os.path.exists(own) else os.path.join(kdir, IMAGE))]
        if RISCV:
            machine += ['-smp', str(CPUS), '-m', '1G']
            drive = ['-drive', 'file=%s,format=raw,if=none,id=d0,snapshot=on' % f(disk), '-device', 'virtio-blk-device,drive=d0']
        elif BOARD == 'virt':
            machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-cpu', 'cortex-a7', '-smp', str(CPUS), '-m', '1G']
            drive = ['-drive', 'file=%s,format=raw,if=none,id=d0,snapshot=on' % f(disk), '-device', 'virtio-blk-device,drive=d0']
        else:                               # (the board's own CPUs and memory)
            machine = ['-M', BOARD, '-accel', 'tcg,thread=multi']
            boot += ['-dtb', f(os.path.join(kdir, 'dtbs', PI_DTB[BOARD]))]
            drive = ['-drive', 'file=%s,format=raw,if=sd,snapshot=on' % f(disk)]
        args = [QEMU, '-name', 'gemx-boot0'] + machine + boot + drive + [
            '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
            '-display', 'none', '-no-reboot']
    else:
        args = [QEMU, '-name', 'gemx-boot0'] + machine + ['-smp', str(CPUS), '-m', '1G',
                '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(QEMU_DIR, 'share', 'edk2-%s-code.fd' % FW)),
                '-drive', 'if=pflash,format=raw,file=%s' % f(vars_),
                '-drive', 'file=%s,format=raw,if=virtio,snapshot=on' % f(disk),
                '-chardev', 'file,id=s0,path=%s' % f(log), '-serial', 'chardev:s0',
                '-display', 'none', '-net', 'none', '-no-reboot'] + (['-vga', 'std'] if ARCH in ('x86_64', 'i386') else [])
    t0 = time.time()
    try:
        r = subprocess.run(args, capture_output=True, text=True, timeout=180 if ARCH in ('x86_64', 'i386') else 600)
        ended = True
    except subprocess.TimeoutExpired:
        ended = False
    secs = time.time() - t0
    text = open(log, 'rb').read().decode('utf-8', 'replace').replace('\r', '') if os.path.exists(log) else ''
    said = [l[6:] for l in text.splitlines() if l.startswith('BOOT0 ')]

    def v(key):
        """the rest of the BOOT0 line whose text starts with key (keys may share first words)"""
        for l in said:
            if l.startswith(key + ' '):
                return l[len(key) + 1:]
        return ''
    lines = {k: v(k) for k in ('hello from process 1',) if v(k)}

    check('QEMU ended (process 1 powered off)', ended and 'done, powering off' in text, '%.1f s' % secs)
    check('kernel 6.18', v('kernel').startswith('6.18.'), v('kernel'))
    check('process 1 is boot0init', 'hello from process 1' in lines and v('hello from process 1') == '(pid 1)')
    check('preemptive SMP kernel', 'SMP' in v('version') and 'PREEMPT' in v('version'), v('version'))
    if ARCH == 'arm':                       # (uname's armv6l on the Pi 1, armv7l on the others)
        check('arm (%s)' % BOARD, v('machine') == ('armv6l' if BOARD == 'raspi1ap' else 'armv7l'), v('machine'))
    else:                                   # (the 32-bit PC's uname: i686)
        check(ARCH, v('machine') == {'i386': 'i686'}.get(ARCH, ARCH), v('machine'))
    check('root on GemX-A, EROFS, read-only', ' / ' in v('root') and 'erofs' in v('root') and ' ro' in v('root'), v('root'))
    check('root not writable', v('root read-only') == 'yes')
    check('tmpfs works', v('tmpfs') == 'ok')
    check('all %d CPUs up' % CPUS, v('cpus') == str(CPUS), v('cpus'))
    check('a thread ran on every CPU', v('threads ran on cpus') == '%d/%d' % (CPUS, CPUS), v('threads ran on cpus'))
    check('lockdown integrity', '[integrity]' in v('lockdown'), v('lockdown'))
    check('LSMs: lockdown, yama, landlock', all(x in v('lsm') for x in ('lockdown', 'yama', 'landlock')), v('lsm'))
    check('no kernel warnings or oopses', not re.search(r'WARNING:|Oops|BUG:|Call Trace', text))

    cfg_path = os.path.join(LOCAL_OUT, 'kernel', MACHINE, 'config')
    cfg = open(cfg_path).read() if os.path.exists(cfg_path) else ''
    # (kCFI: all but i386, which has none, RISC-V's is off, X27; ThinLTO all but 32-bit ARM and RISC-V 32)
    for sym in (() if ARCH in ('arm', 'riscv32') else ('CONFIG_LTO_CLANG_THIN=y',)) + (
                ('CONFIG_CFI=y',) if ARCH in ('x86_64', 'aarch64', 'arm') else ()) + ('CONFIG_PREEMPT=y', 'CONFIG_SMP=y',
                'CONFIG_MODULE_SIG_FORCE=y', 'CONFIG_EFI_STUB=y', 'CONFIG_DM_VERITY=y', 'CONFIG_EROFS_FS=y'):
        check('config ' + sym, re.search('^%s$' % re.escape(sym), cfg, re.M) is not None)
    check('config: no initramfs', '# CONFIG_BLK_DEV_INITRD is not set' in cfg)
    m = re.search(r'^CONFIG_CC_VERSION_TEXT="(.*)"$', cfg, re.M)
    check('built with clang', bool(m) and 'clang' in m.group(1), m.group(1) if m else '')
    size = os.path.getsize(os.path.join(LOCAL_OUT, 'kernel', MACHINE, IMAGE))
    print('boot0: kernel image %.1f MB' % (size / 1e6))

    print('boot0: %d of %d checks passed%s' % (sum(checks), len(checks), ' on ' + BOARD if BOARD else ''))
    if not all(checks):
        print('--- serial log tail ---')
        print('\n'.join(text.splitlines()[-40:]))
        sys.exit(1)
    print('boot0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
