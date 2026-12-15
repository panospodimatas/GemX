# mkdisk.py - GemX's disk images, written on the Windows host (D5; X0w, X1)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkdisk.py boot0 [MACHINE]
#       X0w's test disk: the ESP (FAT16, tools/fat.py) with MACHINE's kernel (default pc, built
#       by tools\kernel.py) as EFI\BOOT\BOOTX64.EFI, and slot A (EROFS, tools/erofs.py) holding
#       /sbin/init = tests/boot/boot0init.c, static-PIE with musl from the sysroot
#       (tools\sysroot.py); written to D:\claudelocal\gemx\out\boot0\disk.img.
#   py -I tools\mkdisk.py disk0 [MACHINE]
#       X1's test disk: GPT with EFI, GemX-A and GemX-B (ext4 with case folding, read-only,
#       dm-verity, the D26 tree, /System/bin/init = tests/boot/disk0init.c), GemX-Swap and
#       GemX-Data (ext4 with case folding and a journal); the kernel gets slot A's verity table in
#       its built-in command line (dm-mod.create=).  ext4 images come from mke2fs.exe
#       (tools\hostw.py) with patches/e2fsprogs-win's case folding and spec lines.
#   py -I tools\mkdisk.py base0 [MACHINE]
#       X2's test disk: disk0's partitions, the slot holding the listed userland
#       (tools/userland.list, assembled and checked by tools/userland.py), INIT as
#       /System/libexec/init and the kernel's modules in /System/Modules; Data holds network.inf
#       with ssh = on and the gate's first person (gate, an admin, out\base0\gate_key.pub).
#   py -I tools\mkdisk.py dev0 [MACHINE]
#       base0's disk with the Developer component in the slots (X9e, tools\devkit.py: clang, lld, make,
#       the SDK) -- dev0's, out\dev0\disk.img.
#   py -I tools\mkdisk.py mac0 [qemu [CONSOLE]]
#       base0's disk for a real PC's USB stick (mac0: the Mac mini 2014, X7's hardware half): GEM on with the
#       gate person's session, the console on the screen, Data and swap sized for the stick -- out\mac0\disk.img.
#       With qemu: the same disk with the serial console (or CONSOLE), out\mac0-qemu[-CONSOLE] (mac1's dry run,
#       the user's QEMU image).  Every PC disk has the same kernel (D8: kernel\pc.config, every driver).
#   py -I tools\mkdisk.py rpi [--key KEY.pem | --trial]     (GEMX_ARCH=arm)
#       X28b: GemX for the Raspberry Pi 1, 2 and 3, a release image -- out-arm\rpi\gemx-VERSION-rpi.img and its
#       .img.xz (Raspberry Pi Imager, balenaEtcher, dd): one image for the three (the firmware picks the board's
#       kernel and device tree, config.txt; the ARMv6 userland runs on all), base0's slot in both slots but with
#       only the firmware a Pi can load (tools/firmware.py pi_names) and trusting KEY (GEMX.PEM: by default the
#       release's, D:\claudelocal\gemx\keys\system-release.pem, never the gates'), and a small Data with no one
#       on it, SSH off, GEM on: the first start shows the Welcome form (X28c), which grows Data to the card's end
#       (X28d).  --trial: a key of the gates' own for the release image's gate (rpi0), the file named
#       gemx-VERSION-rpi-trial.img(.xz) -- never published.
#   py -I tools\mkdisk.py update OUT.UPD [MACHINE]
#       X8c's update file: the same slot as base0's, GemX UPDATE_VERSION, and a kernel for each
#       slot, signed (tools\mkupdate.py, the gates' system key) -- upd0's.
import hashlib, os, shutil, struct, subprocess, sys, uuid, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, erofs, fat, fetch, hostw, kernel, sysroot  # noqa: E402

GEMX = hostw.GEMX
OUT = arch.OUT                              # (GEMX_ARCH's: out, out-aarch64)
SECTOR = 512
MB = 1024 * 1024
ESP_TYPE = 'C12A7328-F81F-11D2-BA4B-00A0C93EC93B'
LINUX_FS_TYPE = '0FC63DAF-8483-4772-8E79-3D69D8477DE4'

# every GemX program gets these (plan section 9); _FORTIFY_SOURCE comes with fortify-headers (X2)
HARDEN = ['-O2', '-Wall', '-Werror', '-fstack-protector-strong'] + arch.STACK_CLASH.split() + [
          '-ftrivial-auto-var-init=zero']


def die(msg):
    sys.exit('mkdisk: ' + msg)


def static_pie(src, out):
    """A static-PIE musl program from one C file, linked by hand (X0w, before compiler-rt)."""
    lib = os.path.join(sysroot.SYSROOT, 'usr', 'lib')
    cc = os.path.join(hostw.LLVMW, 'clang.exe')
    base = ['--target=' + sysroot.TARGET, '--sysroot=' + sysroot.SYSROOT]
    obj = out + '.o'
    # compiler-rt's builtins when there are: aarch64's 128-bit long double needs its soft-float helpers
    rt = os.path.join(sysroot.RESOURCE, 'lib', arch.TRIPLE_FULL, 'libclang_rt.builtins.a')
    builtins = [rt] if os.path.exists(rt) else []
    r = subprocess.run([cc] + base + HARDEN + ['-fPIE', '-c', src, '-o', obj])
    if r.returncode:
        die('compiling %s failed' % src)
    r = subprocess.run([cc] + base + ['-fuse-ld=lld', '-static-pie', '-nostdlib', '-Wl,-z,relro,-z,now', '-Wl,--no-dynamic-linker',
                                      os.path.join(lib, 'rcrt1.o'), os.path.join(lib, 'crti.o'), obj,
                                      os.path.join(lib, 'libc.a')] + builtins + [os.path.join(lib, 'crtn.o'), '-o', out])
    if r.returncode:
        die('linking %s failed' % out)


