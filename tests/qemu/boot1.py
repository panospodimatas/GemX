# boot1.py - the boot screen (init/bootscreen.c, tools/bootimage.py): from the firmware's picture to the
# Desktop with GemX's in between -- no kernel text, no blank screen
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\boot1.py [DISK]          (base0's disk: tools\mkdisk.py base0)
#
# base0's machine with a display (virtio-gpu, QMP); the screen dumped every half second from power-on
# (boot1\seqN-*.png: the frames where the picture changed).
#   Both boots: the picture already up before INIT starts -- drawn by GemX's boot program on the ESP
#   (boot/gemxboot.c, in front of the kernel: the removable path's at boot 1, Boot0A00's at boot 2) and
#   kept through the kernel's start (x86_64: virtio-vga, the firmware's framebuffer kept; arm64's virt
#   turns virtio-gpu off at ExitBootServices: the picture again with bootscreen on virtio-gpu's card).
#   Boot 1, GEM off (base0's GEM.OFF):
#     - bootscreen at INIT's start on the firmware's framebuffer (simpledrm), again on virtio-gpu's card
#       when its module took the display over; ended by INIT before "ready";
#     - from GemX's picture's first frame to "ready": no frame of anything else (no text, no blank gap);
#     - over SSH (the display the gate person's with GEM off): bootscreen again, the screen compared with
#       boot.img fitted to the mode as bootscreen fits it (aspect kept, nearest pixels, centred on black).
#   Boot 2, GEM on ("init gem on"; base0's LOGIN.INF logs the gate person in):
#     - the picture until the person's GEM.PRG takes the display; bootscreen ended by itself; the Desktop.
import os, re, shutil, struct, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, bootimage  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'boot1')
# the PC's display as real firmware leaves it: virtio-vga, which the firmware drives as a VGA card, its
# framebuffer kept past ExitBootServices (simpledrm's until virtio-gpu's module takes over).  The firmware's
# virtio-gpu-pci driver resets the device there instead ("Display output is not active" until the module).
GPU = 'virtio-vga' if base0.ARCH == 'x86_64' else 'virtio-gpu-pci'
# virt (arm64) has no VGA card: its firmware's virtio-gpu turns the display off at ExitBootServices, the
# boot program's picture up for under a second and no framebuffer for the kernel; bootscreen's picture
# comes with virtio-gpu's module.  (The Pi 4's firmware keeps its framebuffer, as a PC's does.)
FIRMWARE_FB = base0.ARCH == 'x86_64'
BOOTSCREEN = '/System/libexec/bootscreen'

checks = []


