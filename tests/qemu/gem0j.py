# gem0j.py - gate gem0j (X6c): GTK's menu bar in GEM's, the scrap folder, GTK's theme the GEM theme's
# pair (GemBSD's N7f and N7g gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0j.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X, GTKT (tests/gtk/gtkt.c) with GTK_GEMX_MENU_TRACE, which has
# GTK's side of GEM (gem/gtk) say where GEM's titles and items are and what it does:
#   - GTK's theme set to TOS-X4, TOS4's pair (gtk-theme in tos4.theme, D18; /System/share/themes);
#   - GTKT's GtkMenuBar shown as GEM's menu bar (its titles and items traced);
#   - "gem" typed into the entry, Edit > Copy chosen in GEM's bar: the text in GEM's scrap folder
#     (~/.local/share/gemx/clipboard/SCRAP.TXT, read over SSH);
#   - SCRAP.TXT written by another program (SSH), Edit > Paste: its text; Ctrl+V the same (the
#     accelerator of a menu bar GEM shows instead);
#   - Edit > Wrap, a check item, toggled; Ctrl+Q ends GTKT and GEM.PRG /X.
# Screenshots of the open menus are kept in out\gem0j.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gem0i  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0j')
GEM = '/System/GEM/libexec/GEM.PRG'
SCRAP = '~/.local/share/gemx/clipboard'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0j: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def wait_for(out, pattern, secs=40):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def at(text, kind, name):
    mm = re.search(r'^GTKGEM: %s %s at (\d+),(\d+)$' % (kind, re.escape(name)), text, re.M)
    return (int(mm.group(1)), int(mm.group(2))) if mm else None


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0j: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gtkt = gem0i.gtk_program([os.path.join(REPO, 'tests', 'gtk', 'gtkt.c')], os.path.join(OUT, 'gtkt'))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 19, gem=True)

    def shot(name):
        m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.3)
        m.pointer(x, y, click='left')

    def choose(title, item):
        """GEM's menus open under the mouse: onto the title, down to the item, a click"""
        m.pointer(*title)
        time.sleep(1.5)
        m.pointer(title[0], item[1])
        time.sleep(0.3)
        click(*item)

    try:
        check('INIT ready', m.wait_for(r'^Gem-X INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        check('gtkt copied', gem0a.put(gtkt, 'gtkt'))
        out = '/tmp/gtkt.out'
        base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 %s /X ~/gtkt > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, out),
                  timeout=30)
        wait_for(out, r'^GTKT: shown', 120)
        text = wait_for(out, r'^GTKGEM: item Edit/Wrap', 20)
        check("GTK's theme TOS-X4, TOS4's pair (D18)", re.search(r'^GTKGEM: theme TOS-X4$', text, re.M), text[-800:])
        mm = re.search(r'entry at (\d+),(\d+)', text)
        edit, copy, paste, wrap = at(text, 'menu', 'Edit'), at(text, 'item', 'Edit/Copy'), \
            at(text, 'item', 'Edit/Paste'), at(text, 'item', 'Edit/Wrap')
        check("the bridge traced GEM's bar (Edit, Copy, Paste, Wrap)", mm and edit and copy and paste and wrap,
              text[-1500:])
        if mm and edit and copy and paste and wrap:
            ex, ey = int(mm.group(1)), int(mm.group(2))
            time.sleep(1)
            shot('shown')
            click(ex, ey)
            time.sleep(0.5)
            for ch in 'gem':
                m.keys(ch)
                time.sleep(0.2)
            m.pointer(*edit)
            time.sleep(1.5)
            shot('edit-open')
            m.pointer(edit[0], copy[1])
            time.sleep(0.3)
            click(*copy)
            text = wait_for(out, r'^GTKT: copied', 15)
            check('Edit > Copy chosen', 'GTKGEM: activated Copy' in text and 'GTKT: copied' in text, text[-500:])
            time.sleep(1)
            r, scrap = base0.ssh('cat %s/SCRAP.TXT; echo; ls -la %s/' % (SCRAP, SCRAP), timeout=30)
            check('SCRAP.TXT written (the scrap folder)', scrap.startswith('gem'), scrap)
            base0.ssh('printf "from GEM" > %s/SCRAP.TXT' % SCRAP, timeout=30)
            time.sleep(1.5)
            choose(edit, paste)
            text = wait_for(out, r'^GTKT: pasted', 15)
            check('Edit > Paste from SCRAP.TXT', 'GTKT: pasted from GEM' in text, text[-500:])
            m.keys('ctrl', 'v')
            text = wait_for(out, r'^GTKT: pasted from GEM\n(.*\n)*GTKT: pasted', 15)
            check('Ctrl+V (an accelerator of a hidden bar)', len(re.findall(r'^GTKT: pasted from GEM', text, re.M)) >= 2,
                  text[-500:])
            choose(edit, wrap)
            text = wait_for(out, r'^GTKT: wrap on', 15)
            check('Edit > Wrap toggled', 'GTKT: wrap on' in text, text[-400:])
            time.sleep(1)
            m.pointer(*edit)
            time.sleep(1.5)
            shot('edit-wrap')
            click(ex, ey + 60)
            time.sleep(1)
            m.keys('ctrl', 'q')
            text = wait_for(out, r'^GEM: ended', 30)
            check('Ctrl+Q quits', 'GTKT: quit' in text, text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0j: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0j: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