def write_gpt(disk, parts, total_size, mbr_fat=None):
    """parts: (type GUID, name, image file); each starts on a 1 MiB boundary (from the NetBSD edition).
    mbr_fat: the index of a FAT partition the MBR names too -- a hybrid MBR, for firmware that reads no GPT
    (the Pi 1 to 3's, X18; Linux takes a hybrid MBR's GPT)"""
    n_entries, entry_size = 128, 128
    first_usable, lba = 2048, 2048
    layout = []
    for type_guid, name, image, size in parts:
        size = max(size or 0, os.path.getsize(image))
        sectors = (size + SECTOR - 1) // SECTOR
        layout.append((type_guid, name, image, lba, lba + sectors - 1))
        lba = ((lba + sectors + 2047) // 2048) * 2048
    total_sectors = max(total_size // SECTOR, lba + 2048)
    last_usable = total_sectors - 34
    entries = b''
    for type_guid, name, image, start, end in layout:
        entries += (uuid.UUID(type_guid).bytes_le + uuid.uuid4().bytes_le + struct.pack('<QQQ', start, end, 0) +
                    name.encode('utf-16-le').ljust(72, b'\0'))
    entries = entries.ljust(n_entries * entry_size, b'\0')
    ecrc = zlib.crc32(entries) & 0xffffffff
    disk_guid = uuid.uuid4().bytes_le

    def header(current, backup, entries_lba):
        h = struct.pack('<8sIIIIQQQQ16sQIII', b'EFI PART', 0x00010000, 92, 0, 0, current, backup,
                        first_usable, last_usable, disk_guid, entries_lba, n_entries, entry_size, ecrc)
        h = h[:16] + struct.pack('<I', zlib.crc32(h) & 0xffffffff) + h[20:]
        return h.ljust(SECTOR, b'\0')

    with open(disk, 'wb') as f:
        f.truncate(total_sectors * SECTOR)
        mbr = bytearray(SECTOR)                         # the protective MBR
        if mbr_fat is None:
            mbr[446:462] = struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF, 1,
                                       min(total_sectors - 1, 0xFFFFFFFF))
        else:                                           # the FAT first (FAT16 LBA, 0Eh), then GPT's own area
            _, _, _, s, e = layout[mbr_fat]
            mbr[446:462] = struct.pack('<BBBBBBBBII', 0x80, 0xFE, 0xFF, 0xFF, 0x0E, 0xFE, 0xFF, 0xFF, s, e - s + 1)
            mbr[462:478] = struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0xEE, 0xFE, 0xFF, 0xFF, 1, first_usable - 1)
        mbr[510:512] = b'\x55\xaa'
        f.seek(0)
        f.write(mbr)
        f.write(header(1, total_sectors - 1, 2))
        f.write(entries)
        f.seek((total_sectors - 33) * SECTOR)
        f.write(entries)
        f.write(header(total_sectors - 1, 1, total_sectors - 33))
        for _, _, image, start, _ in layout:
            f.seek(start * SECTOR)
            with open(image, 'rb') as src:
                shutil.copyfileobj(src, f, MB)
    print('mkdisk: %s: %d MB: %s' % (os.path.basename(disk), total_sectors * SECTOR // MB,
                                     ', '.join('%s at %d MB' % (n, s * SECTOR // MB) for _, n, _, s, _ in layout)))


def boot0(machine=arch.MACHINE):
    # the disks share one kernel build; boot0 needs X0w's command line built in
    kernel.build(machine, kernel.DEFAULT_CMDLINE)
    kimg = os.path.join(OUT, 'kernel', machine, arch.A['image_name'])
    if not os.path.exists(os.path.join(sysroot.SYSROOT, 'usr', 'lib', 'libc.a')):
        die('no sysroot (py -I tools\\sysroot.py musl-static)')
    work = os.path.join(OUT, 'disk', 'boot0')
    if os.path.isdir(work):
        shutil.rmtree(work)
    root = os.path.join(work, 'root')
    for d in ('sbin', 'proc', 'sys', 'tmp', 'dev'):
        os.makedirs(os.path.join(root, d))
    static_pie(os.path.join(REPO, 'tests', 'boot', 'boot0init.c'), os.path.join(root, 'sbin', 'init'))
    slot = os.path.join(work, 'root.erofs')
    erofs.make(slot, root, 'GemX-A')
    esp = os.path.join(work, 'esp.img')
    if arch.A['efi_boot']:
        fat.make(esp, 64, 'EFI', {'EFI/BOOT/' + arch.A['efi_boot']: kimg})
    elif arch.ARCH == 'arm':
        fat.make(esp, 64, 'EFI', pi_boot(work, kimg, machine))
    else:                                   # (RISC-V 32, X27g: no UEFI -- QEMU starts the kernel, kept beside it)
        fat.make(esp, 64, 'EFI', {'KERNELA.IMG': kimg})
    os.makedirs(os.path.join(OUT, 'boot0'), exist_ok=True)
    disk = os.path.join(OUT, 'boot0', 'disk.img')
    # the slot's partition is 64 MiB, room for X1's verity tree; 256 MiB in all (QEMU's SD cards are a power
    # of two)
    write_gpt(disk, [(ESP_TYPE, 'EFI', esp, 64 * MB), (LINUX_FS_TYPE, 'GemX-A', slot, 64 * MB)],
              (1 + 64 + 64 + 1) * MB if arch.A['efi_boot'] else 256 * MB, mbr_fat=None if arch.A['efi_boot'] else 0)
    # its kernel beside it, as base0's (X27): the next disk's build replaces out\kernel's, and QEMU starts this one
    shutil.copyfile(kimg, os.path.join(OUT, 'boot0', arch.A['image_name']))


# the 32-bit Pis' config.txt (D36): the firmware starts the kernel in 32-bit mode with the board's mainline
# device tree (the firmware's own names are the Raspberry Pi kernel's); its rainbow off; the serial line on
PI_CONFIG = """# config.txt - GemX on the Raspberry Pi 1 B+, 2, 3 A+ and 3 B+ (X18, D36)
arm_64bit=0
kernel=%s
disable_splash=1
enable_uart=1
[board-type=0x3]
device_tree=bcm2835-rpi-b-plus.dtb
[board-type=0x2]
device_tree=bcm2835-rpi-a-plus.dtb
[board-type=0x4]
device_tree=bcm2836-rpi-2-b.dtb
[board-type=0x8]
device_tree=bcm2837-rpi-3-b.dtb
[board-type=0xd]
device_tree=bcm2837-rpi-3-b-plus.dtb
[board-type=0xe]
device_tree=bcm2837-rpi-3-a-plus.dtb
[all]
"""


def pi_boot(work, kimg, machine, kernels=None):
    """The 32-bit Pis' boot partition (D36): the Raspberry Pi firmware (tools/pins.txt's rpifw), config.txt,
    the kernel and the boards' device trees, all at its top.  kernels: {name: path} instead of kimg as zImage,
    the first the one config.txt starts (base0's: each slot's, KERNELA.IMG and KERNELB.IMG)"""
    kernels = kernels or {'zImage': kimg}
    files = {}
    for folder, url, _a, _h in fetch.pins():
        if folder == 'rpifw' and not url.endswith(('_cd.elf', '_cd.dat')):    # (the cut-down firmware unused)
            files[url.rsplit('/', 1)[1]] = fetch.path_of(folder, url)
    cfg = os.path.join(work, 'config.txt')
    with open(cfg, 'w', newline='\n') as f:
        f.write(PI_CONFIG % next(iter(kernels)))
    files['config.txt'] = cfg
    files.update(kernels)
    dtbs = os.path.join(OUT, 'kernel', machine, 'dtbs')
    for d in sorted(os.listdir(dtbs)):
        files[d] = os.path.join(dtbs, d)
    return files


# X27i, X27j: the Raspberry Pi 4 and 5 start the arm64 disk too -- their firmware (the Pi 4's start4.elf in the
# boot partition, the Pi 5's in its EEPROM) reads the ESP through a hybrid MBR as the 32-bit Pis' does (D36), its
# config.txt, the slot's kernel at the top, and the board's mainline device tree under the name the firmware looks
# for; UEFI machines (virt, the gates) go on through EFI/BOOT/BOOTAA64.EFI as before.  The updater keeps
# config.txt's kernel= line (the slot first) and tryboot.txt (the slot once, init/update.c's pi_machine).
PI64_CONFIG = """# config.txt - GemX on the Raspberry Pi 4 and 5 (X27; D36): 64-bit, the boards' mainline device trees
arm_64bit=1
kernel=%s
disable_splash=1
enable_uart=1
"""
# (the firmware's name for each board's tree: mainline's file)
PI64_DTBS = {'bcm2711-rpi-4-b.dtb': 'bcm2711-rpi-4-b.dtb', 'bcm2711-rpi-400.dtb': 'bcm2711-rpi-400.dtb',
             'bcm2711-rpi-cm4.dtb': 'bcm2711-rpi-cm4-io.dtb', 'bcm2712-rpi-5-b.dtb': 'bcm2712-rpi-5-b.dtb',
             'bcm2712d0-rpi-5-b.dtb': 'bcm2712-d-rpi-5-b.dtb'}


def pi64_boot(work, machine, kernels):
    """The Pi 4's and 5's files at the top of the arm64 ESP: config.txt, the slots' kernels (KERNELA.IMG,
    KERNELB.IMG: arm64's Image, which the firmware starts as it is), the boards' trees, and the Pi 4's
    firmware when tools/pins.txt has it (rpifw4: start4.elf, fixup4.dat)."""
    files = {}
    for folder, url, _a, _h in fetch.pins():
        if folder == 'rpifw4':
            files[url.rsplit('/', 1)[1]] = fetch.path_of(folder, url)
    cfg = os.path.join(work, 'config.txt')
    with open(cfg, 'w', newline='\n') as f:
        f.write(PI64_CONFIG % next(iter(kernels)))
    files['config.txt'] = cfg
    files.update(kernels)
    dtbs = os.path.join(OUT, 'kernel', machine, 'dtbs', 'broadcom')
    for name, src in PI64_DTBS.items():
        if os.path.exists(os.path.join(dtbs, src)):
            files[name] = os.path.join(dtbs, src)
    return files


# ---- X1: ext4 slots with case folding under dm-verity, Data, the D26 tree -------------------------
SWAP_TYPE = '0657FD6D-A4AB-43C4-84E5-0933C84B4F4F'
EPOCH = 1763078400                  # file and file-system times on the disks (reproducible images)


def fold_clashes(stage, exact=()):
    """Names in one folded folder that fold to the same name (D27): the image would hide one of
    them.  Python's casefold + NFD stands in for the kernel's utf8 tables; folders in EXACT (and
    below them) keep exact names."""
    import unicodedata
    clashes = []
    for root, dirs, files in os.walk(stage):
        rel = '/' + os.path.relpath(root, stage).replace(os.sep, '/').lstrip('./')
        rel = '/' if rel in ('/', '/.') else rel
        if any(rel == e or rel.startswith(e + '/') for e in exact):
            continue
        seen = {}
        for n in dirs + files:
            key = unicodedata.normalize('NFD', n).casefold()
            if key in seen:
                clashes.append('%s: %s and %s' % (rel, seen[key], n))
            seen[key] = n
    return clashes


def mke2fs(image, stage, size_mb, label, uuid_, journal=False, exact=(), spec=None):
    """An ext4 image with case folding (D27) filled from STAGE: every directory folded but the
    EXACT ones; SPEC lines (symlinks, modes, owners) applied after (patches/e2fsprogs-win)."""
    env = hostw.env()
    env['MKE2FS_CONFIG'] = os.path.join(hostw.HOST, 'mke2fs.conf')
    env['E2FS_CASEFOLD_ROOT'] = '1'
    env['E2FS_CASEFOLD_EXACT'] = ':'.join(exact)
    env['E2FSPROGS_FAKE_TIME'] = str(EPOCH)
    # modes and owners: Windows' stat gives folders 0777 and files 0666, so every staged folder
    # gets 0755 and every file 0644, root's, before SPEC's own lines (which win: applied later)
    defaults = ['m / 0755 0 0']
    for root, dirs, files in os.walk(stage):
        rel = os.path.relpath(root, stage).replace(os.sep, '/')
        rel = '' if rel == '.' else '/' + rel
        esc = lambda s: s.replace(' ', '\\040')     # (a space as fstab's escape: patches/e2fsprogs-win)
        defaults += ['m %s/%s 0755 0 0' % (esc(rel), esc(d)) for d in dirs] + \
            ['m %s/%s 0644 0 0' % (esc(rel), esc(f)) for f in files]
    full = image + '.spec'
    with open(full, 'w', newline='\n') as f:
        f.write('\n'.join(defaults) + '\n')
        if spec:
            f.write(open(spec, encoding='utf-8').read())
    env['E2FS_SPEC'] = full
    clashes = fold_clashes(stage, exact)
    if clashes:
        die('%s: names that fold together (D27):\n  %s' % (label, '\n  '.join(clashes)))
    if os.path.exists(image):
        os.remove(image)
    # populate copies the source's times: give every staged file the same one (the same tree
    # gives the same image, and the same root hash)
    for root, dirs, files in os.walk(stage):
        for n in dirs + files:
            os.utime(os.path.join(root, n), (EPOCH, EPOCH))
    os.utime(stage, (EPOCH, EPOCH))
    feats = 'casefold' + ('' if journal else ',^has_journal')
    seed = str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:' + label))
    r = subprocess.run([os.path.join(hostw.BIN, 'mke2fs.exe'), '-q', '-F', '-t', 'ext4', '-b', '4096', '-O', feats,
                        '-E', 'encoding=utf8,hash_seed=%s,root_owner=0:0' % seed, '-U', uuid_, '-L', label,
                        '-d', stage, image, '%dM' % size_mb], env=env)
    if r.returncode:
        die('mke2fs %s failed' % label)
    return image


def d26_tree(stage, init=None):
    """The slot's tree (D26), with INIT as /System/bin/init when given; returns the spec lines."""
    kernel.case_sensitive(stage)            # exact folders may hold names differing in case
    for d in ('Applications', 'Media', 'home', 'dev', 'proc', 'sys', 'run', 'tmp', 'var',
              'System/Settings', 'System/Fonts', 'System/bin', 'System/lib', 'System/libexec', 'System/share',
              'System/include/linux', 'System/Drivers/Firmware', 'System/Modules',
              'System/GEM/Applications', 'System/GEM/bin', 'System/GEM/lib', 'System/GEM/libexec', 'System/GEM/share'):
        os.makedirs(os.path.join(stage, *d.split('/')), exist_ok=True)
    spec = ['l /bin System/bin', 'l /usr System', 'l /etc System/Settings', 'm /tmp 1777 0 0',
            'r /lost+found']                # the read-only slot needs none (Data keeps its own)
    if init:
        shutil.copyfile(init, os.path.join(stage, 'System', 'bin', 'init'))
        spec.append('m /System/bin/init 0755 0 0')
    open(os.path.join(stage, 'System', 'Settings', 'hostname'), 'w', newline='\n').write('gemx\n')
    return spec


def disk0(machine=arch.MACHINE):
    """X1's test disk: GPT EFI, GemX-A and GemX-B (ext4 + case folding, dm-verity), GemX-Swap,
    GemX-Data (ext4 + case folding, journal); the kernel's built-in command line sets up the
    verity root of slot A."""
    import verity
    work = os.path.join(OUT, 'disk', 'disk0')
    if os.path.isdir(work):
        hostw.rmtree(work)
    os.makedirs(work)
    init = os.path.join(work, 'disk0init')
    static_pie(os.path.join(REPO, 'tests', 'boot', 'disk0init.c'), init)
    stage = os.path.join(work, 'slot')
    spec = d26_tree(stage, init)
    inc = os.path.join(stage, 'System', 'include', 'linux')
    open(os.path.join(inc, 'xt_mark.h'), 'w', newline='\n').write('lower')
    open(os.path.join(inc, 'xt_MARK.h'), 'w', newline='\n').write('upper')
    nb = os.path.join(stage, 'System', 'GEM', 'Applications', 'Notepad.axf')
    os.makedirs(nb)
    open(os.path.join(nb, 'Notepad.prg'), 'wb').close()
    specf = os.path.join(work, 'slot.spec')
    open(specf, 'w', newline='\n').write('\n'.join(spec) + '\n')
    slot = mke2fs(os.path.join(work, 'slot.ext4'), stage, 32, 'GemX-A',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:disk0:slot')), exact=['/System/include'], spec=specf)
    v = verity.make(slot, salt=hashlib.sha256(b'gemx:disk0:GemX-A').digest())
    print('mkdisk: slot %d blocks, root hash %s' % (v['data_blocks'], v['root']))
    # data: what INIT keeps writable (D26)
    dstage = os.path.join(work, 'data')
    for d in ('home', 'Applications', 'Settings', '.overlay/Applications', '.overlay/Settings', 'db', 'log', 'tmp',
              'root'):
        os.makedirs(os.path.join(dstage, *d.split('/')))
    dspec = os.path.join(work, 'data.spec')
    open(dspec, 'w', newline='\n').write('m /tmp 1777 0 0\nm /root 0700 0 0\n')
    data = mke2fs(os.path.join(work, 'data.ext4'), dstage, 64, 'GemX-Data',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:disk0:data')), journal=True, spec=dspec)
    swap = os.path.join(work, 'swap.img')
    with open(swap, 'wb') as f:
        f.truncate(16 * MB)
    # the kernel with slot A's verity table built in
    cmdline = ('dm-mod.create="%s" dm-mod.waitfor=PARTLABEL=GemX-A root=/dev/dm-0 rootfstype=ext4 ro rootwait '
               'console=ttyS0,115200 init=/System/bin/init' % verity.table('gemx-a', 'PARTLABEL=GemX-A', v))
    kernel.build(machine, cmdline)
    bz = os.path.join(OUT, 'kernel', machine, 'bzImage')
    esp = os.path.join(work, 'esp.img')
    fat.make(esp, 64, 'EFI', {'EFI/BOOT/BOOTX64.EFI': bz, 'EFI/GEMX/A.EFI': bz, 'EFI/GEMX/B.EFI': bz})
    os.makedirs(os.path.join(OUT, 'disk0'), exist_ok=True)
    write_gpt(os.path.join(OUT, 'disk0', 'disk.img'),
              [(ESP_TYPE, 'EFI', esp, 64 * MB), (LINUX_FS_TYPE, 'GemX-A', slot, 48 * MB),
               (LINUX_FS_TYPE, 'GemX-B', slot, 48 * MB), (SWAP_TYPE, 'GemX-Swap', swap, 16 * MB),
               (LINUX_FS_TYPE, 'GemX-Data', data, 64 * MB)], (1 + 64 + 48 + 48 + 16 + 64 + 1) * MB)


# ---- X2: the listed userland, INIT, modules, the first person ----------------------------------
def tree_size(root):
    return sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(root) for f in fs)


def gate_key(out):
    """The gates' SSH key (a test key, made once; not a secret: it opens only the gate machines)."""
    key = os.path.join(out, 'gate_key')
    if not os.path.exists(key):
        os.makedirs(out, exist_ok=True)
        r = subprocess.run([shutil.which('ssh-keygen') or 'ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-C', 'gemx-gate',
                            '-f', key])
        if r.returncode:
            die('ssh-keygen failed')
    return open(key + '.pub', encoding='utf-8').read().strip()


# the gate person's password on the gate disks (a test value: admind's and the login form's checks, usr0)
GATE_PASSWORD = 'gate-Admin-7'

# the system's version on the disks made here (/System/GEM/share/SystemVersion, the updater's: X8c), and
# the one upd0's update file says -- the same system, newer
SYSTEM_VERSION = '0.8.0'

# the console: the serial line on QEMU, the screen on a machine with none (mac0's stick: the Mac mini);
# one kernel for every PC (D8), so the disk chooses it, not the kernel
CONSOLE = None


def console(machine):
    return CONSOLE or arch.A['console']


def screen_options(machine):
    """The command line's part for the boot screen (init/bootscreen.c): no cursor on the screen's console;
    where the console is the screen (the Mac mini), the kernel quiet there too (errors only; the whole log
    in dmesg and BOOTLOG), and INIT's lines go into the kernel's log, all of them (printk.devkmsg=on: no
    rate limit) -- with fbcon's deferred takeover, nothing but the firmware's picture, then GemX's, until
    the Desktop."""
    o = 'vt.global_cursor_default=0'
    if console(machine).startswith('tty0'):
        o += ' quiet loglevel=3 printk.devkmsg=on'
    return o
UPDATE_VERSION = '0.8.1'


def slot_image(machine, work, version, developer=False, pi=False):
    """The listed userland as a slot (X2), INIT as process 1, the modules, the system's version and key
    (X8c), with developer the Developer component (X9e, tools/devkit.py): (the ext4 image with its hash
    tree after it, the verity values).  pi: only the firmware a Pi 1, 2 or 3 can load (X28b)."""
    import mkupdate, userland, verity
    # the kernel's modules: built (and signed) with any command line; each slot's own kernel is
    # relinked with its verity table (slot_kernel), the modules and their signing key stay the same
    mods = os.path.join(OUT, 'kernel', machine, 'modules')
    kernel.modules(machine)                 # this configuration's modules, fresh
    stage = os.path.join(work, 'slot')
    spec = d26_tree(stage)
    st, wanted = userland.assemble(stage)
    problems, elves = userland.check(st, wanted)
    for p in problems:
        print('mkdisk: userland: ' + p)
    if problems:
        die('the userland check failed')
    for f in os.listdir(mods):
        shutil.copyfile(os.path.join(mods, f), os.path.join(stage, 'System', 'Modules', f))
    # D8: with every driver, every firmware file they load (linux-firmware, tools/firmware.py); exact names
    exact = ['/System/include']
    if kernel.every_driver_machine(machine):
        import firmware
        only = firmware.pi_names(mods) if pi else None
        print('mkdisk: firmware: %d links%s' % (firmware.stage(stage, spec, only),
                                                ', a Pi\'s: %d files and links' % len(only) if pi else ''))
        exact.append('/System/Drivers/Firmware')
        # arm64: every board's device tree, in its vendor's folder (kernel.device_trees)
        trees = os.path.join(OUT, 'kernel', machine, 'dtbs')
        if os.path.isdir(trees):
            dest = os.path.join(stage, 'System', 'Drivers', 'DeviceTrees')
            shutil.copytree(trees, dest)
            print('mkdisk: %d device trees' % sum(len(fs) for _, _, fs in os.walk(dest)))
            exact.append('/System/Drivers/DeviceTrees')
    share = os.path.join(stage, 'System', 'GEM', 'share')
    os.makedirs(os.path.join(share, 'keys'), exist_ok=True)
    open(os.path.join(share, 'SystemVersion'), 'w', newline='\n').write(version + '\n')
    open(os.path.join(share, 'keys', 'GEMX.PEM'), 'w', newline='\n').write(mkupdate.public_pem())
    spec += ['m /System/GEM/share/SystemVersion 0444 0 0', 'm /System/GEM/share/keys/GEMX.PEM 0444 0 0']
    spec += st.spec
    if developer:
        import devkit, gemx
        exact += devkit.add(stage, spec, os.path.join(gemx.OUT, 'gem'))   # (B10c: the cross kits that want them)
    specf = os.path.join(work, 'slot.spec')
    open(specf, 'w', newline='\n').write('\n'.join(spec) + '\n')
    size_mb = (tree_size(stage) * 13 // 10 // MB + 16 + 7) // 8 * 8
    slot = mke2fs(os.path.join(work, 'slot.ext4'), stage, size_mb, 'GemX-A',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:slot:' + version)), exact=exact, spec=specf)
    v = verity.make(slot, salt=hashlib.sha256(b'gemx:slot:' + version.encode()).digest())
    print('mkdisk: slot %d MB, GemX %s, %d ELF files checked, %d blocks, root hash %s' % (
        size_mb, version, elves, v['data_blocks'], v['root']))
    return slot, v


def slot_kernel(machine, v, k, out, root=None):
    """Slot k's kernel (0 GemX-A, 1 GemX-B): the slot's verity table in its built-in command line
    (CMDLINE_OVERRIDE: the firmware's options are not read); copied to out.  panic=10: a slot that cannot
    start (its root unreadable, INIT gone) restarts the machine by itself, and the firmware -- BootNext
    spent -- starts the other slot (X8c's trial).  root: (dm-mod.create's value, what dm-mod.waitfor waits for,
    the root device) for a slot elsewhere -- the ISO's live slot (tools/mkiso.py, X24a)."""
    import verity
    name = 'GemX-' + 'AB'[k]
    create, wait, dev = root or (verity.table('gemx-' + 'ab'[k], 'PARTLABEL=' + name, v), 'PARTLABEL=' + name,
                                 '/dev/dm-0')
    cmdline = ('dm-mod.create="%s" dm-mod.waitfor=%s root=%s rootfstype=ext4 ro rootwait panic=10 '
               'console=%s %s init=/System/libexec/init' % (create, wait, dev, console(machine), screen_options(machine)))
    # IPE's boot policy (X8d): modules and the kernel's file reads (firmware) only from this slot's
    # dm-verity root hash -- so not from Data, /tmp or a stick; programs are not limited (installed
    # applications are on Data), their sandbox is Landlock's
    policy = ('policy_name=GemX policy_version=0.8.0\n'
              'DEFAULT action=ALLOW\n'
              'DEFAULT op=KMODULE action=DENY\n'
              'op=KMODULE dmverity_roothash=sha256:%s action=ALLOW\n'
              'DEFAULT op=FIRMWARE action=DENY\n'
              'op=FIRMWARE dmverity_roothash=sha256:%s action=ALLOW\n' % (v['root'], v['root']))
    kernel.build(machine, cmdline, ipe_policy=policy, with_modules=False)   # (slot_image installed them)
    shutil.copyfile(os.path.join(OUT, 'kernel', machine, arch.A['image_name']), out)
    return out


def update(path, machine=arch.MACHINE):
    """X8c's update file at path: base0's slot as GemX UPDATE_VERSION, its two kernels, signed."""
    import mkupdate
    work = os.path.join(os.path.dirname(os.path.abspath(path)), 'update-work')   # beside it: each lane its own
    if os.path.isdir(work):
        hostw.rmtree(work)
    os.makedirs(work)
    slot, v = slot_image(machine, work, UPDATE_VERSION)
    ka = slot_kernel(machine, v, 0, os.path.join(work, 'A.EFI'))
    kb = slot_kernel(machine, v, 1, os.path.join(work, 'B.EFI'))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    return mkupdate.make(slot, ka, kb, path, UPDATE_VERSION)


def base0(machine=arch.MACHINE, name='base0', developer=False, gem=False, data_mb=128, swap_mb=64):
    """X2's test disk: the listed userland in slot A (and B), INIT as process 1, the modules,
    Data with SSH on and the gate's first person (base0's key).  dev0 (X9e): the same with the Developer
    component in the slots."""
    work = os.path.join(OUT, 'disk', name)
    out = os.path.join(OUT, name)
    if os.path.isdir(work):
        hostw.rmtree(work)
    os.makedirs(work)
    slot, v = slot_image(machine, work, SYSTEM_VERSION, developer)
    # Data: disk0's folders, network.inf (an admin's change: SSH on), the first person
    dstage = os.path.join(work, 'data')
    for d in ('home', 'Applications', 'Settings', '.overlay/Applications', '.overlay/Settings', 'db/gem', 'log',
              'tmp', 'root'):
        os.makedirs(os.path.join(dstage, *d.split('/')))
    open(os.path.join(dstage, 'Settings', 'network.inf'), 'w', newline='\n').write(
        '; %s: the gate machine\nname = gemx-%s\naddress = dhcp\nssh = on\n' % (name, name))
    open(os.path.join(dstage, 'db', 'gem', 'first-person'), 'w', newline='\n').write(
        'name = gate\nadmin = yes\nkey = %s\npassword = %s\n' % (gate_key(os.path.join(OUT, 'base0')), GATE_PASSWORD))
    # GEM: off (the gates start GEM.PRG over SSH; gem0f takes GEM.OFF away), and when on, the gate's
    # session started without the login form
    if name.startswith('mac0'):             # INIT's boot log on the ESP (EFI\GEMX\BOOTLOG.TXT): no serial line
        open(os.path.join(dstage, 'db', 'gem', 'BOOTLOG'), 'w', newline='\n').write('; mac0: the boot log on the ESP\n')
    if not gem:                             # (mac0: GEM on, the session on the Mac's screen)
        open(os.path.join(dstage, 'db', 'gem', 'GEM.OFF'), 'w', newline='\n').write(
            '; base0: GEM.PRG is the gates\' own (INIT starts no sessiond)\n')
    open(os.path.join(dstage, 'db', 'gem', 'LOGIN.INF'), 'w', newline='\n').write(
        '; base0: the gate person\'s session at the start, no login form\nautologin = gate\n')
    dspec = os.path.join(work, 'data.spec')
    open(dspec, 'w', newline='\n').write('m /tmp 1777 0 0\nm /root 0700 0 0\nm /db/gem/first-person 0600 0 0\n')
    data = mke2fs(os.path.join(work, 'data.ext4'), dstage, data_mb, 'GemX-Data',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:%s:data' % name)), journal=True, spec=dspec)
    swap = os.path.join(work, 'swap.img')
    with open(swap, 'wb') as f:
        f.truncate(swap_mb * MB)
    # each slot's kernel with its own verity table (the same image in both; X8c); A's the fallback path's
    ka = slot_kernel(machine, v, 0, os.path.join(work, 'A.EFI'))
    kb = slot_kernel(machine, v, 1, os.path.join(work, 'B.EFI'))
    # the ESP: GemX's boot program (boot/gemxboot.c: the picture, then its kernel) in front of each slot's
    # kernel and of the fallback path's, the picture beside them (init/update.c keeps them so)
    import userland
    esp = os.path.join(work, 'esp.img')
    # (X27h: not RISC-V 64's yet -- LLVM makes no RISC-V PE for GEMXBOOT.EFI: the slots' kernels as RISC-V 32's, slot
    # A's the firmware's default boot program too, which edk2 starts (boot0 with GEMX_RV64_UEFI=1: ACPI, X27h))
    if arch.A['efi_boot'] and arch.ARCH != 'riscv64':
        import efiboot
        gx = efiboot.build()
        files = {'EFI/BOOT/' + arch.A['efi_boot']: gx, 'EFI/BOOT/KERNEL.EFI': ka,
                 'EFI/GEMX/A.EFI': gx, 'EFI/GEMX/B.EFI': gx,
                 'EFI/GEMX/KERNELA.EFI': ka, 'EFI/GEMX/KERNELB.EFI': kb,
                 'EFI/GEMX/BOOT.IMG': userland.boot_image()}
        if arch.PC:                         # X24d: GemX's icon in a Mac's boot picker
            import macicon
            files['.VolumeIcon.icns'] = macicon.build(os.path.join(arch.OBJ, 'macicon', 'VolumeIcon.icns'))
        if arch.ARCH == 'aarch64':          # X27: the Pi 4 and 5 start the same disk
            files.update(pi64_boot(work, machine, {'KERNELA.IMG': ka, 'KERNELB.IMG': kb}))
        if name.startswith('mac0'):         # INIT's boot log from before the modules (init.c bootlog_early)
            flag = os.path.join(work, 'BOOTLOG')
            open(flag, 'w', newline='\n').write('; mac0: INIT\'s boot log from the start, EFI\\GEMX\\BOOTLOG.TXT\n')
            files['EFI/GEMX/BOOTLOG'] = flag
    elif arch.ARCH == 'arm':               # the 32-bit Pis (D36): the firmware starts slot A's kernel
        files = pi_boot(work, ka, machine, {'KERNELA.IMG': ka, 'KERNELB.IMG': kb})
        files['BOOT.IMG'] = userland.boot_image()
    else:                                  # (X27g, RISC-V 32: no UEFI -- QEMU starts the kernel beside the disk)
        files = {'KERNELA.IMG': ka, 'KERNELB.IMG': kb, 'BOOT.IMG': userland.boot_image()}
        if arch.A['efi_boot']:
            files['EFI/BOOT/' + arch.A['efi_boot']] = ka
    esp_mb = fat.size_mb(files)             # 64 MB; 128 for arm64's kernels with every driver built in (X16)
    fat.make(esp, esp_mb, 'EFI', files)
    os.makedirs(out, exist_ok=True)
    # the slots' room: the image and a quarter more (an update may grow), whole MB
    part = os.path.getsize(slot) * 5 // 4 // MB + 8
    total = (1 + esp_mb + 2 * part + swap_mb + data_mb + 1) * MB
    if not arch.A['efi_boot']:              # (QEMU's SD cards are a power of two)
        total = 1 << (total - 1).bit_length()
    write_gpt(os.path.join(out, 'disk.img'),
              [(ESP_TYPE, 'EFI', esp, esp_mb * MB), (LINUX_FS_TYPE, 'GemX-A', slot, part * MB),
               (LINUX_FS_TYPE, 'GemX-B', slot, part * MB), (SWAP_TYPE, 'GemX-Swap', swap, swap_mb * MB),
               (LINUX_FS_TYPE, 'GemX-Data', data, data_mb * MB)], total,
              mbr_fat=None if arch.PC else 0)      # (X27: arm64's too, for the Pi 4 and 5)
    if arch.PC:                             # X24e: a PC without UEFI starts it too (bios2: upd0 under SeaBIOS)
        import biosboot
        biosboot.disk(os.path.join(out, 'disk.img'))
    # QEMU starts the kernel itself (no Pi firmware there; RISC-V 64's gates too, X27h -- tests\qemu\boot0.py): A's
    # beside the disk
    if not arch.A['efi_boot'] or arch.ARCH == 'riscv64':
        shutil.copyfile(ka, os.path.join(out, 'KERNELA.IMG'))


# ---- X28b: the 32-bit Pis' release image --------------------------------------------------------------
PI_SWAP_MB = 256                    # (the Pi 1's 512 MB of memory)
PI_DATA_MB = 512                    # Data before the Welcome form grows it to the card's end
PI_CARD = 3_800_000_000             # a 4 GB card's room, at the least (the makers' "4 GB" is 3.8 to 4.0 billion bytes)
TRIAL_KEY = os.path.join(GEMX, 'keys', 'system-trial.pem')


def pi_name(trial):
    return 'gemx-%s-rpi%s.img' % (SYSTEM_VERSION, '-trial' if trial else '')


def rpi(*argv):
    """X28b: out-arm\\rpi\\gemx-VERSION-rpi[-trial].img and .img.xz (see the head of this file)"""
    import mkupdate, release, userland
    if arch.ARCH != 'arm':
        die('rpi: the 32-bit Pis\' image is GEMX_ARCH=arm\'s')
    argv, key, trial = list(argv), release.KEY, False
    while argv:
        a = argv.pop(0)
        if a == '--key' and argv:
            key = os.path.abspath(argv.pop(0))
        elif a == '--trial':
            key, trial = TRIAL_KEY, True
        else:
            die('usage: mkdisk.py rpi [--key KEY.pem | --trial]')
    if trial and not os.path.exists(key):   # (the gates' own, made once: it opens only the trial images)
        os.makedirs(os.path.dirname(key), exist_ok=True)
        mkupdate.main(['genkey', key])
    if not os.path.exists(key):
        die('rpi: no release key %s: make it with  py -I tools\\mkupdate.py genkey %s  (and keep a copy offline)'
            % (key, key))
    if os.path.abspath(key) == os.path.abspath(mkupdate.SYSTEM_KEY):
        die('rpi: the release key must not be the gates\' system key')
    machine = arch.MACHINE
    work = os.path.join(OUT, 'disk', 'rpi')
    out = os.path.join(OUT, 'rpi')
    for d in (work, out):
        if os.path.isdir(d):
            hostw.rmtree(d)
        os.makedirs(d)
    gate_pem = mkupdate.SYSTEM_KEY
    mkupdate.SYSTEM_KEY = key               # the slot's GEMX.PEM: KEY's public half
    try:
        slot, v = slot_image(machine, work, SYSTEM_VERSION, pi=True)
    finally:
        mkupdate.SYSTEM_KEY = gate_pem
    # Data: disk0's folders, network.inf (DHCP, SSH off), no one -- INIT's sessiond shows the Welcome form
    dstage = os.path.join(work, 'data')
    for d in ('home', 'Applications', 'Settings', '.overlay/Applications', '.overlay/Settings', 'db/gem', 'log',
              'tmp', 'root'):
        os.makedirs(os.path.join(dstage, *d.split('/')))
    open(os.path.join(dstage, 'Settings', 'network.inf'), 'w', newline='\n').write(
        '; GemX on a Raspberry Pi: the wired network by DHCP, SSH off (an admin turns it on in Settings)\n'
        'name = gemx\naddress = dhcp\nssh = off\n')
    dspec = os.path.join(work, 'data.spec')
    open(dspec, 'w', newline='\n').write('m /tmp 1777 0 0\nm /root 0700 0 0\n')
    data = mke2fs(os.path.join(work, 'data.ext4'), dstage, PI_DATA_MB, 'GemX-Data',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:rpi:data:' + SYSTEM_VERSION)), journal=True, spec=dspec)
    swap = os.path.join(work, 'swap.img')
    with open(swap, 'wb') as f:
        f.truncate(PI_SWAP_MB * MB)
    ka = slot_kernel(machine, v, 0, os.path.join(work, 'A.EFI'))
    kb = slot_kernel(machine, v, 1, os.path.join(work, 'B.EFI'))
    files = pi_boot(work, ka, machine, {'KERNELA.IMG': ka, 'KERNELB.IMG': kb})
    files['BOOT.IMG'] = userland.boot_image()
    esp_mb = fat.size_mb(files)
    esp = fat.make(os.path.join(work, 'esp.img'), esp_mb, 'EFI', files)
    part = os.path.getsize(slot) * 5 // 4 // MB + 8      # (an update may grow, as base0's)
    total = (1 + esp_mb + 2 * part + PI_SWAP_MB + PI_DATA_MB + 1) * MB
    if total > PI_CARD:
        die('rpi: %d MB, more than a 4 GB card holds (%d MB)' % (total // MB, PI_CARD // MB))
    img = os.path.join(out, pi_name(trial))
    write_gpt(img, [(ESP_TYPE, 'EFI', esp, esp_mb * MB), (LINUX_FS_TYPE, 'GemX-A', slot, part * MB),
                    (LINUX_FS_TYPE, 'GemX-B', slot, part * MB), (SWAP_TYPE, 'GemX-Swap', swap, PI_SWAP_MB * MB),
                    (LINUX_FS_TYPE, 'GemX-Data', data, PI_DATA_MB * MB)], total, mbr_fat=0)
    xz(img)
    print('mkdisk: %s: %d MB (a 4 GB card: %d MB), its .xz %d MB; slot %d MB, Data %d MB, key %s' % (
        os.path.basename(img), total // MB, PI_CARD // MB, os.path.getsize(img + '.xz') // MB,
        os.path.getsize(slot) // MB, PI_DATA_MB, 'the trial\'s' if trial else os.path.basename(key)))


def xz(path):
    """path.xz beside path (kept): xz on the host's PATH (every core, one stream in blocks), else Python's lzma"""
    exe = shutil.which('xz')
    if exe:
        with open(path + '.xz', 'wb') as f:
            if subprocess.run([exe, '-T0', '-6', '-c', path], stdout=f).returncode:
                die('xz %s failed' % path)
        return
    import lzma
    with open(path, 'rb') as src, lzma.open(path + '.xz', 'wb', preset=6, check=lzma.CHECK_CRC64) as dst:
        for b in iter(lambda: src.read(16 * MB), b''):
            dst.write(b)


def main(argv):
    if not argv or argv[0] not in ('boot0', 'disk0', 'base0', 'dev0', 'mac0', 'update', 'rpi') or (argv[0] == 'update' and len(argv) < 2):
        die('usage: mkdisk.py boot0|disk0|base0|dev0 [MACHINE] | mac0 [stick|qemu [CONSOLE]] | update OUT.UPD [MACHINE] | '
            'rpi [--key KEY.pem | --trial]')
    {'boot0': boot0, 'disk0': disk0, 'base0': base0, 'update': update, 'rpi': rpi,
     'dev0': lambda *a: base0(*a, name='dev0', developer=True),
     'mac0': mac0}[argv[0]](*argv[1:])


def mac0(target='stick', con=None):
    """a real PC's stick (mac0, mac1: the Mac mini), the console on its screen; for QEMU 'mac0 qemu' (mac1's
    dry run, the user's image) with the serial console, and 'mac0 qemu tty0' with the screen's (boot2: INIT's
    lines kept off the screen) -- out/mac0-qemu[-tty0]"""
    global CONSOLE
    if target not in ('stick', 'qemu'):
        die('mac0: stick or qemu, not ' + target)
    CONSOLE = con or ('tty0' if target == 'stick' else None)
    return base0(arch.MACHINE, name='mac0' if target == 'stick' else 'mac0-qemu' + ('-' + con if con else ''),
                 gem=True, data_mb=1024, swap_mb=512)


if __name__ == '__main__':
    main(sys.argv[1:])
