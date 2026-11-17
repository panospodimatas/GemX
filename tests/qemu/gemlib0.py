# gemlib0.py - gate gemlib0: the GEM libraries beyond gemlib, OpenTOS's (tools/gemlibs.py) -- CF-Lib, WinDom,
# FlyDials, BGI -- by their own programs, unchanged, as OpenTOS's gem64 runs them
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gemlib0.py [DISK]
#
# A copy of the base0 disk (made with tools/gemlibs.py's libraries in /System/GEM/lib) boots with a display.
# The programs (out\gemx\gemtests, tools/gemlibs.py demos) go to the gate person's ~/gemtests; each runs under
# GEM.PRG /X from its folder, its resource beside it:
#   - CFDEMO.PRG (CF-Lib's demo): its window; Control-A, CF-Lib's alert in a window; Return; Control-Q ends it;
#   - TUT11.PRG (WinDom's first tutorial): its window; its closer ends EvntWindom's loop; FormAlert, Return;
#   - WDDEMO.PRG (WinDom's demo): its menu bar and windows; Control-Q, its Quit (a question: Return);
#   - FLYTEST.PRG and FLYSHOW.PRG (FlyDials' tests, Pure C programs built by the Pure C profile): FLYTEST's
#     two alerts answered; FLYSHOW's alert, then its dialog of FlyDials' own objects, OK by Return;
#   - BGITEST.PRG (a Turbo C program, -lgraphics): VGA's sixteen colours in a window, getch's key ends it.
# A screenshot of each in out\gemlib0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import pim0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gemlib0')
PROGS = os.path.join(os.path.dirname(base0.OUT), 'gemx', 'gemtests')
GEM = '/System/GEM/libexec/GEM.PRG'
T = '/home/gate/gemtests'
LIBS = ('cflib', 'windom', 'flydial', 'graphics')

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gemlib0: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def log_text(log):
    r, text = base0.ssh('cat %s 2>/dev/null' % log, timeout=30)
    return text


def wait_log(log, pattern, secs=60):
    text = ''
    for _ in range(secs):
        text = log_text(log)
        if re.search(pattern, text, re.M):
            return text
        time.sleep(1)
    return text


def shot(m, name):
    p = os.path.join(OUT, name + '.ppm')
    m.screendump(p)
    base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
    os.remove(p)


