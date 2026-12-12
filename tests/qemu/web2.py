# web2.py - gate web2 (X10e): JavaScriptCore's JIT and WebAssembly in WPE WebKit (the NetBSD edition's N12b4 gate on Linux)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web2.py [DISK]
#
# A copy of the base0 disk boots with a display; over SSH, as the gate person, GEM.PRG /X webwin with
# tests/web/jit.html:
#   - its hot loop and its WebAssembly module's calls give the right results; the loop compiled by the
#     baseline JIT, DFG and FTL (JSC_reportCompileTimes);
#   - the web process's JIT pool is two views of one memfd (X14, JavaScriptCore's separated W^X heap): the code
#     view read-execute (1 GB on x86-64, 512 MB on arm64), the second view read-write, as large; no mapping in the web process
#     both writable and executable;
#   - the same page with the JIT off (JSC_useJIT=false): the same results, the JIT's time well under the
#     interpreter's (timed in a run without the compile reports), no JIT pool in the web process.
# (The NetBSD edition's gate checked the same two views under PaX MPROTECT.)  WebKit's own allocator, libpas, since X14: the
# JIT about 1.8 times the interpreter's speed (1.6 on musl's malloc).  A screenshot in out\web2.
# On 32-bit ARM (X18, D37) JavaScriptCore has no JIT by default (upstream's: jitEnabledByDefault() is 64-bit only)
# and no WebAssembly: the page's loop in the interpreter, its result right, no compile reports, no JIT pool and no
# mapping both writable and executable; the JIT-off and timing runs would be the same run there and are left out.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import web0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'web2')
GEM = '/System/GEM/libexec/GEM.PRG'
WEB = '/home/gate/web'
JIT = base0.ARCH != 'arm'               # (32-bit ARM: the interpreter alone, X18)
RESULT = r'^WEBWIN js JIT 999718 ms (\d+) wasm %s$' % ('1783293664' if JIT else 'none')
LIMIT = (12 if JIT else 40) * base0.SLOW  # webwin's limit after its 60 s (the interpreter under TCG took 86 s, X18)
# the web process's anonymous executable mappings, in MB: "addr-addr perms off dev inode" with no path
# the web process's executable mappings and the JIT's memfd views: "MAP perms start end path"
MAPS = ("for p in /proc/[0-9]*; do grep -q WPEWebProcess $p/cmdline 2>/dev/null || continue; "
        "awk '$2 ~ /x/ || $6 ~ /jsc-jit/ {split($1, a, \"-\"); print \"MAP\", $2, a[1], a[2], $6} {print \"ALL\", $0}' "
        "$p/maps; break; done")

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web2: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def views(text):
    """the JIT's memfd views, in MB, by their permissions: {'r-xs': 1023, 'rw-s': 1023} (X14)"""
    return dict((perms, (int(b, 16) - int(a, 16)) >> 20) for perms, a, b in
                re.findall(r'^MAP (\S+) ([0-9a-f]+) ([0-9a-f]+) /memfd:jsc-jit', text, re.M))


def wx(text):
    """the web process's mappings both writable and executable"""
    return [ln for ln in text.splitlines() if re.match(r'^MAP \S*w\S*x', ln)]


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('web2: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    exe = web0.webwin(OUT)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 102, gem=True)

    def wait_for(log, pattern, secs=180):
        text = ''
        for _ in range(secs * base0.SLOW):
            text = base0.ssh('cat %s' % log, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
        return text

    def run(name, env):
        log = '/tmp/%s.out' % name
        base0.ssh('cd /tmp; (env %s %s /X %s/webwin +file://%s/jit.html +%d +640 +420 > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (env, GEM, WEB, WEB, LIMIT, log), timeout=30)   # (TCG: webwin's limit 60 s + that)
        text = wait_for(log, r'^WEBWIN (js|load failed)')
        maps = base0.ssh(MAPS, timeout=30)[1]
        open(os.path.join(OUT, name + '-maps.log'), 'w', encoding='utf-8').write(maps)
        r = re.search(RESULT, text, re.M)
        return log, text, maps, int(r.group(1)) if r else None

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s' % WEB, timeout=30)
        ok = gem0a.put(exe, 'web/webwin') and gem0a.put(os.path.join(REPO, 'tests', 'web', 'jit.html'), 'web/jit.html')
        check('INIT ready, SSH; webwin and jit.html in ~/web', up and ok)

        log, text, maps, jit_ms = run('jit', 'JSC_reportCompileTimes=true')
        tiers = set(re.findall(r'^Optimized work#.*? using (\w+) with ', text, re.M))
        if not JIT:
            check("the page in the interpreter: the loop's result, no WebAssembly (%s ms)" % jit_ms,
                  jit_ms is not None, text[-600:])
            check('nothing compiled: no JIT on 32-bit ARM (%s)' % (', '.join(sorted(tiers)) or 'no tiers'),
                  not tiers, text[-800:])
            check('no JIT pool in the web process (%s)' % (views(maps) or 'no views'), maps and not views(maps),
                  maps[-500:])
        else:
            check("the page with the JIT: the loop's and WebAssembly's results (%s ms)" % jit_ms, jit_ms is not None,
                  text[-600:])
            check('the loop compiled by the baseline JIT, DFG and FTL (%s)' % ', '.join(sorted(tiers)),
                  'Baseline' in tiers and 'DFG' in tiers and any(t.startswith('FTL') for t in tiers), text[-800:])
            v = views(maps)
            check("the JIT's pool: two views of one memfd, read-execute (%s MB) and read-write (%s MB)"
                  % (v.get('r-xs'), v.get('rw-s')), v.get('r-xs', 0) >= 500 and v.get('rw-s') == v.get('r-xs'),
                  maps[-500:])
        check('no mapping in the web process both writable and executable (%d)' % len(wx(maps)), maps and not wx(maps),
              '\n'.join(wx(maps))[-500:])
        time.sleep(3 * base0.SLOW)
        m.pointer(1000, 740)
        ppm = os.path.join(OUT, 'jit.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'jit.png'))
        wait_for(log, r'^GEM: ended', secs=LIMIT + 60)
        if JIT:
            # the JIT's time without the compile reports (they are written as the loop runs)
            log, text, _, jit_ms = run('jit-time', 'JSC_useJIT=true')
            wait_for(log, r'^GEM: ended', secs=60)

            log, text, maps, int_ms = run('nojit', 'JSC_useJIT=false')
            check('the page with the JIT off: the same results (%s ms)' % int_ms, int_ms is not None, text[-600:])
            # (the NetBSD edition saw 3 times; GemX's WebKit on musl's malloc 1.6 times, on libpas (X14) 1.8; on the
            # new PC (2026-12-12) 1.37-1.40, both runs twice as fast, the interpreter more: so 1.25, the user's)
            check("the JIT well ahead of the interpreter (%s ms against %s ms)" % (jit_ms, int_ms),
                  jit_ms is not None and int_ms is not None and jit_ms * 1.25 <= int_ms)
            check("with the JIT off, no JIT pool in the web process (%s)" % (views(maps) or 'no views'),
                  not views(maps), maps[-500:])
            wait_for(log, r'^GEM: ended', secs=60)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('web2: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('web2: PASSED (a screenshot in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
