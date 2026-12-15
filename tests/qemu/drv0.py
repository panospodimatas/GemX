# drv0.py - gate drv0 (X16, D8): every driver Linux has for the architecture, and every firmware file
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\drv0.py [DISK]
#
# On the host: the architecture's kernel (kernel\pc.config, kernel\arm64.config; tools/kernel.py's
# every_driver) has thousands of modules, among them the drivers its machines need most; every one is
# signed, then zstd-compressed, and modules.alias and modules.dep name only modules that are there; the
# firmware folder holds every file linux-firmware's WHENCE lists (zstd-compressed) and its licences.
# arm64 also has every board's device tree (the Raspberry Pi 4's among them), in the slot too.
# In QEMU, base0's disk (tools\mkdisk.py base0) with an Intel 82551 card beside its virtio ones: INIT loads
# the modules by the devices' aliases (e100 among them) and is ready with no failed step; the slot has every
# module and the firmware folder, its links resolve; e100 brings its interface up only with its firmware
# (e100/d102e_ucode.bin, which that card requires): so the kernel found the file in /System/Drivers/Firmware,
# unpacked it, and IPE let it read it from the slot.  No kernel warnings.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import arch, base0  # noqa: E402

KOUT = os.path.join(os.path.dirname(base0.OUT), 'kernel', arch.MACHINE)  # (beside base0's folder: GEMX_CPU's and GEMX_MEM's own copies)
# drivers a PC is likely to need, each a module of its own: graphics, wired and wireless network, Bluetooth,
# sound, storage controllers, input, cameras, Thunderbolt, virtual machines' devices
WANTED_PC = ['i915', 'xe', 'amdgpu', 'radeon', 'nouveau', 'virtio_gpu', 'vmwgfx', 'e1000e', 'igb', 'igc', 'r8169', 'tg3',
          'bnx2x', 'atlantic', 'iwlwifi', 'iwlmvm', 'ath9k', 'ath10k_pci', 'ath11k_pci', 'ath12k', 'rtw88_8822ce',
          'rtw89_8852ce', 'mt7921e', 'brcmfmac', 'btusb', 'btintel', 'snd_sof_pci_intel_tgl', 'snd_usb_audio',
          'thunderbolt', 'uvcvideo', 'hid_multitouch', 'i2c_hid_acpi', 'xpad', 'mpt3sas', 'megaraid_sas',
          'e100', 'applesmc', 'thinkpad_acpi', 'asus_wmi', 'mlx5_core']
# arm64's: the boards' GPUs and displays (the Pi 4's, Rockchip's, Allwinner's, Qualcomm's, NXP's, Mali's),
# their Ethernet, Wi-Fi and Bluetooth, sound, cameras, PCIe cards, virtual machines' devices
WANTED_ARM64 = ['v3d', 'vc4', 'panfrost', 'panthor', 'lima', 'msm', 'rockchipdrm', 'sun4i_drm', 'imx_dcss',
                'virtio_gpu', 'nouveau', 'amdgpu', 'genet', 'stmmac', 'dwmac_rk', 'fec', 'r8169', 'igb',
                'mlx5_core', 'brcmfmac', 'ath11k_pci', 'mt7921e', 'iwlwifi', 'btusb', 'hci_uart',
                'snd_usb_audio', 'snd_soc_simple_card', 'uvcvideo', 'bcm2835_unicam', 'e100', 'xhci_pci_renesas']
# 32-bit ARM's: the Pi 1 to 3's -- VideoCore's display and 3D, its sound, camera and codec, SPI; the Wi-Fi and
# Bluetooth on the boards, USB's Wi-Fi sticks, cameras and sound; PCIe-less, so few cards (X27b)
WANTED_ARM32 = ['vc4', 'v3d', 'virtio_gpu', 'snd_bcm2835', 'bcm2835_v4l2', 'bcm2835_codec', 'spi_bcm2835', 'brcmfmac',
                'btusb', 'hci_uart', 'ath9k_htc', 'rt2800usb', 'mt7601u', 'rtl8xxxu', 'snd_usb_audio', 'uvcvideo',
                'snd_soc_hdmi_codec']