def start(prog):
    """prog (a path under ~/gemtests) under GEM.PRG /X, from its folder; its output and GEM.PRG's in a log"""
    d, f = os.path.split(prog)
    log = '/tmp/%s.out' % os.path.splitext(f)[0].lower()
    base0.ssh('cd %s/%s && (%s /X ./%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (T, d or '.', GEM, f, log), timeout=30)
    return log


def ended(log, secs=30):
    text = wait_log(log, r'^GEM: ended', secs)
    return re.search(r'^GEM: ended', text, re.M), text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gemlib0: no %s (tools\\mkdisk.py base0)' % src)
    if not os.path.exists(os.path.join(PROGS, 'CFDEMO.PRG')):
        sys.exit('gemlib0: no %s (py -I tools\\gemlibs.py demos)' % PROGS)
    os.makedirs(OUT, exist_ok=True)
    gout = os.path.join(gemx.OUT, 'gem')
    for name in ('lineatest', 'aesxtest', 'vdixtest'):
        gemx.program([os.path.join(REPO, 'tests', 'tos', name + '.c')], os.path.join(OUT, name),
                     ['-L' + gout, '-laes', '-lvdi', '-ltos'], flags=gemx.gem_flags())
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 125, gem=True)
    try:
        up = m.wait_for(r'^Gem-X INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('ls /System/GEM/lib/', timeout=30)
        check('libcflib, libwindom, libflydial, libgraphics in /System/GEM/lib',
              all('lib%s.so.0' % n in out for n in LIBS), out)
        base0.ssh('mkdir -p %s/windom' % T, timeout=30)
        ok = True
        for root, dirs, files in os.walk(PROGS):
            sub = os.path.relpath(root, PROGS).replace(os.sep, '/')
            for f in files:
                dst = T + ('' if sub == '.' else '/' + sub) + '/' + f
                ok = pim0.put(open(os.path.join(root, f), 'rb').read(), dst, '755' if f.endswith('.PRG') else '644') and ok
        check('the programs in ~/gemtests', ok)

        # CF-Lib
        log = start('CFDEMO.PRG')
        time.sleep(12)
        shot(m, 'cfdemo')
        m.keys('ctrl', 'a')
        time.sleep(8)
        shot(m, 'cfdemo-alert')
        m.keys('ret')
        time.sleep(2)
        m.keys('ctrl', 'q')
        e, text = ended(log)
        check("CFDEMO.PRG (CF-Lib's demo): its window, CF-Lib's alert, Control-Q ended it",
              e and 'failed' not in text, text[-500:])

        # WinDom's first tutorial: its window at the desktop's top left, its closer there
        log = start('TUT11.PRG')
        time.sleep(10)
        shot(m, 'windom')
        e = None
        for i, y in enumerate((30, 26, 34, 22, 38)):
            m.pointer(10, y, click='left')
            time.sleep(4)
            if i == 0:
                shot(m, 'windom-alert')
            m.keys('ret')
            e, text = ended(log, 8)
            if e:
                break
        check("TUT11.PRG (WinDom's first tutorial): its window, its closer, FormAlert, the end", e, text[-500:])

        # WinDom's demo
        log = start('windom/WDDEMO.PRG')
        time.sleep(15)
        shot(m, 'wddemo')
        m.keys('ctrl', 'q')
        time.sleep(8)
        shot(m, 'wddemo-quit')
        e, text = ended(log, 10)
        if not e:
            m.keys('ret')                           # a question first: its default
            e, text = ended(log, 20)
        check("WDDEMO.PRG (WinDom's demo): its menu bar and windows, Control-Q its Quit", e, text[-500:])

        # FlyDials, Pure C programs
        log = start('FLYTEST.PRG')
        time.sleep(15)
        shot(m, 'flytest')
        m.keys('ret')
        text = wait_log(log, r'^FLYTEST: first alert 1$', 30)
        time.sleep(5)
        m.keys('ret')
        text = wait_log(log, r'^FLYTEST done, 0$', 30)
        e, text = ended(log)
        check("FLYTEST.PRG (FlyDials, Pure C): its two alerts answered", e and re.search(r'^FLYTEST: first alert 1$', text, re.M)
              and re.search(r'^FLYTEST: second alert 0$', text, re.M) and re.search(r'^FLYTEST done, 0$', text, re.M),
              text[-500:])
        log = start('FLYSHOW.PRG')
        time.sleep(10)
        m.keys('ret')
        text = wait_log(log, r'^FLYSHOW: alert 2$', 30)
        time.sleep(6)
        shot(m, 'flyshow')
        m.keys('ret')
        e, text = ended(log)
        check("FLYSHOW.PRG (FlyDials): its alert, its dialog of FlyDials' own objects, OK",
              e and 'FLYSHOW: alert 2' in text and 'FLYSHOW: exit' in text and 'FLYSHOW done' in text, text[-500:])

        # BGI, a Turbo C program
        log = start('BGITEST.PRG')
        text = wait_log(log, r'^BGITEST: (.*), (\d+) by (\d+), 16 colours$', 60)
        time.sleep(8)
        shot(m, 'bgi')
        p = os.path.join(OUT, 'bgi.ppm')
        m.screendump(p)
        w, h, px = base0.ppm(p)
        os.remove(p)
        # its line "BGI on OpenTOS" at (20, 100) of its picture: FreeType's pixels, left of the green bar
        lit = sum(1 for x in range(200, 336) for y in range(250, 290) if px(x, y) != (0, 0, 0))
        m.keys('spc')
        e, text = ended(log)
        check("BGITEST.PRG (Turbo C's BGI over GEM): its picture and its text (%d points) in a window, getch's key "
              "ended it" % lit,
              e and re.search(r'^BGITEST: .*16 colours$', text, re.M) and 'BGITEST: key 32, done' in text and lit > 40,
              text[-500:])
        # tos.hyp coverage, natively: Line-A on GEM's screen; the AES's other dialects
        for name, tag in (('lineatest', 'LINEA'), ('aesxtest', 'AESX'), ('vdixtest', 'VDIX')):
            # the last GEM.PRG gives the display back to the console after its "ended": not over the next one's
            # (no pidof on the system: the processes' command lines; GEM[.]PRG not this shell's own)
            base0.ssh('for i in $(seq 50); do grep -qs "libexec/GEM[.]PRG" /proc/[0-9]*/cmdline || break; sleep 0.2; done',
                      timeout=30)
            time.sleep(2)
            pim0.put(open(os.path.join(OUT, name), 'rb').read(), '%s/%s' % (T, name), '755')
            log = '/tmp/%s.out' % name
            # Line-A and the VDI draw on a screen that is up: with a GEM program beside it (TUT11's window), as
            # with the Desktop.  (Alone under /X, a program without a window gets no frame of GEM.PRG's shown, not
            # even the desktop wind_init draws: GEM.PRG's follow-up)
            beside = './TUT11.PRG ' if name in ('lineatest', 'vdixtest') else ''
            base0.ssh('cd %s && (%s /X %s./%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (T, GEM, beside, name, log),
                      timeout=30)
            text = wait_log(log, r'^%s: (every check ok|FAILED)' % tag, 90)
            seen = True
            if name == 'vdixtest':
                time.sleep(1)
                shot(m, 'vdix')
                p = os.path.join(OUT, 'vdix.ppm')
                m.screendump(p)
                w, h, px = base0.ppm(p)
                os.remove(p)
                # on the screen itself: the orange bar (NVDI's RGB fill), the red EdDI bitmap copied over
                o, r = px(70, 60), px(270, 55)
                seen = o[0] > 200 and 100 < o[1] < 160 and o[2] < 60 and r[0] > 200 and r[1] < 60 and r[2] < 60
                check('vdixtest: its orange bar and red bitmap on the screen (%s, %s)' % (o, r), seen)
            if name == 'lineatest':
                time.sleep(1)
                shot(m, 'linea')
                p = os.path.join(OUT, 'linea.ppm')
                m.screendump(p)
                w, h, px = base0.ppm(p)
                os.remove(p)
                # on the screen itself: the red line's middle, the blue rectangle's (the ST palette's 0x700, 0x007)
                r, b = px(160, 60), px(160, 110)
                seen = r[0] > 150 and r[1] < 80 and r[2] < 80 and b[2] > 150 and b[0] < 80 and b[1] < 80
                check('lineatest: its red line and blue rectangle on the screen (%s, %s)' % (r, b), seen)
            if beside:
                time.sleep(6)                       # the test's own end; then TUT11's closer and its alert
                for y in (27, 30, 24, 34):
                    m.pointer(9, y, click='left')
                    time.sleep(3)
                    m.keys('ret')
                    if ended(log, 6)[0]:
                        break
            e, text = ended(log)
            open(os.path.join(OUT, name + '.out'), 'w', encoding='utf-8').write(text)
            failed = [l for l in text.splitlines() if 'FAILED' in l]
            n = len([l for l in text.splitlines() if l.startswith(tag + ':') and l.rstrip().endswith(' ok')])
            check('%s: %d checks, every one answered' % (name, n), e and not failed and n >= 8 and
                  '%s: every check ok' % tag in text, '\n'.join(failed) or text[-600:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gemlib0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gemlib0: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
