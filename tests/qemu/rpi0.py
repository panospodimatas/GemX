# rpi0.py - gate rpi0 (X28b): GemX for the Raspberry Pi 1, 2 and 3, the release image, as a person gets it
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\rpi0.py [IMAGE]          (GEMX_ARCH=arm)
#
# The image tools\mkdisk.py rpi --trial makes (out-arm\rpi\gemx-VERSION-rpi-trial.img and .img.xz: the release's
# image with a key of the gates' own -- never published):
#   on the host  its .xz unpacks to the image; it fits a 4 GB card; the Pis' hybrid MBR (the FAT for their firmware,
#                then GPT's) and the five partitions, Data the last; the boot partition holds the firmware, config.txt,
#                both slots' kernels and the three boards' device trees; slot A trusts the image's key (GEMX.PEM: the
#                trial key's, not the gates'), holds the firmware a Pi loads and not the rest (brcm's Wi-Fi, not
#                amdgpu's); Data has no one on it, no gate settings (first-person, GEM.OFF, LOGIN.INF), SSH off;
#   started      written to an 8 GB "card" (the image, then empty space) and started with a display under QEMU (32-bit
#                ARM's virt, slot A's kernel from the boot partition): INIT ready with no failed step, SSH off and
#                its port shut, GEM by sessiond; then wel0's steps 2 to 4 (tests\qemu\wel0.py welcome): the Welcome form found,
#                filled (ann, Greek), Data grown to the card's end, the login form after; on the host again, the GPT
#                with Data at the card's end and the hybrid MBR's FAT entry as it was.
import hashlib, lzma, os, re, shutil, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, fat, mkdisk, mkupdate, wel0  # noqa: E402

GATE = 'rpi0'
OUT = os.path.join(os.path.dirname(base0.OUT), GATE)
CARD = 8192 * mkdisk.MB
MB = mkdisk.MB
wel0.GATE = GATE
check = wel0.check


def table(path):
    """the GPT's partitions: {name: (first LBA, last LBA)}, and the MBR's two entries (type, first, count)"""
    with open(path, 'rb') as f:
        mbr = f.read(512)
        h = f.read(92)
        lba, count, size = struct.unpack_from('<QII', h, 72)
        f.seek(lba * 512)
        raw = f.read(count * size)
    parts = {}
    for k in range(count):
        e = raw[k * size:(k + 1) * size]
        if e[:16] != bytes(16):
            parts[e[56:128].decode('utf-16-le').rstrip('\0')] = struct.unpack_from('<QQ', e, 32)
    mbrs = [(mbr[446 + 16 * i + 4], *struct.unpack_from('<II', mbr, 446 + 16 * i + 8)) for i in range(2)]
    return parts, mbrs, mbr[510:512] == b'\x55\xaa'