WANTED = WANTED_ARM64 if arch.ARCH == 'aarch64' else WANTED_ARM32 if arch.ARCH == 'arm' else WANTED_PC
TREES = os.path.join(KOUT, 'dtbs')
PI4 = 'broadcom/bcm2711-rpi-4-b.dtb'

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('drv0: %-58s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def host():
    from compression import zstd
    import firmware
    mods = os.path.join(KOUT, 'modules')
    names = {n[:-len('.ko.zst')] for n in os.listdir(mods) if n.endswith('.ko.zst')}
    check('thousands of modules, every driver (D8)', len(names) > 5000, '%d' % len(names))
    missing = [w for w in WANTED if w not in names]
    check("the drivers its machines need most among them", not missing, 'missing: ' + ' '.join(missing) if missing else '%d' % len(WANTED))
    bad = []
    for n in sorted(names):
        data = zstd.decompress(open(os.path.join(mods, n + '.ko.zst'), 'rb').read())
        if not (data[:4] == b'\x7fELF' and data.endswith(b'~Module signature appended~\n')):
            bad.append(n)
    check('every module signed, then zstd-compressed', not bad, ' '.join(bad[:5]))
    al = [l.split() for l in open(os.path.join(mods, 'modules.alias'), encoding='utf-8') if l.strip()]
    dep = [l.split(':') for l in open(os.path.join(mods, 'modules.dep'), encoding='utf-8') if l.strip()]
    stray = {a[2] for a in al if a[2] not in names} | {d for _, ds in dep for d in ds.split() if d not in names}
    check('modules.alias and modules.dep name only modules there', not stray and len(al) > 20000,
          '%d aliases; stray: %s' % (len(al), ' '.join(sorted(stray)[:5])))
    fw, links = firmware.build()
    files = []
    for root, dirs, fs in os.walk(fw):
        files += [os.path.relpath(os.path.join(root, f), fw).replace(os.sep, '/') for f in fs]
    zst = [f for f in files if f.endswith('.zst')]
    import tarfile
    with tarfile.open(firmware.tarball()) as t:
        top = t.getmembers()[0].name.split('/')[0]
        listed, _ = firmware.whence(t.extractfile(top + '/WHENCE').read().decode('utf-8', 'replace'))
    check('every file WHENCE lists, zstd-compressed', len(zst) == len(listed) and 'e100/d102e_ucode.bin.zst' in zst,
          '%d of %d, %d links' % (len(zst), len(listed), len(links)))
    lic = [f for f in files if f.startswith('LICENSES/')]
    check("WHENCE, LICENSE and the licences beside them", 'WHENCE' in files and 'LICENSE' in files and len(lic) > 10,
          '%d licence files' % len(lic))
    trees = 0
    if arch.ARCH == 'aarch64':
        for root, dirs, fs in os.walk(TREES):
            trees += len([f for f in fs if f.endswith('.dtb')])
        check("every board's device tree, the Pi 4's among them", trees > 1000 and os.path.exists(os.path.join(TREES, *PI4.split('/'))),
              '%d' % trees)
    return len(names), links, trees


def main(argv):
    nmods, links, trees = host()
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('drv0: no %s (py -I tools\\mkdisk.py base0)' % src)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    # Intel's 82551 (QEMU's i82551, revision 15): e100 needs e100/d102e_ucode.bin to bring it up
    m = base0.Machine(disk, 40, extra=['-device', 'i82551'])
    t = ''
    try:
        ready = m.wait_for(r'^GemX INIT: ready', 180)
        t = m.text()
        check('INIT ready, no failed step', ready and re.search(r'^GemX INIT: ready$', t, re.M), '%.1f s' % (time.time() - m.t0))
        mm = re.search(r'^GemX INIT: modules: (\d+) loaded for (\d+) devices$', t, re.M)
        check("INIT loaded the devices' modules by their aliases", mm and int(mm.group(1)) > 5 and
              re.search(r'^GemX INIT: module e100$', t, re.M), mm.group(0) if mm else '')
        check('SSH', base0.ssh_ready())
        r, out = base0.ssh('ls /System/Modules | grep -c "\\.ko\\.zst$"')
        check('the slot holds every module', r == 0 and out.strip() == str(nmods), out)
        name, target = links[len(links) // 2]
        r, out = base0.ssh("cd /System/Drivers/Firmware && ls e100/d102e_ucode.bin.zst && "
                           "test -f '%s' && readlink '%s' && ls | wc -l" % (name, name))
        check('the firmware folder, its links resolving', r == 0 and target in out, out[-200:])
        if trees:
            r, out = base0.ssh('find /System/Drivers/DeviceTrees -name "*.dtb" | wc -l; ls /System/Drivers/DeviceTrees/' + PI4)
            check('the slot holds every device tree', r == 0 and out.split()[0] == str(trees) and PI4 in out, out)
        # e100's interface: its PCI device bound, and up (IFF_UP) -- e100_open loaded the firmware first
        cmd = ('for d in /sys/bus/pci/drivers/e100/0000:*; do for n in $d/net/*; do '
               'echo "$(basename $n) $(cat $n/flags)"; done; done')
        up = ''
        for _ in range(30):
            r, up = base0.ssh(cmd)
            f = re.search(r'^(\S+) 0x([0-9a-f]+)$', up, re.M)
            if f and int(f.group(2), 16) & 1:
                break
            time.sleep(2)
        f = re.search(r'^(\S+) 0x([0-9a-f]+)$', up, re.M)
        if not (f and int(f.group(2), 16) & 1):     # (why not: the kernel's e100 lines, every interface)
            r, why = base0.ssh('for n in /sys/class/net/*; do echo "$n $(cat $n/flags) $(cat $n/operstate)"; done; '
                               'timeout 3 cat /dev/kmsg | grep -iE "e100|firmware|eth[0-9]" | tail -20')
            up += '\n' + why + '\n' + '\n'.join(l for l in m.text().splitlines()
                                                 if re.search(r'e100|FIRMWARE|eth[0-9]|network|dhcp|wired', l, re.I))
        check("e100's card up: its firmware loaded from the slot", f and int(f.group(2), 16) & 1, up)
        base0.ssh('/System/libexec/init poweroff', timeout=30)
        m.ended(60)
    finally:
        t = m.text()
        m.kill()
    check('no kernel warnings or oopses', not re.search(r'WARNING:|Oops|BUG:|Call Trace', t))
    print('drv0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        print('--- serial log tail ---')
        print('\n'.join(t.splitlines()[-40:]))
        sys.exit(1)
    print('drv0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
