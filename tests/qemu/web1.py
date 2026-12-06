# web1.py - gate web1 (X10e): NetsurfWPE, NetSurf beside it, and the web browser chosen for links (D20; the NetBSD edition's N12b3)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web1.py [DISK]
#
# A copy of the base0 disk boots with a display; tests/web's pages go to ~/web.  Over SSH, as the gate person,
# under GEM.PRG /X:
#   - NetsurfWPE (/System/bin/netsurf-wpe: NetSurf's GTK 3 front end, WPE WebKit its engine) with nswpe.html:
#     the page loaded, its title as its JavaScript set it (fib(20), Greek upper case), the page drawn in
#     NetSurf's window (its green link block on the screen);
#   - the link clicked: the second page loaded (the window's input reaching WebKit);
#   - NetSurf (/Applications/NetSurf.gbx: the bare-metal edition's browser on the AES, NetSurf's own engine, since
#     2026-11-17; on AESXCL since X22 -- with AXAPPS the bundle built there, base0.app_prg) started beside it: its
#     page shown, both browsers on the screen;
#   - a GTK program's link (tests/gtk/openlink: GIO's default for http) opened in the browser the Desktop's
#     Settings chose (~/.config/gemx/WEB.INF): NetSurf, then NetsurfWPE (gemx-web.desktop, openurl);
#   - NetsurfWPE closed by its window's closer: GEM.PRG /X ends, and NetSurf's URL history (shared by both
#     browsers, ~/.config/netsurf/URLs) has NetsurfWPE's second page.
# Screenshots in out\web1.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import gemx  # noqa: E402
import netsurf  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'web1')
NETSURF = '/Applications/NetSurf.gbx/NetSurf.prg'
GEM = '/System/GEM/libexec/GEM.PRG'
WEB = '/home/gate/web'
LOG = '/tmp/nswpe.out'
GREEN = (11, 110, 79)                       # nswpe.html's link block, #0b6e4f
PS = "for p in /proc/[0-9]*; do tr '\\0' ' ' < $p/cmdline 2>/dev/null; echo; done"

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web1: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('web1: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    openlink = gemx.program([os.path.join(REPO, 'tests', 'gtk', 'openlink.c')], os.path.join(OUT, 'openlink'),
                            ['-lgio-2.0', '-lgobject-2.0', '-lglib-2.0'], flags=netsurf.gtk('--cflags'))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 101, gem=True)

    def wait_for(pattern, secs=180, log=LOG):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
        return text

    def shot(name):
        m.pointer(1000, 740)
        time.sleep(0.5)
        p = os.path.join(OUT, name + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        return base0.ppm(p)

    def running(pattern, secs=60):
        for _ in range(secs * base0.SLOW):
            out = base0.ssh(PS, timeout=30)[1]
            if re.search(pattern, out, re.M):
                return out
            time.sleep(1)
        return ''

    def kill(pattern):
        base0.ssh("for p in /proc/[0-9]*; do tr '\\0' ' ' < $p/cmdline 2>/dev/null | grep -q '%s' && kill ${p#/proc/}; "
                  "done" % pattern, timeout=30)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s' % WEB, timeout=30)
        ok = all(gem0a.put(os.path.join(REPO, 'tests', 'web', f), 'web/' + f) for f in ('nswpe.html', 'page2.html',
                                                                                         'page.html'))
        ok &= gem0a.put(openlink, 'web/openlink')
        check('INIT ready, SSH; the pages and openlink in ~/web', up and ok)

        # NetsurfWPE, the left half of the screen
        base0.ssh('cd /tmp; (env NSWPE_TRACE=1 %s /X /System/bin/netsurf-wpe +--window_x=0 +--window_y=40 '
                  '+--window_width=500 +--window_height=560 +file://%s/nswpe.html > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, WEB, LOG), timeout=30)
        wait_for(r'^NSWPE title NetsurfWPE test')
        text = wait_for(r'^NSWPE loaded file://%s/nswpe.html' % WEB)    # (the title may come first: arm64's TCG)
        check('NetsurfWPE: the page loaded, its title set by its JavaScript (fib, Greek upper case)',
              re.search(r'^NSWPE loaded file://%s/nswpe.html' % WEB, text, re.M) and
              re.search(r'^NSWPE title NetsurfWPE test 6765 ΚΑΛΗΜΕΡΑ$', text, re.M), text[-600:])
        time.sleep(6 * base0.SLOW)
        w, h, at = shot('nswpe')
        greens = [(x, y) for y in range(0, h, 2) for x in range(0, w // 2 + 100, 2)
                  if all(abs(a - b) < 12 for a, b in zip(at(x, y), GREEN))]
        check("the page drawn in NetSurf's window: its link block (%d points)" % len(greens), len(greens) > 2000)
        if greens:
            gx = sum(p[0] for p in greens) // len(greens)
            gy = sum(p[1] for p in greens) // len(greens)
            m.pointer(gx, gy, click='left')
        text = wait_for(r'^NSWPE title The second page', secs=60)
        check("the link clicked: the second page loaded (the window's input reached WebKit)",
              re.search(r'^NSWPE loaded file://%s/page2.html' % WEB, text, re.M) and
              re.search(r'^NSWPE title The second page$', text, re.M), text[-400:])

        # NetSurf beside it: NetSurf.prg, a GEM client of the session (its window where it asks, 30,40), its
        # page a path from the root (AXAPPS: the NetSurf.gbx built since the disk, base0.app_prg)
        prg = base0.app_prg('NetSurf')
        base0.ssh('cd /tmp; (AXTRACE=1 NAPPGUI_TRACE=1 %s %s/page.html > /tmp/netsurf.out 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (prg, WEB), timeout=30)
        out = running(r'NetSurf\.prg .*page\.html')
        ns = wait_for(r'^NETSURF: shown file://%s/page.html' % WEB, secs=60, log='/tmp/netsurf.out')
        check("NetSurf: its page shown (%s)" % prg,
              re.search(r'^NETSURF: shown file://%s/page.html' % WEB, ns, re.M), ns[-400:])
        time.sleep(6 * base0.SLOW)
        w, h, at = shot('side-by-side')
        left = len(set(at(x, y) for x in range(20, 480, 6) for y in range(120, 560, 6)))
        right = len(set(at(x, y) for x in range(540, 1000, 6) for y in range(120, 560, 6)))
        check('both browsers on the screen (colours %d left, %d right)' % (left, right),
              out and 'netsurf-wpe' in out and left > 8 and right > 8, out[-500:])
        kill('NetSurf.prg .*page.html')

        # links from a GTK program (GIO): the browser the Desktop's Settings chose
        cfg = '/home/gate/.config/gemx'
        for name, prog in (('netsurf', 'NetSurf.prg'), ('netsurfwpe', 'netsurf-wpe')):
            base0.ssh('mkdir -p %s; printf "browser = %s\\n" > %s/WEB.INF' % (cfg, name, cfg), timeout=30)
            base0.ssh('cd /tmp; %s/openlink http://127.0.0.1:9/link-%s > /tmp/openlink.out 2>&1 </dev/null' % (WEB, name),
                      timeout=60)
            out = base0.ssh('cat /tmp/openlink.out', timeout=30)[1]
            open(os.path.join(OUT, 'openlink-%s.log' % name), 'w', encoding='utf-8').write(out)
            got = running(r'%s .*127.0.0.1:9/link-%s' % (prog, name), secs=40)
            check("a GTK program's link opened in the browser chosen, %s (GIO, openurl)" % prog,
                  'OPENLINK handler gemx-web.desktop' in out and got, out[-300:])
            kill('127.0.0.1:9/link-%s' % name)
        time.sleep(3 * base0.SLOW)

        # NetsurfWPE's closer: the frame found on the screen
        w, h, at = shot('before-close')
        desk = at(w - 10, h - 10)
        top = next((y for y in range(24, h // 2) if at(250, y) != desk), 40)
        left = next((x for x in range(0, 250) if at(x, top + 30) != desk), 0)
        m.pointer(left + 9, top + 9, click='left')
        text = wait_for(r'^GEM: ended', secs=60)
        check('the closer clicked: NetsurfWPE ended, GEM.PRG /X with it', re.search(r'^GEM: ended', text, re.M),
              text[-400:])
        urls = base0.ssh('cat /home/gate/.config/netsurf/URLs 2>/dev/null', timeout=30)[1]
        open(os.path.join(OUT, 'URLs'), 'w', encoding='utf-8').write(urls)
        check("NetSurf's URL history (shared by both browsers) has NetsurfWPE's page", 'page2.html' in urls)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('web1: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('web1: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
