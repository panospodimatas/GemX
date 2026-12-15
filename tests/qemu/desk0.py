# desk0.py - gate desk0: the Desktop's owed pieces -- File > Compress, and Settings' time zone
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\desk0.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet.  As the gate person,
# over SSH and with the mouse and keys, GEM.PRG /X the Desktop (/T, GEMTRACE):
#   - "Zip test" in Home with report.txt and notes.txt; its window: File > Select all items, File > Compress --
#     "Archive.zip" in it, the window showing it, bsdtar listing both; report.txt alone, Compress again --
#     "report.txt.zip";
#   - Options > Set preferences, Settings' Locale page: the time zone UTC (none set); its box, Asia, then Tokyo
#     (on a later page of Asia's zones, "More..." clicked), an admin's password typed: admind's TIMEZONE --
#     /etc/localtime Asia/Tokyo, date's zone JST, the box showing Tokyo with JST and UTC+09:00; then UTC again
#     (the password not asked twice): no zone, date's UTC.
#   - the menu bar's right, the system's (2026-11-22): the keyboard, the network's icon, the sound's icon and the
#     time, in that order, apart; the time date's (24 hours or 12, as _IDT says), following the zone set; the
#     network's icon wired, the mouse resting on it: its details (the address, the gateway, the name servers),
#     closed when it leaves; the sound's icon clicked (HD Audio, as snd0's): its control, the slider's middle
#     clicked -- 50% (within 2), SOUND.INF keeping it -- Mute -- muted, kept -- a press outside closing it.
#   - Desk (2026-12-01): its box with the Calculator's name, About's line across the whole box (the dots to its
#     edge, not to the Desktop's own narrower box's); Desktop info: the About box, "The GEM Desktop on the Linux
#     kernel", OK.
#   - Settings' Screen page (2026-11-23): its mode's popup the display's own modes, 800x600 the least, 1280x1024
#     and 1920x1080 among them; 1280 x 1024 chosen, SCREEN.INF's "mode = 1280x1024" (gem0b: GEM.PRG reads it).
# Screenshots are kept in out\desk0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import app0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'desk0')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
PW = app0.PW
HOME = '/home/gate'
DIR = HOME + '/Zip test'
LOG = '/tmp/desk0.out'
KEYS = {' ': 'spc', '-': 'minus'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('desk0: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('desk0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    wav = os.path.join(OUT, 'desk0.wav')
    m = base0.Machine(disk, 130, gem=True, wav=wav)     # (a sound card for the bar's sound control)

    def log_text():
        return base0.ssh('cat %s' % LOG, timeout=30)[1]

    def wait_for(pattern, secs=60, after=0):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = log_text()
            if re.search(pattern, text[after:], re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, 'desk0.log'), 'w', encoding='utf-8').write(text)
        return text

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5 * base0.SLOW)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))

    def grab(name):
        """the screen as it is, the pointer where it is (a shot moves it away)"""
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))

    def same_time(shown, hhmm):
        """the bar's time "16:42" or "4:42 pm" (its am and pm the language's) the same as date's 16:42"""
        if not hhmm or ':' not in hhmm:
            return False
        h, mi = (int(v) for v in hhmm.split(':'))
        return shown == hhmm or shown.startswith('%d:%02d ' % (h % 12 or 12, mi))

    def bar_time(after=0, secs=10):
        """the bar's last time and date's, once they agree (the bar looks each second)"""
        shown, d = '?', ''
        for _ in range(secs * base0.SLOW):
            d = base0.ssh('date +%H:%M', timeout=30)[1].strip()
            clocks = re.findall(r'^GEM: the clock says (.+)$', log_text()[after:], re.M)
            shown = clocks[-1] if clocks else '?'
            if same_time(shown, d):
                break
            time.sleep(1)
        return shown, d

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.3)
        m.pointer(x, y, click='left')

    def dclick(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        for _ in range(2):
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                time.sleep(0.03)

    def type_text(text):
        for ch in text:
            keys = (['shift', ch.lower()] if ch.isupper() else [ch]) if ch.isalnum() else [KEYS[ch]]
            m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
            time.sleep(0.12)

    def rect(text, name):
        r = re.findall(r'^DESKTOP: menu %s at (\d+),(\d+) (\d+)x(\d+)$' % name, text, re.M)
        x, y, w, h = map(int, r[-1]) if r else (0, 0, 0, 0)
        return x + w // 2, y + h // 2

    def choose(text, title, item):
        """GEM's menus open under the mouse: onto the title, down to the item, a click"""
        t, i = rect(text, title), rect(text, item)
        m.pointer(*t)
        time.sleep(1.5 * base0.SLOW)
        m.pointer(t[0], i[1])
        time.sleep(0.3)
        click(*i)

    def items(text, path):
        parts = re.split(r'^DESKTOP: window \d+ opened: %s/?\b.*$' % re.escape(path), text, flags=re.M)
        if len(parts) < 2:
            return {}
        return {n: (int(x), int(y)) for n, x, y in re.findall(r'^DESKTOP: window \d+ item (.+) at (\d+),(\d+)$',
                                                               parts[-1], re.M)}

    def items_since(text, after):
        """the window's items as the log says after `after` (a folder opened in its window, or the window
        read again): the last place of each"""
        return {n: (int(x), int(y)) for n, x, y in re.findall(r'^DESKTOP: window \d+ item (.+) at (\d+),(\d+)$',
                                                               text[after:], re.M)}

    def popup(text, after):
        """the last popup after `after`: its rows' names and where each is"""
        p = re.findall(r'^DESKTOP: popup at (\d+),(\d+) (\d+)x(\d+), (\d+) rows of (\d+)$', text[after:], re.M)
        if not p:
            return {}
        x, y, w, h, n, ih = map(int, p[-1])
        last = text[after:].rsplit('DESKTOP: popup at', 1)[1]
        rows = re.findall(r'^DESKTOP: popup row (\d+): (.*)$', last, re.M)
        return {name: (x + 30, y + int(k) * ih + ih // 2) for k, name in rows}

    try:
        check('INIT ready, SSH', m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        r, out = base0.ssh("mkdir -p '%s' && echo 'The quarterly report.' > '%s/report.txt' && "
                           "echo 'Some notes.' > '%s/notes.txt' && date +%%Z && ls -l /etc/localtime" % (DIR, DIR, DIR),
                           timeout=30)
        check('"Zip test" with report.txt and notes.txt; the time zone none (date: UTC)',
              r == 0 and out.splitlines()[0].strip() == 'UTC', out)
        base0.ssh('cd /tmp; (GEMTRACE=1 %s /X %s +/T > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP, LOG),
                  timeout=30)
        text = wait_for(r'^DESKTOP: icon Applications at', 90)
        text = wait_for(r'^DESKTOP: menu compress at', 30)  # (a busy host: the menus' places a while after the icons)
        time.sleep(1 * base0.SLOW)
        icons = dict((n, (int(x), int(y))) for n, x, y in re.findall(r'^DESKTOP: icon (.+) at (\d+),(\d+)$', text, re.M))
        check('the Desktop: Home on the desk, its menus', 'Home' in icons and rect(text, 'compress') != (0, 0),
              text[-500:])
        if 'Home' not in icons:
            sys.exit('desk0: FAILED: no Home icon')

        # ---- the menu bar's right: the keyboard, the network, the sound, the time ----
        bar = re.findall(r"^GEM: the bar's right: keyboard at (\d+) \((\d+) wide\), network at (\d+), sound at (\d+), "
                         r"time at (\d+) \((\d+) wide\)$", text, re.M)
        kx, kw, nx, sx, cx0, cw0 = map(int, bar[-1]) if bar else (0,) * 6
        shown, d = bar_time()
        text = log_text()
        nets = re.findall(r'^GEM: the network indicator says (.+)$', text, re.M)
        sounds = re.findall(r'^GEM: the sound: (.+)$', text, re.M)
        shot('bar')
        check("the bar's right: the keyboard at %d, the network at %d, the sound at %d, the time at %d; the time %s "
              "(date %s), the network %s, the sound %s" % (kx, nx, sx, cx0, shown, d, nets[-1] if nets else '?',
                                                           sounds[-1] if sounds else '?'),
              bar and kw > 0 and kx + kw + 14 <= nx and nx + 16 + 14 <= sx and sx + 16 + 14 <= cx0 and
              cx0 + cw0 <= 1024 - 8 and same_time(shown, d) and nets and nets[-1] == 'wired' and sounds and
              'Playback' in sounds[-1], text[-600:])
        at = len(text)
        m.pointer(nx + 8, 10)                   # the mouse resting on the network's icon
        text = wait_for(r"^GEM: the network's details at ", 15, at)
        time.sleep(0.5 * base0.SLOW)
        grab('network')
        det = re.search(r"^GEM: the network's details at (\d+),(\d+) (\d+)x(\d+): (.*)$", text[at:], re.M)
        dt = det.group(5) if det else ''
        check("the network's icon, the mouse resting on it: its details (%s)" % dt,
              det and dt.startswith('Connected to the network') and re.search(r'\(wired\): 10\.0\.2\.15/24', dt) and
              'Gateway: 10.0.2.2' in dt and 'Name servers: ' in dt, text[at:][-400:])
        at = len(text)
        m.pointer(500, 400)
        text = wait_for(r"^GEM: the network's details closed", 10, at)
        check("the mouse off the icon: the details closed",
              re.search(r"^GEM: the network's details closed", text[at:], re.M), text[at:][-300:])
        at = len(text)
        click(sx + 8, 10)                       # the sound's icon
        text = wait_for(r"^GEM: the sound's control (at|not opened)", 15, at)
        sc = re.search(r"^GEM: the sound's control at (\d+),(\d+) (\d+)x(\d+): track at (\d+),(\d+) (\d+)x(\d+), "
                       r"Mute at (\d+),(\d+); (.*), mute (\w+)$", text[at:], re.M)
        time.sleep(0.5 * base0.SLOW)
        grab('sound')
        check("the sound's icon clicked: its control (%s, mute %s)" % (sc.group(11) if sc else '?',
                                                                     sc.group(12) if sc else '?'),
              sc and sc.group(11).startswith('Volume ') and sc.group(12) == 'off', text[at:][-400:])
        if sc:
            trx, tr_y, trw, trh, mux, muy = (int(v) for v in sc.groups()[4:10])
            at = len(text)
            click(trx + trw // 2, tr_y + trh // 2)
            text = wait_for(r'^GEM: the sound level: \d+%', 10, at)
            inf = base0.ssh('cat ~/.config/gemx/SOUND.INF', timeout=30)[1]
            # the middle within 2% (the tablet's scale can put the pointer a pixel off the track's middle)
            lm = re.search(r'^GEM: the sound level: (\d+)%$', text[at:], re.M)
            lv = int(lm.group(1)) if lm else -1
            check("the slider's middle clicked: %d%%, SOUND.INF keeping it" % lv,
                  48 <= lv <= 52 and ('volume = %d' % lv) in inf, text[at:][-300:] + inf)
            at = len(text)
            click(mux, muy)
            text = wait_for(r'^GEM: the sound muted', 10, at)
            time.sleep(0.5 * base0.SLOW)
            grab('sound-muted')
            inf = base0.ssh('cat ~/.config/gemx/SOUND.INF', timeout=30)[1]
            check('Mute: muted, kept', re.search(r'^GEM: the sound muted: %d%%, muted$' % lv, text[at:], re.M) and
                  'mute = 1' in inf, text[at:][-300:] + inf)
            at = len(text)
            click(500, 400)
            text = wait_for(r"^GEM: the sound's control closed", 10, at)
            check("a press outside: the control closed",
                  re.search(r"^GEM: the sound's control closed", text[at:], re.M), text[at:][-300:])

        # ---- Desk: its line across the whole box (the Calculator's name widens it), and the About box ----
        at = len(text)
        t, a, si = rect(text, 'desk'), rect(text, 'about'), rect(text, 'sysinfo')
        m.pointer(*t)
        time.sleep(1.5 * base0.SLOW)
        grab('deskmenu')
        w, h, px = base0.ppm(os.path.join(OUT, 'deskmenu.ppm'))
        dark = lambda x, y: sum(px(x, y)) < 240
        # the line: the item after System Info, its dots grey (a disabled item's), on the row of that item with the most
        # (si: System Info's middle; an item 18 high)
        grey = lambda x, y: sum(px(x, y)) < 600
        mid = si[1] + 18
        # the box's right edge: the first column right of About's middle dark from About's row to the next one's
        edge = next((x for x in range(a[0], min(w, 600)) if all(dark(x, y) for y in range(mid - 8, mid + 9))), 0)
        ly = max(range(mid - 6, mid + 6), key=lambda y: sum(1 for x in range(4, max(edge, 5)) if grey(x, y)))
        dots = [x for x in range(4, edge - 1) if grey(x, ly)]
        check("Desk's line across its box: the dots to %d, the box's edge at %d" % (dots[-1] if dots else 0, edge),
              edge and dots and edge - dots[-1] <= 6 and dots[0] <= 12, '')
        m.pointer(t[0], a[1])
        time.sleep(0.3)
        click(*a)
        text = wait_for(r'^DESKTOP: about: ', 15, at)
        time.sleep(0.5 * base0.SLOW)
        grab('about')
        ab = re.findall(r'^DESKTOP: about: (.*)$', text[at:], re.M)
        check('Desk > Desktop info: the About box (%s)' % (ab[-1] if ab else '?'),
              ab and '; The GEM Desktop on the Linux kernel; ' in ab[-1] and 'BSD' not in ab[-1], text[at:][-300:])
        check('the About box: the space bee, the mascot (2026-12-11)', ab and ab[-1].endswith('; the space bee'))
        m.keys('ret')                           # OK, the box's default
        time.sleep(1 * base0.SLOW)

        # ---- Desk > System Info (2026-12-09): the summary, then Details (the full report, Show's pages) ----
        at = len(text)
        m.pointer(*t)
        time.sleep(1 * base0.SLOW)
        m.pointer(t[0], si[1])
        time.sleep(0.3)
        click(*si)
        text = wait_for(r'^DESKTOP: sysinfo: \d+ lines', 20, at)
        time.sleep(0.5 * base0.SLOW)
        grab('sysinfo')
        rows = dict(re.findall(r'^DESKTOP: sysinfo ([A-Za-z]+): (.*)$', text[at:], re.M))
        # (QEMU's virt, 32-bit ARM's: the device tree's model, virtio on MMIO -- no PCI, no pci.ids names, X27)
        pc = base0.PC
        want = {'Computer': r'^QEMU Standard PC .*, virtual machine$' if pc else r'.+', 'Processor': r': \d+ cores?',
                'Memory': r'[GM]B usable', 'Graphics': r'.+',
                'Storage': r'GB, virtual disk.*\(GemX\'s\)', 'Network': r'^Ethernet: Red Hat Virtio' if pc else r'^Ethernet: virtio',
                'System': r'^GemX \d+\.\d+\.\d+, slot A; Linux '}
        bad = [k for k, v in want.items() if not re.search(v, rows.get(k, ''))]
        check('Desk > System Info: %d lines, the computer, processor, memory, graphics, disk, network, system%s'
              % (len(rows), (' -- not as wanted: ' + ', '.join(bad)) if bad else ''), rows and not bad,
              '; '.join('%s: %s' % kv for kv in rows.items()))
        d = re.search(r'^DESKTOP: sysinfo: \d+ lines, Details at (\d+),(\d+), OK at (\d+),(\d+)', text[at:], re.M)
        if d:
            at = len(text)
            click(int(d.group(1)), int(d.group(2)))
            text = wait_for(r'^DESKTOP: shown System Info, page 1 of \d+, Next at (\d+),(\d+), Close at (\d+),(\d+)', 20, at)
            time.sleep(0.5 * base0.SLOW)
            grab('sysinfo-details')
            sh = re.search(r'^DESKTOP: shown System Info, page 1 of (\d+), Next at (\d+),(\d+), Close at (\d+),(\d+)',
                           text[at:], re.M)
            check('System Info > Details: the report shown, %s pages' % (sh.group(1) if sh else '?'), sh, text[at:][-300:])
            if sh:
                at = len(text)
                click(int(sh.group(4)), int(sh.group(5)))
                text = wait_for(r'^DESKTOP: shown System Info, closed', 15, at)
            time.sleep(0.5 * base0.SLOW)
        else:
            check('System Info > Details: the report shown', False, text[at:][-300:])
            m.keys('ret')
        r, out = base0.ssh('sysinfo -s; sysinfo | grep -c "\\[1af4:"; true', timeout=60)   # (virt: no PCI ids, grep's 1)
        check('sysinfo -s: the same summary as text; the report names the virtio devices from pci.ids',
              r == 0 and (('Computer: QEMU Standard PC' in out and re.search(r'^[1-9]\d*$', out.strip().splitlines()[-1] if out.strip() else ''))
                          if pc else re.search(r'^Computer: ', out, re.M)),
              out[-400:])

        # ---- File > Compress ----
        at = len(text)
        dclick(*icons['Home'])
        text = wait_for(r'^DESKTOP: window \d+ opened: %s' % HOME, 20, at)
        it = items(text, HOME)
        if 'Zip test' in it:                  # (opened in the same window: its items listed again)
            at = len(text)
            dclick(*it['Zip test'])
            text = wait_for(r'^DESKTOP: window \d+ item report\.txt at', 20, at)
            time.sleep(0.5 * base0.SLOW)
            text = log_text()
            it = items_since(text, at)
        check('"Zip test"\'s window: report.txt and notes.txt', 'report.txt' in it and 'notes.txt' in it,
              ', '.join(it) + ' | ' + text[-300:])
        at = len(text)
        choose(text, 'file', 'selectall')
        text = wait_for(r'^DESKTOP: \d+ items selected', 15, at)
        choose(text, 'file', 'compress')
        text = wait_for(r'^DESKTOP: compressed ', 60, at)
        time.sleep(1 * base0.SLOW)
        text = log_text()
        r, out = base0.ssh("bsdtar -tf '%s/Archive.zip'" % DIR, timeout=30)
        names = sorted(out.split())
        shot('compress')
        check('Select all, Compress: Archive.zip made (%s), the window showing it, bsdtar lists %s'
              % ('ok' if re.search(r'^DESKTOP: compressed 2 into %s/Archive\.zip: ok$' % re.escape(DIR), text[at:], re.M)
                 else 'not ok', ' and '.join(names)),
              re.search(r'^DESKTOP: compressed 2 into %s/Archive\.zip: ok$' % re.escape(DIR), text[at:], re.M) and
              re.search(r'^DESKTOP: window \d+ item Archive\.zip at', text[at:], re.M) and
              names == ['notes.txt', 'report.txt'], text[at:][-600:] + out)
        it = items_since(text, text.rfind('DESKTOP: compressed '))      # (where each is now)
        if 'report.txt' in it:
            at = len(text)
            click(*it['report.txt'])            # it alone selected
            time.sleep(0.5 * base0.SLOW)
            choose(text, 'file', 'compress')
            text = wait_for(r'^DESKTOP: compressed ', 60, at)
        r, out = base0.ssh("bsdtar -tf '%s/report.txt.zip'" % DIR, timeout=30)
        check('report.txt alone, Compress: report.txt.zip, with it alone',
              re.search(r'^DESKTOP: compressed 1 into %s/report\.txt\.zip: ok$' % re.escape(DIR), text[at:], re.M)
              and out.split() == ['report.txt'], text[at:][-400:] + out)

        # ---- Settings: the time zone ----
        at = len(text)
        choose(text, 'options', 'preferences')
        text = wait_for(r'^DESKTOP: settings: the time zone at ', 30, at)
        cat = re.search(r'^DESKTOP: settings: the categories at (\d+),(\d+) (\d+)x(\d+)', text[at:], re.M)
        tz = re.search(r'^DESKTOP: settings: the time zone at (\d+),(\d+) (\d+)x(\d+): (.*) \(\d+ objects\)$',
                       text[at:], re.M)
        check('Settings: the time zone box (%s)' % (tz.group(5) if tz else '?'),
              cat and tz and tz.group(5).startswith('UTC ') and 'UTC+00:00' in tz.group(5), text[at:][-500:])
        if not (cat and tz):
            sys.exit('desk0: FAILED: no Settings')
        cx, cy, cw, ch = map(int, cat.groups())
        at = len(text)
        click(cx + cw // 2, cy + 4 * 24 + 12)       # Locale, the fifth category
        text = wait_for(r'^DESKTOP: settings: 4 shown', 15, at)
        # the locale's code pages (D33): GemX's PC one and the Atari programs' (the gate's locale: 437 or 858, ST)
        cps = re.findall(r'^DESKTOP: settings: .*; code pages: (PC  \d+  [^|]+) \| (Atari  \S+  [^|]+) \| (.+)$', text, re.M)
        time.sleep(0.5 * base0.SLOW)
        grab('locale')
        check('Settings: the code pages (%s)' % (' | '.join(cps[-1]) if cps else '?'),
              cps and re.match(r'^PC  (437  United States|858  Western Europe)$', cps[-1][0]) and
              cps[-1][1] == 'Atari  ST  Atari ST' and 'UTF-8' in cps[-1][2], text[-400:])
        tx, ty, tw, th = map(int, tz.groups()[:4])
        at = len(text)
        click(tx + tw // 2, ty + th // 2)
        text = wait_for(r'^DESKTOP: popup row \d+: UTC$', 20, at)
        rows = popup(text, at)
        shot('regions')
        check('the box: the regions (%s)' % ', '.join(rows), 'Asia' in rows and 'Europe' in rows and 'UTC' in rows,
              text[at:][-400:])
        pages = 0
        if 'Asia' in rows:
            at = len(text)
            click(*rows['Asia'])
            for _ in range(6):
                text = wait_for(r'^DESKTOP: popup at ', 20, at)
                time.sleep(0.5 * base0.SLOW)
                text = log_text()
                rows = popup(text, at)
                pages += 1
                if 'Tokyo' in rows or 'More…' not in rows:
                    break
                at = len(text)
                click(*rows['More…'])
            if 'Tokyo' in rows:
                shot('asia')
                at = len(text)
                click(*rows['Tokyo'])
                text = wait_for(r'^DESKTOP: password asked', 30, at)
                if re.search(r'^DESKTOP: password asked', text[at:], re.M):
                    time.sleep(0.5 * base0.SLOW)
                    type_text(PW)
                    m.keys('ret')
                text = wait_for(r'^DESKTOP: settings: the time zone box: ', 60, at)
        box = re.findall(r'^DESKTOP: settings: the time zone box: (.*)$', text, re.M)
        r, out = base0.ssh('readlink /var/db/gem/localtime; date +%Z', timeout=30)
        shown, d = bar_time(at)
        check("the bar's time Tokyo's: %s (date %s)" % (shown, d), same_time(shown, d) and out.split()[-1:] == ['JST'],
              out)
        shot('tokyo')
        check('Asia, then Tokyo (page %d of its zones), the password: /etc/localtime %s, the box "%s"'
              % (pages, ' / '.join(out.split()), box[-1] if box else '?'),
              pages >= 2 and re.search(r'^DESKTOP: settings: time zone Asia/Tokyo \(0\)$', text[at:], re.M) and
              out.split() == ['/System/share/zoneinfo/Asia/Tokyo', 'JST'] and box and
              box[-1].startswith('Asia/Tokyo ') and 'JST, UTC+09:00' in box[-1], text[at:][-500:] + out)
        at = len(text)
        click(tx + tw // 2, ty + th // 2)
        text = wait_for(r'^DESKTOP: popup row \d+: UTC$', 20, at)
        rows = popup(text, at)
        if 'UTC' in rows:
            click(*rows['UTC'])
            text = wait_for(r'^DESKTOP: settings: the time zone box: ', 30, at)
        r, out = base0.ssh('readlink /var/db/gem/localtime; date +%Z', timeout=30)
        check('UTC again, the password not asked twice: date UTC',
              re.search(r'^DESKTOP: settings: time zone UTC \(0\)$', text[at:], re.M) and
              not re.search(r'^DESKTOP: password asked', text[at:], re.M) and out.split()[-1:] == ['UTC'],
              text[at:][-400:] + out)

        # ---- Settings: the screen's mode (the user, 2026-11-23): the display's own, 800x600 the least ----
        sm = re.findall(r'^DESKTOP: settings: the screen mode at (\d+),(\d+) (\d+)x(\d+): (.*)$', text, re.M)
        at = len(text)
        click(cx + cw // 2, cy + 1 * 24 + 12)       # Screen, the second category
        text = wait_for(r'^DESKTOP: settings: 1 shown', 15, at)
        sx, sy, sw, shh = map(int, sm[-1][:4]) if sm else (0, 0, 0, 0)
        at = len(text)
        click(sx + sw // 2, sy + shh // 2)
        text = wait_for(r'^DESKTOP: popup row \d+: \d+ x \d+$', 20, at)
        time.sleep(0.5 * base0.SLOW)
        text = log_text()
        rows = popup(text, at)
        shot('screen-modes')
        sizes = [tuple(map(int, n.split(' x '))) for n in rows if re.match(r'^\d+ x \d+$', n)]
        check('Screen: the display\'s modes, 800x600 the least (%d: %s ... %s)' % (len(sizes), min(sizes or [0]),
                                                                                max(sizes or [0])),
              (800, 600) in sizes and (1280, 1024) in sizes and (1920, 1080) in sizes and
              all(w >= 800 and h >= 600 for w, h in sizes) and len(sizes) == len(rows) - 1, text[at:][-500:])
        if '1280 x 1024' in rows:
            at = len(text)
            click(*rows['1280 x 1024'])
            text = wait_for(r"^DESKTOP: settings: screen .* at GEM's next start$", 20, at)
        r, out = base0.ssh('cat ~/.config/gemx/SCREEN.INF; rm -f ~/.config/gemx/SCREEN.INF', timeout=30)
        check("Screen: 1280 x 1024 chosen, SCREEN.INF's (GEM.PRG's at its next start)",
              re.search(r"^DESKTOP: settings: screen 1280 x 1024 at GEM's next start$", text[at:], re.M) and
              'mode = 1280x1024' in out, text[at:][-300:] + out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
        if os.path.exists(wav):
            os.remove(wav)
    print('desk0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('desk0: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
