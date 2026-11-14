# mkdisk.py - Gem-X's disk images, written on the Windows host (D5; X0w, X1)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkdisk.py boot0 [MACHINE]
#       X0w's test disk: the ESP (FAT16, tools/fat.py) with MACHINE's kernel (default qemu, built
#       by tools\kernel.py) as EFI\BOOT\BOOTX64.EFI, and slot A (EROFS, tools/erofs.py) holding
#       /sbin/init = tests/boot/boot0init.c, static-PIE with musl from the sysroot
#       (tools\sysroot.py); written to D:\claudelocal\gemx\out\boot0\disk.img.
#   py -I tools\mkdisk.py disk0 [MACHINE]
#       X1's test disk: GPT with EFI, Gem-X-A and Gem-X-B (ext4 with case folding, read-only,
#       dm-verity, the D26 tree, /System/bin/init = tests/boot/disk0init.c), Gem-X-Swap and
#       Gem-X-Data (ext4 with case folding and a journal); the kernel gets slot A's verity table in
#       its built-in command line (dm-mod.create=).  ext4 images come from mke2fs.exe
#       (tools\hostw.py) with patches/e2fsprogs-win's case folding and spec lines.
import hashlib, os, shutil, struct, subprocess, sys, uuid, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import erofs, fat, hostw, kernel, sysroot  # noqa: E402

GEMX = hostw.GEMX
OUT = os.path.join(GEMX, 'out')
SECTOR = 512
MB = 1024 * 1024
ESP_TYPE = 'C12A7328-F81F-11D2-BA4B-00A0C93EC93B'
LINUX_FS_TYPE = '0FC63DAF-8483-4772-8E79-3D69D8477DE4'

# every Gem-X program gets these (plan section 9); _FORTIFY_SOURCE comes with fortify-headers (X2)
HARDEN = ['-O2', '-Wall', '-Werror', '-fstack-protector-strong', '-fstack-clash-protection',
          '-ftrivial-auto-var-init=zero']


def die(msg):
    sys.exit('mkdisk: ' + msg)


def static_pie(src, out):
    """A static-PIE musl program from one C file, linked by hand: no compiler-rt yet (X0w)."""
    lib = os.path.join(sysroot.SYSROOT, 'usr', 'lib')
    cc = os.path.join(hostw.LLVMW, 'clang.exe')
    base = ['--target=' + sysroot.TARGET, '--sysroot=' + sysroot.SYSROOT]
    obj = out + '.o'
    r = subprocess.run([cc] + base + HARDEN + ['-fPIE', '-c', src, '-o', obj])
    if r.returncode:
        die('compiling %s failed' % src)
    r = subprocess.run([cc] + base + ['-fuse-ld=lld', '-static-pie', '-nostdlib', '-Wl,-z,relro,-z,now', '-Wl,--no-dynamic-linker',
                                      os.path.join(lib, 'rcrt1.o'), os.path.join(lib, 'crti.o'), obj,
                                      os.path.join(lib, 'libc.a'), os.path.join(lib, 'crtn.o'), '-o', out])
    if r.returncode:
        die('linking %s failed' % out)


def write_gpt(disk, parts, total_size):
    """parts: (type GUID, name, image file); each starts on a 1 MiB boundary (from GemBSD)"""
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
        mbr[446:462] = struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF, 1,
                                   min(total_sectors - 1, 0xFFFFFFFF))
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


def boot0(machine='qemu'):
    # the disks share one kernel build; boot0 needs X0w's command line built in
    kernel.build(machine, kernel.DEFAULT_CMDLINE)
    kimg = os.path.join(OUT, 'kernel', machine, 'bzImage')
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
    erofs.make(slot, root, 'Gem-X-A')
    esp = os.path.join(work, 'esp.img')
    fat.make(esp, 64, 'EFI', {'EFI/BOOT/BOOTX64.EFI': kimg})
    os.makedirs(os.path.join(OUT, 'boot0'), exist_ok=True)
    disk = os.path.join(OUT, 'boot0', 'disk.img')
    # the slot's partition is 64 MiB, room for X1's verity tree
    write_gpt(disk, [(ESP_TYPE, 'EFI', esp, 64 * MB), (LINUX_FS_TYPE, 'Gem-X-A', slot, 64 * MB)],
              (1 + 64 + 64 + 1) * MB)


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
    if spec:
        env['E2FS_SPEC'] = spec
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