def check(name, ok, detail=''):
    checks.append(bool(ok))
    print('boot1: %-64s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def expected():
    """a function: the colour bootscreen puts at (x, y) on a W x H mode"""
    img = bootimage.make()
    iw, ih = struct.unpack('<II', img[8:16])
    px = zlib.decompress(img[16:])

    def at(x, y, w, h):
        dw, dh = w, ih * w // iw
        if dh > h:
            dh, dw = h, iw * h // ih
        ox, oy = (w - dw) // 2, (h - dh) // 2
        if not (ox <= x < ox + dw and oy <= y < oy + dh):
            return (0, 0, 0)
        sx, sy = (x - ox) * iw // dw, (y - oy) * ih // dh
        b, g, r, _ = px[(sy * iw + sx) * 4:(sy * iw + sx) * 4 + 4]
        return (r, g, b)
    return at


def likeness(at, w, h, px):
    """how much of the screen is the picture fitted to it: 0.0 .. 1.0"""
    pts = [(x, y) for y in range(8, h, max(1, h // 24)) for x in range(8, w, max(1, w // 32))]
    return sum(1 for x, y in pts if all(abs(a - b) <= 24 for a, b in zip(px(x, y), at(x, y, w, h)))) / len(pts)


def blank(w, h, px):
    return all(max(px(x, y)) < 16 for y in range(0, h, max(1, h // 12)) for x in range(0, w, max(1, w // 16)))


def sequence(m, tag, until, at, secs):
    """the screen every half second until UNTIL (a function of the serial text) or SECS: [(t, kind, init)],
    kind 'picture', 'blank' or 'other', init: INIT had started; each change of kind kept as tag-N-kind.png"""
    frames, last, t_end = [], None, time.time() + secs * base0.SLOW
    tmp = os.path.join(OUT, 'frame.ppm')
    while time.time() < t_end and m.p.poll() is None:
        t = time.time() - m.t0
        try:
            w, h, px = m.screendump(tmp)
        except Exception:                   # (QMP not up yet, or no frame)
            time.sleep(0.5)
            continue
        kind = 'picture' if likeness(at, w, h, px) >= 0.9 else 'blank' if blank(w, h, px) else 'other'
        frames.append((t, kind, 'INIT: start' in m.text()))
        if kind != last:
            dst = os.path.join(OUT, '%s-%02d-%.1fs-%s%s.png' % (tag, len(frames), t, kind,
                                                                '' if frames[-1][2] else '-before-INIT'))
            base0.png_from_ppm(tmp, dst)
            last = kind
        if until(m.text()):
            break
        time.sleep(0.5)
    return frames


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('boot1: no %s (py -I tools\\mkdisk.py base0)' % src)
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    at = expected()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    ssh = base0.ssh

    # ---- boot 1: GEM off ----
    m = base0.Machine(disk, 21, gem=True, gpu=GPU)
    try:
        frames = sequence(m, 'seq1', lambda t: re.search(r'INIT: ready', t), at, 150)
        t = m.text()
        check('boot 1: INIT ready', re.search(r'INIT: ready', t), '%.1f s' % (time.time() - m.t0))
        shown = re.findall(r'^bootscreen: (/dev/dri/card\d+) (\d+)x(\d+)$', t, re.M)
        check('bootscreen at the start, then on the GPU\'s card (virtio-gpu)', len(shown) >= 2 and shown[0][0] != shown[-1][0]
              or len(shown) == 1, ', '.join('%s %sx%s' % s for s in shown) or 'none')
        st, rd = t.find('INIT: start'), t.find('INIT: ready')
        first = t.find('bootscreen: /dev/dri/')
        gpu = t.find('INIT: module virtio_gpu')
        if FIRMWARE_FB:
            check("bootscreen up on the firmware's framebuffer before the GPU's module (started before the modules)",
                  0 <= st < t.find('INIT: module ') and st < first < (gpu if gpu >= 0 else len(t)),
                  'start %d, first card %d, virtio_gpu %d' % (st, first, gpu))
        else:
            check("bootscreen started before the modules, up on the GPU's card once its module was in (no "
                  "firmware framebuffer on virt)", 0 <= st < t.find('INIT: module ') < first and 0 <= gpu < first,
                  'start %d, first card %d, virtio_gpu %d' % (st, first, gpu))
        check('no bootscreen failure on the console', not re.search(r'^bootscreen: (no |.*refused)', t, re.M))
        note = re.search(r'^bootscreen: the boot program: picture (\d+)x(\d+), kernel (\S+)\s*$', t, re.M)
        check('boot 1: the boot program drew the picture, then started the removable path\'s kernel (GemXBoot)',
              note and note.group(3).upper() == r'\EFI\BOOT\KERNEL.EFI', note.group(0) if note else 'no word')
        early1 = any(k == 'picture' and not i for _, k, i in frames)
        seen = ' '.join('%.1f:%s%s' % (a, k, '' if i else '*') for a, k, i in frames[:30])
        if FIRMWARE_FB:
            check('boot 1: the picture before INIT (the boot program on the removable path)', early1, seen)
        kinds = [k for _, k, _i in frames]
        # the first frame of the picture (virt: bootscreen's, the boot program's gone at ExitBootServices)
        pic = next((n for n, (_a, k, i) in enumerate(frames) if k == 'picture' and (FIRMWARE_FB or i)), -1)
        check('GemX\'s picture on the screen during start-up', pic >= 0, ' '.join('%.1f:%s' % f[:2] for f in frames[:40]))
        after = kinds[pic:] if pic >= 0 else []
        gaps = [k for k in after if k != 'picture']
        check('from the picture to "ready": nothing else on the screen (%d frames)' % len(after), pic >= 0 and len(gaps) <= 1,
              'not the picture: %d frames' % len(gaps))
        check('SSH', base0.ssh_ready())
        r, o = ssh('ls -l %s /System/share/boot/boot.img' % BOOTSCREEN)
        check('bootscreen and boot.img in the slot', r == 0 and 'boot.img' in o, o)

        # bootscreen again, the gate person's: the screen compared point by point
        ssh('(%s > /tmp/bs.out 2>&1 &) ; sleep 1' % BOOTSCREEN)
        time.sleep(2.0 * base0.SLOW)
        w, h, px = m.screendump(os.path.join(OUT, 'screen.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'screen.ppm'), os.path.join(OUT, 'bootscreen.png'))
        lk = likeness(at, w, h, px)
        check('the screen is boot.img fitted to %dx%d (%.1f%% of the points)' % (w, h, 100 * lk), lk >= 0.97)
        ssh('for p in /proc/[0-9]*; do grep -qs bootscreen $p/comm && kill ${p#/proc/}; done')
        r, o = ssh('/System/libexec/init gem on')
        check('GEM on for the next start (init gem on)', r == 0, o)
        ssh('poweroff')
        check('boot 1: off', m.ended(60))
    finally:
        m.kill()

    # ---- boot 2: GEM on, the gate person logged in by LOGIN.INF ----
    m = base0.Machine(disk, 22, gem=True, gpu=GPU)
    try:
        frames = sequence(m, 'seq2', lambda t: False, at, 40)          # the first 40 s, then GEM.PRG's
        check('boot 2: INIT ready', m.wait_for(r'INIT: ready', 120), '')
        up = base0.ssh_ready()
        log = ''
        for _ in range(60 * base0.SLOW):
            log = ssh('cat /var/log/gem.log 2>/dev/null')[1]
            if 'GEM: display' in log:
                break
            time.sleep(1)
        check("boot 2: the person's GEM.PRG took the display", up and 'GEM: display' in log, log[-200:])
        gone = False
        for _ in range(15 * base0.SLOW):
            r, o = ssh('for p in /proc/[0-9]*; do grep -qs bootscreen $p/comm && echo ${p#/proc/}; done')
            if not o.strip():
                gone = True
                break
            time.sleep(1)
        check('boot 2: bootscreen ended by itself once GEM.PRG was on the screen', gone)
        frames += sequence(m, 'seq2', lambda t: True, at, 1)
        time.sleep(3.0 * base0.SLOW)
        w, h, px = m.screendump(os.path.join(OUT, 'desktop.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'desktop.ppm'), os.path.join(OUT, 'seq2-desktop.png'))
        kinds = [k for _, k, _i in frames]
        note = re.search(r'^bootscreen: the boot program: picture (\d+)x(\d+), kernel (\S+)\s*$', m.text(), re.M)
        check('boot 2: the boot program drew the picture, then started its slot\'s kernel (Boot0A00, GemXBoot)',
              note and re.fullmatch(r'\\EFI\\GEMX\\KERNEL[AB]\.EFI', note.group(3).upper()),
              note.group(0) if note else 'no word')
        if FIRMWARE_FB:                         # (virt: up for under a second, seldom in a half-second frame)
            check('boot 2: the picture on the screen before INIT', any(k == 'picture' and not i for _, k, i in frames))
        last = len(kinds) - 1 - kinds[::-1].index('picture') if 'picture' in kinds else -1
        check('boot 2: the picture, then the Desktop (no blank in between)',
              last >= 0 and 'blank' not in kinds[last:] and likeness(at, w, h, px) < 0.5 and not blank(w, h, px),
              ' '.join(kinds[:60]))
    finally:
        m.kill()
    print('boot1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('boot1: PASSED (the frames in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