def on_part(img, parts, name, path):
    """a file of a partition's ext4 (its text, without ext4cat's ==== line), or a folder's names (a line, '.' and
    '..' left out), read here (tools/ext4cat.py); '' if none"""
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'ext4cat.py'), img,
                        str(parts[name][0] * 512 // MB), path], capture_output=True)
    text = r.stdout.decode('utf-8', 'replace').replace('\r', '') if r.returncode == 0 else ''
    if text.startswith('==== '):
        return text.split('\n', 1)[1] if '\n' in text else ''
    head, sep, names = text.partition('/: ')
    if sep and '\n' not in head:
        return ' '.join(n for n in names.split() if n not in ('.', '..'))
    return ''


def main(argv):
    img = argv[0] if argv else os.path.join(mkdisk.OUT, 'rpi', mkdisk.pi_name(True))
    if not os.path.exists(img):
        sys.exit('rpi0: no %s (GEMX_ARCH=arm py -I tools\\mkdisk.py rpi --trial)' % img)
    os.makedirs(OUT, exist_ok=True)

    # ---- the image, on the host ----
    h1, h2 = hashlib.sha256(), hashlib.sha256()
    with open(img, 'rb') as f:
        for b in iter(lambda: f.read(16 * MB), b''):
            h1.update(b)
    with lzma.open(img + '.xz', 'rb') as f:
        for b in iter(lambda: f.read(16 * MB), b''):
            h2.update(b)
    size = os.path.getsize(img)
    check('its .xz unpacks to the image (%d MB from %d MB)' % (size // MB, os.path.getsize(img + '.xz') // MB),
          h1.digest() == h2.digest())
    check('it fits a 4 GB card (%d MB of %d MB)' % (size // MB, mkdisk.PI_CARD // MB), size <= mkdisk.PI_CARD)
    parts, mbrs, sig = table(img)
    names = sorted(parts, key=lambda n: parts[n][0])
    check('the partitions: EFI, GemX-A, GemX-B, GemX-Swap, GemX-Data (the last) (%s)' % ', '.join(names),
          names == ['EFI', 'GemX-A', 'GemX-B', 'GemX-Swap', 'GemX-Data'])
    check('the hybrid MBR: the FAT (0Eh) at the boot partition, then GPT\'s (EEh) (%s)' % mbrs,
          sig and mbrs[0] == (0x0E, parts['EFI'][0], parts['EFI'][1] - parts['EFI'][0] + 1) and mbrs[1][0] == 0xEE)
    esp = os.path.join(OUT, 'esp.img')
    with open(img, 'rb') as f, open(esp, 'wb') as o:
        f.seek(parts['EFI'][0] * 512)
        o.write(f.read((parts['EFI'][1] - parts['EFI'][0] + 1) * 512))
    want = ['BOOTCODE.BIN', 'START.ELF', 'FIXUP.DAT', 'CONFIG.TXT', 'KERNELA.IMG', 'KERNELB.IMG', 'BOOT.IMG']
    found = []
    for n in want:
        r = subprocess.run([sys.executable, '-I', '-c', 'import sys; sys.path.insert(0, sys.argv[1]); import fat; '
                            'print(fat.extent(sys.argv[2], sys.argv[3]))', os.path.join(REPO, 'tools'), esp, n],
                           capture_output=True, text=True)
        if r.returncode == 0:
            found.append(n)
    # the boards' device trees: long names (fat.extent reads 8.3 ones) -- each tree's bytes in the partition
    trees = ['bcm2835-rpi-b-plus.dtb', 'bcm2835-rpi-a-plus.dtb', 'bcm2836-rpi-2-b.dtb', 'bcm2837-rpi-3-b.dtb',
             'bcm2837-rpi-3-b-plus.dtb', 'bcm2837-rpi-3-a-plus.dtb']
    whole = open(esp, 'rb').read()
    dtbs = os.path.join(mkdisk.OUT, 'kernel', mkdisk.arch.MACHINE, 'dtbs')
    found += [d for d in trees if open(os.path.join(dtbs, d), 'rb').read() in whole]
    check('the boot partition: the firmware, config.txt, both kernels, the six boards\' device trees',
          found == want + trees, ', '.join(sorted(set(want + trees) - set(found))))
    pem = on_part(img, parts, 'GemX-A', 'System/GEM/share/keys/GEMX.PEM').strip()
    check('slot A trusts the image\'s key (GEMX.PEM the trial key\'s, not the gates\')',
          pem and pem == mkupdate.public_pem(mkdisk.TRIAL_KEY).strip() and
          pem != mkupdate.public_pem(mkupdate.SYSTEM_KEY).strip(), pem[:80])
    brcm = on_part(img, parts, 'GemX-A', 'System/Drivers/Firmware/brcm')
    top = on_part(img, parts, 'GemX-A', 'System/Drivers/Firmware')
    check('slot A: the firmware a Pi loads (brcm\'s Wi-Fi), not the rest (no amdgpu, i915, nvidia)',
          'brcmfmac43430-sdio.bin' in brcm and 'WHENCE' in top and
          not re.search(r'^(amdgpu|i915|nvidia)\b', top, re.M | re.I), top[-300:])
    db = on_part(img, parts, 'GemX-Data', 'db/gem')
    net = on_part(img, parts, 'GemX-Data', 'Settings/network.inf')
    home = on_part(img, parts, 'GemX-Data', 'home')
    check('Data: no one on it, no gate settings (first-person, GEM.OFF, LOGIN.INF), SSH off',
          not re.search(r'first-person|GEM\.OFF|LOGIN\.INF', db, re.I) and re.search(r'^ssh = off$', net, re.M) and
          not home.strip(), db + ' | ' + net + ' | ' + home)

    # ---- started: an 8 GB card ----
    card = os.path.join(base0.OUT, 'card.img')
    shutil.copyfile(img, card)
    with open(card, 'r+b') as f:
        f.truncate(CARD)
    kernel = os.path.join(OUT, 'KERNELA.IMG')
    at, n = fat.extent(esp, 'KERNELA.IMG')
    with open(esp, 'rb') as f, open(kernel, 'wb') as o:
        f.seek(at)
        o.write(f.read(n))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(card, 81, gem=True, kernel=kernel)
    try:
        ready = m.wait_for(r'^GemX INIT: ready$', 240)
        t = m.text()
        init = '\n'.join(re.findall(r'^GemX INIT: .*$', t, re.M))
        check('INIT ready, no failed step', ready and 'FAILED' not in init, init[-500:])
        check('SSH off, GEM on (dhcpcd; SSH off; GEM by sessiond)',
              re.search(r'^GemX INIT: dhcpcd; SSH off; GEM by sessiond$', t, re.M),
              init[-300:])
        check('SSH\'s port shut', not base0.ssh_ready(5))
    finally:
        m.kill()
    wel0.welcome(card, kernel, n=82, out=OUT)
    parts2, mbrs2, _ = table(card)
    last = CARD // 512 - 34                 # (the backup's entries and header after it)
    check('after: Data at the card\'s end (its last LBA %d, the card\'s last usable %d), the others where they were'
          % (parts2.get('GemX-Data', (0, 0))[1], last),
          last - 2048 < parts2.get('GemX-Data', (0, 0))[1] <= last and
          all(parts2[k] == parts[k] for k in parts if k != 'GemX-Data'))
    check('after: the hybrid MBR\'s FAT entry as it was', mbrs2[0] == mbrs[0], '%s %s' % (mbrs, mbrs2))
    ok = wel0.checks and all(wel0.checks)
    print('rpi0: %s (%d of %d checks)' % ('PASSED' if ok else 'FAILED', sum(wel0.checks), len(wel0.checks)))
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main(sys.argv[1:])
