# web0.py - gate web0 (X10d): WPE WebKit in a GEM window (D20; the NetBSD edition's N12b gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web0.py [DISK]
#
# A copy of the base0 disk boots with a display.  tests/web/webwin.c is built against WPE WebKit and put in
# ~/web with tests/web/page.html; over SSH, as the gate person:
#   - GEM.PRG /X webwin with page.html: WPE WebKit 2.54's UI process, its web and network processes beside it,
#     the page drawn by Skia on the CPU into shared memory and shown in a GEM window by GemX's WPEPlatform
#     (gem/wpe, "gemx": the default display, a GIO module in /System/lib/wpe-platform-2.0/modules);
#   - the load finished, the page's title read back, its check() run by JavaScriptCore -- fib(20), Greek
#     upper-cased by ICU, Intl.Segmenter's Greek words, JSON;
#   - the web process in WebKit's sandbox (X14): started by bwrap, its own user, PID, network and UTS
#     namespaces (IPC shared, as WebKit does for WPE: dmix's shared memory), WebKit's seccomp filter; its root
#     holds /System and the links, no Applications, and of the home only WebKit's own folders (caches and
#     data): not the gate's ~/web;
#   - QEMU's screen: the window's work area holds the page (its gradient, the white card, the canvas's red),
#     the desktop around it untouched;
#   - the window closed by its closer: webwin ends, GEM.PRG /X with it.
# A screenshot of the window is kept in out\web0.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import gemx  # noqa: E402
import netsurf  # noqa: E402
import sysroot  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'web0')
GEM = '/System/GEM/libexec/GEM.PRG'
WEB = '/home/gate/web'
LOG = '/tmp/webwin.out'
# the web process's sandbox: its parent's command, its seccomp mode, its namespaces against the shell's, its root
SANDBOX = ("for p in /proc/[0-9]*; do grep -q WPEWebProcess $p/cmdline 2>/dev/null || continue; "
           "pp=$(awk '/^PPid:/ {print $2}' $p/status); echo PARENT $(tr '\\0' ' ' < /proc/$pp/cmdline | cut -c1-80); "
           "echo SECCOMP $(awk '/^Seccomp:/ {print $2}' $p/status); "
           "for n in user pid net ipc uts; do echo NS $n $(readlink $p/ns/$n) $(readlink /proc/$$/ns/$n); done; "
           "echo ROOT $(ls $p/root | tr '\\n' ' '); "
           "echo HOME $(cd $p/root/home/gate 2>/dev/null && ls -A | tr '\\n' ' '); "
           "ls -d $p/root/home/gate/web >/dev/null 2>&1 && echo WEBDIR seen || echo WEBDIR unseen; break; done")

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web0: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def webwin(out_dir):
    """tests/web/webwin.c against WPE WebKit (the sysroot's)"""
    inc = os.path.join(sysroot.SYSROOT, 'usr', 'include')
    return gemx.program([os.path.join(REPO, 'tests', 'web', 'webwin.c')], os.path.join(out_dir, 'webwin'),
                        ['-lWPEWebKit-2.0', '-lgobject-2.0', '-lglib-2.0'],
                        flags=['-I' + os.path.join(inc, 'wpe-webkit-2.0'), '-I' + os.path.join(inc, 'wpe-webkit-2.0', 'wpe-platform'),
                               '-I' + os.path.join(inc, 'libsoup-3.0')] + netsurf.gtk('--cflags'))   # (GLib's, GTK 3's flags)


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('web0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    exe = webwin(OUT)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 100, gem=True)

    def wait_for(pattern, secs=180):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = base0.ssh('cat %s' % LOG, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, 'webwin.out.log'), 'w', encoding='utf-8').write(text)
        return text

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s' % WEB, timeout=30)
        ok = gem0a.put(exe, 'web/webwin') and gem0a.put(os.path.join(REPO, 'tests', 'web', 'page.html'), 'web/page.html')
        check('INIT ready, SSH; webwin and page.html in ~/web', up and ok)
        base0.ssh('cd /tmp; (%s /X %s/webwin +file://%s/page.html +600 +640 +420 > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, WEB, WEB, LOG), timeout=30)
        text = wait_for(r'^WEBWIN (js|load failed)')
        check("webwin: the default display is GemX's platform (gem/wpe, a GIO module)",
              re.search(r'^WEBWIN display WPEDisplayGemx', text, re.M), text[-600:])
        check('the page loaded (web and network processes), its title read back',
              re.search(r'^WEBWIN loaded file://', text, re.M) and re.search(r"^WEBWIN title GemX's web$", text, re.M),
              text[-600:])
        check('JavaScriptCore: fib(20), Greek upper case and words (ICU), JSON',
              re.search(r'^WEBWIN js 6765 ΚΑΛΗΜΕΡΑ 2 \{"ok":true\}$', text, re.M), text[-600:])
        r, sb = base0.ssh(SANDBOX, timeout=30)
        open(os.path.join(OUT, 'sandbox.log'), 'w', encoding='utf-8').write(sb)
        ns = re.findall(r'^NS (\w+) (\S+) (\S+)$', sb, re.M)
        apart = sorted(n for n, theirs, ours in ns if theirs != ours)
        check('the web process in the sandbox: started by bwrap, its own %s namespaces, seccomp mode %s'
              % ('/'.join(apart) or 'no', (re.findall(r'^SECCOMP (\d+)', sb, re.M) or ['?'])[0]),
              re.search(r'^PARENT \S*bwrap ', sb, re.M) and apart == ['net', 'pid', 'user', 'uts']
              and re.search(r'^SECCOMP 2$', sb, re.M), sb[-600:])
        root = (re.findall(r'^ROOT (.*)$', sb, re.M) or [''])[0].split()
        home = (re.findall(r'^HOME ?(.*)$', sb, re.M) or [''])[0].split()
        check("the sandbox's root: /System and the links, no Applications (%s); of the home only %s, ~/web unseen"
              % (' '.join(root), ' '.join(home) or 'nothing'),
              'System' in root and 'usr' in root and 'etc' in root and 'Applications' not in root
              and set(home) <= {'.cache', '.local', '.config'} and re.search(r'^WEBDIR unseen$', sb, re.M), sb[-400:])
        time.sleep(6 * base0.SLOW)
        m.pointer(1000, 740)
        time.sleep(0.5)
        ppm = os.path.join(OUT, 'webwin.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'webwin.png'))
        w, h, at = base0.ppm(ppm)
        cx, cy = w // 2, h // 2                 # webwin asks for a 640x420 work area, centred on the desk
        white = red = light = 0
        for y in range(cy - 200, cy + 200, 3):
            for x in range(cx - 310, cx + 310, 3):
                r, g, b = at(x, y)
                if r > 245 and g > 245 and b > 245:
                    white += 1
                elif r > 180 and g < 120 and b < 100:
                    red += 1
                elif r > 200 and g > 200 and b > 200:
                    light += 1
        check('the window holds the page: its card (%d), the canvas\'s red (%d), the gradient (%d)' % (white, red, light),
              white > 300 and red > 100 and light > 3000)
        desk = at(20, h - 20)
        check('the desktop around the window untouched',
              desk == at(20, 60) and desk == at(w - 20, 60) and desk == at(w // 2, h - 20))
        top = next((y for y in range(30, cy) if at(cx, y) != desk), 30)
        left = next((x for x in range(0, cx) if at(x, cy) != desk), 0)
        m.pointer(left + 9, top + 9, click='left')
        text = wait_for(r'^GEM: ended', secs=60)
        check('the closer clicked: webwin ended, GEM.PRG /X with it', re.search(r'^GEM: ended', text, re.M), text[-400:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('web0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('web0: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