def d26_tree(stage, init):
    """The slot's tree (D26) with INIT as /System/bin/init; returns the spec lines."""
    kernel.case_sensitive(stage)            # exact folders may hold names differing in case
    for d in ('Applications', 'Media', 'home', 'dev', 'proc', 'sys', 'run', 'tmp', 'var',
              'System/Settings', 'System/Fonts', 'System/bin', 'System/lib', 'System/libexec', 'System/share',
              'System/include/linux', 'System/Drivers/Firmware', 'System/Modules',
              'System/GEM/Applications', 'System/GEM/bin', 'System/GEM/lib', 'System/GEM/libexec', 'System/GEM/share'):
        os.makedirs(os.path.join(stage, *d.split('/')), exist_ok=True)
    shutil.copyfile(init, os.path.join(stage, 'System', 'bin', 'init'))
    open(os.path.join(stage, 'System', 'Settings', 'hostname'), 'w', newline='\n').write('gemx\n')
    return ['l /bin System/bin', 'l /usr System', 'l /etc System/Settings',
            'm /System/bin/init 0755 0 0', 'm /tmp 1777 0 0',
            'r /lost+found']                # the read-only slot needs none (Data keeps its own)


def disk0(machine='qemu'):
    """X1's test disk: GPT EFI, Gem-X-A and Gem-X-B (ext4 + case folding, dm-verity), Gem-X-Swap,
    Gem-X-Data (ext4 + case folding, journal); the kernel's built-in command line sets up the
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
    nb = os.path.join(stage, 'System', 'GEM', 'Applications', 'Notepad.gbx')
    os.makedirs(nb)
    open(os.path.join(nb, 'Notepad.prg'), 'wb').close()
    specf = os.path.join(work, 'slot.spec')
    open(specf, 'w', newline='\n').write('\n'.join(spec) + '\n')
    slot = mke2fs(os.path.join(work, 'slot.ext4'), stage, 32, 'Gem-X-A',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:disk0:slot')), exact=['/System/include'], spec=specf)
    v = verity.make(slot, salt=hashlib.sha256(b'gemx:disk0:Gem-X-A').digest())
    print('mkdisk: slot %d blocks, root hash %s' % (v['data_blocks'], v['root']))
    # data: what INIT keeps writable (D26)
    dstage = os.path.join(work, 'data')
    for d in ('home', 'Applications', 'Settings', '.overlay/Applications', '.overlay/Settings', 'db', 'log', 'tmp',
              'root'):
        os.makedirs(os.path.join(dstage, *d.split('/')))
    dspec = os.path.join(work, 'data.spec')
    open(dspec, 'w', newline='\n').write('m /tmp 1777 0 0\nm /root 0700 0 0\n')
    data = mke2fs(os.path.join(work, 'data.ext4'), dstage, 64, 'Gem-X-Data',
                  str(uuid.uuid5(uuid.NAMESPACE_URL, 'gemx:disk0:data')), journal=True, spec=dspec)
    swap = os.path.join(work, 'swap.img')
    with open(swap, 'wb') as f:
        f.truncate(16 * MB)
    # the kernel with slot A's verity table built in
    cmdline = ('dm-mod.create="%s" dm-mod.waitfor=PARTLABEL=Gem-X-A root=/dev/dm-0 rootfstype=ext4 ro rootwait '
               'console=ttyS0,115200 init=/System/bin/init' % verity.table('gemx-a', 'PARTLABEL=Gem-X-A', v))
    kernel.build(machine, cmdline)
    bz = os.path.join(OUT, 'kernel', machine, 'bzImage')
    esp = os.path.join(work, 'esp.img')
    fat.make(esp, 64, 'EFI', {'EFI/BOOT/BOOTX64.EFI': bz, 'EFI/GEMX/A.EFI': bz, 'EFI/GEMX/B.EFI': bz})
    os.makedirs(os.path.join(OUT, 'disk0'), exist_ok=True)
    write_gpt(os.path.join(OUT, 'disk0', 'disk.img'),
              [(ESP_TYPE, 'EFI', esp, 64 * MB), (LINUX_FS_TYPE, 'Gem-X-A', slot, 48 * MB),
               (LINUX_FS_TYPE, 'Gem-X-B', slot, 48 * MB), (SWAP_TYPE, 'Gem-X-Swap', swap, 16 * MB),
               (LINUX_FS_TYPE, 'Gem-X-Data', data, 64 * MB)], (1 + 64 + 48 + 48 + 16 + 64 + 1) * MB)


def main(argv):
    if not argv or argv[0] not in ('boot0', 'disk0'):
        die('usage: mkdisk.py boot0|disk0 [MACHINE]')
    {'boot0': boot0, 'disk0': disk0}[argv[0]](*argv[1:])


if __name__ == '__main__':
    main(sys.argv[1:])
