# gtk0.py - gate gtk0 (X6d): Geany, a GTK 3 program, on GemX's GEM (the NetBSD edition's N7e gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gtk0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X, Geany 2.1 (/System/bin/geany) opens /tmp/gtk0.txt.  Over
# QMP: Ctrl+End and a few words typed into Scintilla, Ctrl+S saves (the file read back over SSH);
# Ctrl+F opens Geany's Find dialog, Escape closes it; Ctrl+Q ends Geany and GEM.PRG /X with it.
# Screenshots of the window and the dialog are kept in out\gtk0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gtk0')
GEM = '/System/GEM/libexec/GEM.PRG'
KEYS = {' ': 'spc', '.': 'dot', '-': 'minus'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gtk0: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gtk0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 20, gem=True)

    def shot(name):
        w, h, px = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return len(set(px(x, y) for x in range(0, w, 4) for y in range(0, h, 4)))

    def type_text(text):
        for ch in text:
            keys = (['shift', ch.lower()] if ch.isupper() else [ch]) if ch.isalnum() else [KEYS[ch]]
            m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
            time.sleep(0.12)

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('printf "GemX\\n" > /tmp/gtk0.txt', timeout=30)
        out = '/tmp/geany.out'
        base0.ssh('cd /tmp; (%s /X /System/bin/geany +/tmp/gtk0.txt > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, out), timeout=30)
        n = 0
        for _ in range(60 * base0.SLOW):    # Geany's window: GEM.PRG's slot for it, then its drawing settled
            time.sleep(2)
            n = shot('geany')
            if n > 40:
                break
        time.sleep(3 * base0.SLOW)
        n = shot('geany')
        check("Geany's window drawn on the display (%d colours)" % n, n > 40)
        m.keys('ctrl', 'end')
        time.sleep(0.3)
        type_text('typed on GEM')
        time.sleep(0.5)
        m.keys('ctrl', 's')
        saved = ''
        for _ in range(20 * base0.SLOW):
            time.sleep(1)
            r, saved = base0.ssh('cat /tmp/gtk0.txt', timeout=30)
            if 'typed on GEM' in saved:
                break
        check('keys typed into Scintilla, Ctrl+S saved the file', 'typed on GEM' in saved and saved.startswith('GemX'),
              repr(saved[:80]))
        shot('geany-typed')
        m.keys('ctrl', 'f')
        time.sleep(3 * base0.SLOW)
        n = shot('geany-find')
        check("Ctrl+F: Geany's Find dialog (%d colours)" % n, n > 40)
        m.keys('esc')
        time.sleep(1)
        m.keys('ctrl', 'q')
        text = ''
        for _ in range(40 * base0.SLOW):
            time.sleep(1)
            r, text = base0.ssh('cat %s' % out, timeout=30)
            if re.search(r'^GEM: ended', text, re.M):
                break
        open(os.path.join(OUT, 'geany.out.log'), 'w', encoding='utf-8').write(text)
        check('Ctrl+Q: Geany ended, GEM.PRG /X with it', re.search(r'^GEM: ended$', text, re.M), text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gtk0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gtk0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
