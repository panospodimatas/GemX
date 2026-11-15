# gem0e.py - gate gem0e (X5e): gemlib, D17's messages, the XBIOS screen shim, GEMVDI and a VDI
# driver (GemBSD's N6e gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0e.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; over
# SSH, as the first person, under GEM.PRG /X:
#   - GEMLIBT, a gemlib program (<gem.h>, -lgem): its own checks, a window whose closer this
#     clicks (QMP);
#   - AVRECV, AVSEND (native) and AVST (ST mode): VA_START, AV_STARTPROG, BUBBLEGEM_SHOW with
#     private pointers arrive in global memory, both ways of reading a pointer; BUBBLEGEM_ACK
#     brings the sender's own back;
#   - XBIOS: Physbase, Logbase, Vsetscreen's SCREENINFO GEM's screen (libtos's screen.c); a
#     block written straight into it shown on the display (screendump);
#   - METAT: device 31 through libmeta.so writes a GEM metafile -- with the VDI's built-in
#     table, and under GEMVDI.PRG (ASSIGN.SYS).
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0e')
T = '/home/gate/gemt'
GEM = '/System/GEM/libexec/GEM.PRG'
GEMVDI = '/System/GEM/libexec/GEMVDI.PRG'
ST = {'avst': 3}                    # built in ST mode (D17's message test): below 2 GB, Malloc global

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0e: %-66s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def start(cmd, out):
    """in the background: "cd /tmp;" not "cd /tmp &&" (a && (b) & backgrounds the whole list, a shell
    that keeps SSH's pipes open until b ends)"""
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def wait_for(out, pattern, secs=90):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def build():
    gout = gemx.gem()
    d = os.path.join(REPO, 'tests', 'gem')
    link = ['-L' + gout, '-Wl,-rpath-link,' + gout]
    progs = {}
    progs['gemlibt'] = gemx.program([os.path.join(d, 'gemlibt.c')], os.path.join(OUT, 'gemlibt'), link + ['-lgem', '-laes', '-lvdi', '-ltos'],
                                    flags=['-I' + os.path.join(gemx.GEM, 'lib', 'gemlib')] + gemx.gem_flags())
    for n in ('avrecv', 'avsend', 'avst', 'xbios', 'metat'):
        progs[n] = gemx.program([os.path.join(d, n + '.c')], os.path.join(OUT, n), link + ['-laes', '-lvdi', '-ltos', '-lm'],
                                st=ST.get(n, 0), flags=gemx.gem_flags())
    return progs


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0e: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    progs = build()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 10, gem=True)
    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/gemt')
        check('the programs copied to ~/gemt', all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)

        # gemlib: its checks, then its window's closer clicked
        start('%s /X %s/gemlibt' % (GEM, T), '/tmp/gemlib.out')
        text = wait_for('/tmp/gemlib.out', r'^GEMTEST 5 |^GEM: ended')
        time.sleep(2)
        mw = re.search(r'GEMTEST: window at (\d+),(\d+)', text)
        if mw:
            m.pointer(int(mw.group(1)) + 9, int(mw.group(2)) + 9)    # the closer
            time.sleep(0.5)
            m.screendump(os.path.join(OUT, 'gemlib.ppm'))
            base0.png_from_ppm(os.path.join(OUT, 'gemlib.ppm'), os.path.join(OUT, 'gemlib.png'))
            m.pointer(int(mw.group(1)) + 9, int(mw.group(2)) + 9, click='left')
        text = wait_for('/tmp/gemlib.out', r'^GEM: ended')
        for l in text.split('\n'):
            if l.startswith('GEMTEST') and ' ok:' not in l:
                print('  ' + l.rstrip())
        oks = len(re.findall(r'^GEMTEST \d+ ok', text, re.M))
        check("gemlib (-lgem): GEMLIBT's %d checks, its window closed by its closer" % oks,
              'GEMTEST done, 0' in text and re.search(r'^GEM: ended$', text, re.M) and oks >= 5, text[-500:])

        # D17: messages with pointers
        start('%s /X %s/avrecv %s/avsend %s/avst' % (GEM, T, T, T), '/tmp/av.out')
        text = wait_for('/tmp/av.out', r'^GEM: ended')
        for l in text.split('\n'):
            if l.startswith(('AVRECV', 'AVST', 'AVSEND')) and ' ok' not in l:
                print('  ' + l.rstrip())
        check('D17: pointers in messages made good -- native and ST-mode senders, the echo',
              'AVRECV: 0 failed' in text and 'AVST: 0 failed' in text and re.search(r'^GEM: ended$', text, re.M) and
              text.count('AVRECV ok') >= 5, text[-600:])

        # the XBIOS screen shim; a direct write shown
        start('%s /X %s/xbios' % (GEM, T), '/tmp/xbios.out')
        text = wait_for('/tmp/xbios.out', r'^XBIOS: drawn|^GEM: ended')
        time.sleep(1.0)
        w, h, px = m.screendump(os.path.join(OUT, 'xbios.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'xbios.ppm'), os.path.join(OUT, 'xbios.png'))
        red = px(650, 525)
        base0.ssh(': > /tmp/xbios.done', timeout=30)
        text = wait_for('/tmp/xbios.out', r'^GEM: ended')
        for l in text.split('\n'):
            if l.startswith('XBIOS') and ' ok:' not in l:
                print('  ' + l.rstrip())
        check("XBIOS: Physbase, Logbase, SCREENINFO GEM's screen",
              'XBIOS: 0 failed' in text and re.search(r'^GEM: ended$', text, re.M), text[-400:])
        check("a block written straight into Physbase's memory shown on the display",
              red[0] > 200 and red[1] < 60 and red[2] < 60, str(red))

        # a VDI driver: the built-in table, then GEMVDI's ASSIGN.SYS
        start('%s /X %s/metat' % (GEM, T), '/tmp/meta1.out')
        text = wait_for('/tmp/meta1.out', r'^GEM: ended')
        check("device 31 through libmeta.so (the VDI's own table)",
              'META ok' in text and re.search(r'^GEM: ended$', text, re.M), text[-300:])
        start('%s /X %s/metat' % (GEMVDI, T), '/tmp/meta2.out')
        text = wait_for('/tmp/meta2.out', r'^GEMVDI: GEM.PRG ended')
        check('GEMVDI.PRG: ASSIGN.SYS read, GEM.PRG started, the driver its',
              'GEMVDI: 3 drivers' in text and 'META ok' in text and 'GEMVDI: GEM.PRG ended (0)' in text, text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0e: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0e: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
