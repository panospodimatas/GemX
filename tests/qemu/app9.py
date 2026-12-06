# app9.py - gate app9 (X11f2, X11f3): Activity and Screenshot
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app9.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard:
#   - /Applications/Activity.gbx and Screenshot.gbx: their programs, .inf files and icons;
#   - three processes of the person's in the background: a busy loop, a sleep, a sleep that ignores SIGTERM;
#   - Activity under GEM.PRG /X: the busy loop the busiest (screenshot); Ctrl+F, "sleep": the two sleeps shown;
#     Ctrl+D, Return (Quit) on the one that ignores it: still there; Ctrl+K, Return (Force quit): gone; Ctrl+D,
#     Return on the other: gone; Ctrl+Q;
#   - Screenshot under GEM.PRG /X: Return (Take): ~/Pictures/Screenshot ... .png, 1024x768, its window not in it
#     (screenshot); Ctrl+Q; then SCREENSHOT -now: one taken with no window, and it ends.
# Screenshots in out\app9.
import os, re, shutil, struct, subprocess, sys, time, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app9')
GEM = '/System/GEM/libexec/GEM.PRG'
ACT = '/Applications/Activity.gbx/Activity.prg'
SHOT = '/Applications/Screenshot.gbx/Screenshot.prg'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app9: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def png_size(data):
    """a PNG's width and height, and how many colours a sample of its rows has (decoded here: RGB, 8 bits)"""
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        return 0, 0, 0
    w, h = struct.unpack('>II', data[16:24])
    idat, k = b'', 8
    while k < len(data):
        n = struct.unpack('>I', data[k:k + 4])[0]
        if data[k + 4:k + 8] == b'IDAT':
            idat += data[k + 8:k + 8 + n]
        k += 12 + n
    try:
        raw = zlib.decompress(idat)
    except zlib.error:
        return w, h, 0
    bpp = data[25] == 6 and 4 or 3                      # (colour type 6 RGBA, 2 RGB)
    stride = w * bpp + 1
    seen = set()
    for y in range(0, h, 16):                           # (the first byte of a row its filter: sampled as they are)
        row = raw[y * stride + 1:(y + 1) * stride]
        for x in range(0, w * bpp, 64 * bpp):
            seen.add(bytes(row[x:x + 3]))
    return w, h, len(seen)


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app9: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 120, gem=True)

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))

    def key(k, n=1):
        for _ in range(n):
            m.keys(*(k if isinstance(k, tuple) else (k,)))
            time.sleep(0.3)

    def start(prg, log, args=''):
        base0.ssh('cd /tmp; (AXTRACE=1 NAPPGUI_TRACE=1 GTK_GEMX_MENU_TRACE=1 %s /X %s%s > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, prg, args, log), timeout=30)

    def alive(pid):
        return base0.ssh('kill -0 %s 2>/dev/null && echo alive || echo gone' % pid, timeout=30)[1].strip() == 'alive'

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        act, shot_prg = base0.app_prg('Activity'), base0.app_prg('Screenshot')   # (AXAPPS: builds since the disk)
        r, out = base0.ssh('for a in Activity Screenshot; do B=/Applications/$a.gbx; ls $B; cat $B/$a.inf; ls $B/RESOURCE; '
                           'done', timeout=30)
        check('/Applications/Activity.gbx and Screenshot.gbx: their programs, .inf files and icons',
              r == 0 and all(w in out for w in ('Activity.prg', 'name = Activity', 'Activity.ico', 'Screenshot.prg',
                                                 'name = Screenshot', 'Screenshot.ico')), out[-400:])

        # ---- Activity ----
        r, out = base0.ssh("(sh -c 'while :; do :; done' </dev/null >/dev/null 2>&1 & echo hog $!); "
                           "(sleep 1000 </dev/null >/dev/null 2>&1 & echo plain $!); sleep 1; "
                           "(sh -c 'trap \"\" TERM; exec sleep 2000' </dev/null >/dev/null 2>&1 & echo stubborn $!)",
                           timeout=30)
        pids = dict(re.findall(r'^(\w+) (\d+)$', out, re.M))
        check('three in the background: a busy loop, a sleep, a sleep ignoring SIGTERM', len(pids) == 3, out)
        log = '/tmp/act.out'
        start(act, log)
        text = wait_log(log, r'^ACTIVITY: busiest sh %s \d+%%$' % pids.get('hog', '-'), 30)
        busy = re.findall(r'^ACTIVITY: busiest sh %s (\d+)%%$' % pids.get('hog', '-'), text, re.M)
        time.sleep(1)
        shot('activity')
        check('Activity: the busy loop the busiest (%s%% of a processor)' % (busy[-1] if busy else '?'),
              busy and int(busy[-1]) >= 50 and re.search(r'^ACTIVITY: ready, \d+ processes$', text, re.M), text[-500:])
        n0 = len(text)
        key(('ctrl', 'f'))
        for ch in 'sleep':
            key(ch)
        text = wait_log(log, r'^ACTIVITY: filter "sleep": 2 shown', 20, n0)
        check('Ctrl+F, "sleep": the two sleeps shown', re.search(r'^ACTIVITY: filter "sleep": 2 shown, the first sleep$',
                                                                   text[n0:], re.M), text[-400:])
        n0 = len(text)
        key(('ctrl', 'd'))
        time.sleep(1.5)
        key('ret')
        text = wait_log(log, r'^ACTIVITY: quit \d+ sleep$', 20, n0)
        first = re.search(r'^ACTIVITY: quit (\d+) sleep$', text[n0:], re.M)
        time.sleep(1.5)
        check('Quit on the one ignoring SIGTERM: asked, still there',
              first and first.group(1) == pids.get('stubborn') and alive(pids['stubborn']), text[-300:])
        n0 = len(text)
        key(('ctrl', 'k'))
        time.sleep(1.5)
        key('ret')
        text = wait_log(log, r'^ACTIVITY: force quit \d+ sleep$', 20, n0)
        time.sleep(1)
        check('Force quit: gone', re.search(r'^ACTIVITY: force quit %s sleep$' % pids.get('stubborn', '-'), text[n0:], re.M)
              and not alive(pids['stubborn']), text[-300:])
        time.sleep(3 * base0.SLOW)                                   # (the list looked at again: the plain one alone)
        n0 = len(text)
        key(('ctrl', 'd'))
        time.sleep(1.5)
        key('ret')
        text = wait_log(log, r'^ACTIVITY: quit \d+ sleep$', 20, n0)
        time.sleep(1)
        check('Quit on the plain sleep: gone', re.search(r'^ACTIVITY: quit %s sleep$' % pids.get('plain', '-'), text[n0:], re.M)
              and not alive(pids['plain']), text[-300:])
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(log, r'^GEM: ended', 30, n0)
        check('Ctrl+Q: Activity ended', re.search(r'^ACTIVITY: ended$', text, re.M), text[-300:])
        base0.ssh('kill %s' % pids.get('hog', '0'), timeout=30)

        # ---- Screenshot ----
        log = '/tmp/shot.out'
        start(shot_prg, log)
        text = wait_log(log, r'^SCREENSHOT: ready', 40)
        time.sleep(2 * base0.SLOW)
        shot('screenshot-window')
        n0 = len(text)
        key('ret')                                      # (Take: the window's default button)
        text = wait_log(log, r'^SCREENSHOT: saved ', 20, n0)
        sv = re.search(r'^SCREENSHOT: saved (/home/gate/Pictures/Screenshot \d{4}-\d\d-\d\d at \d\d\.\d\d\.\d\d\.png) (\d+)x(\d+)$',
                       text[n0:], re.M)
        data = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'), '-o',
                               'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                               '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1',
                               "cat '%s'" % sv.group(1) if sv else 'false'], capture_output=True).stdout
        open(os.path.join(OUT, 'taken.png'), 'wb').write(data)
        w, h, colours = png_size(data)
        check('Take: a PNG in ~/Pictures, 1024x768, the screen in it (%d colours sampled)' % colours,
              sv and (w, h) == (1024, 768) and colours >= 2, text[-300:])     # (the menu bar and the desk: its window gone)
        time.sleep(1)
        n0 = len(text)
        key(('ctrl', 'q'))
        text = wait_log(log, r'^GEM: ended', 30, n0)
        log = '/tmp/shot2.out'
        start(shot_prg, log, ' +-now')
        text = wait_log(log, r'^GEM: ended', 40)
        check('SCREENSHOT -now: one taken with no window, and it ended',
              re.search(r'^SCREENSHOT: saved /home/gate/Pictures/Screenshot .*\.png 1024x768$', text, re.M)
              and re.search(r'^SCREENSHOT: ended$', text, re.M), text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app9: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app9: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
