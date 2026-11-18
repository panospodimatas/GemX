# web2.py - gate web2 (X10e): JavaScriptCore's JIT and WebAssembly in WPE WebKit (GemBSD's N12b4 gate on Linux)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\web2.py [DISK]
#
# A copy of the base0 disk boots with a display; over SSH, as the gate person, GEM.PRG /X webwin with
# tests/web/jit.html:
#   - its hot loop and its WebAssembly module's calls give the right results; the loop compiled by the
#     baseline JIT, DFG and FTL (JSC_reportCompileTimes);
#   - the web process has the JIT's pool (1 GB, anonymous, writable and executable: Linux's way for it);
#   - the same page with the JIT off (JSC_useJIT=false): the same results, the JIT's time well under the
#     interpreter's (timed in a run without the compile reports), no JIT pool in the web process.
# GemBSD's gate also checked PaX MPROTECT's two views of the pool; Gem-X has no kernel W^X for programs (X8's
# decision: W^X kept at build time), so JavaScriptCore maps its pool as Linux lets it.  A screenshot in out\web2.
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
RESULT = r'^WEBWIN js JIT 999718 ms (\d+) wasm 1783293664$'
# the web process's anonymous executable mappings, in MB: "addr-addr perms off dev inode" with no path
ANON_X = ("for p in /proc/[0-9]*; do grep -q WPEWebProcess $p/cmdline 2>/dev/null || continue; "
          "awk '$2 ~ /x/ && NF == 5 {split($1, a, \"-\"); print \"ANONX\", $2, a[1], a[2]}' $p/maps; break; done")

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('web2: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def pool_mb(text):
    """the largest anonymous executable mapping, in MB: JavaScriptCore's JIT pool (1 GB on x86-64)"""
    return max([(int(b, 16) - int(a, 16)) >> 20 for _, a, b in re.findall(r'^ANONX (\S+) ([0-9a-f]+) ([0-9a-f]+)$', text, re.M)]
               or [0])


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
                  % (env, GEM, WEB, WEB, 12 * base0.SLOW, log), timeout=30)   # (TCG: webwin's limit 60 s + that)
        text = wait_for(log, r'^WEBWIN (js|load failed)')
        maps = base0.ssh(ANON_X, timeout=30)[1]
        open(os.path.join(OUT, name + '-maps.log'), 'w', encoding='utf-8').write(maps)
        r = re.search(RESULT, text, re.M)
        return log, text, maps, int(r.group(1)) if r else None

    try:
        up = m.wait_for(r'^Gem-X INIT: ready$', 120) and base0.ssh_ready()
        base0.ssh('mkdir -p %s' % WEB, timeout=30)
        ok = gem0a.put(exe, 'web/webwin') and gem0a.put(os.path.join(REPO, 'tests', 'web', 'jit.html'), 'web/jit.html')
        check('INIT ready, SSH; webwin and jit.html in ~/web', up and ok)

        log, text, maps, jit_ms = run('jit', 'JSC_reportCompileTimes=true')
        check("the page with the JIT: the loop's and WebAssembly's results (%s ms)" % jit_ms, jit_ms is not None,
              text[-600:])
        tiers = set(re.findall(r'^Optimized work#.*? using (\w+) with ', text, re.M))
        check('the loop compiled by the baseline JIT, DFG and FTL (%s)' % ', '.join(sorted(tiers)),
              'Baseline' in tiers and 'DFG' in tiers and any(t.startswith('FTL') for t in tiers), text[-800:])
        jit_pool = pool_mb(maps)
        check("the web process has the JIT's pool (%d MB, anonymous and executable)" % jit_pool, jit_pool >= 512,
              maps[-500:])
        time.sleep(3 * base0.SLOW)
        m.pointer(1000, 740)
        ppm = os.path.join(OUT, 'jit.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'jit.png'))
        wait_for(log, r'^GEM: ended', secs=60)
        # the JIT's time without the compile reports (they are written as the loop runs)
        log, text, _, jit_ms = run('jit-time', 'JSC_useJIT=true')
        wait_for(log, r'^GEM: ended', secs=60)

        log, text, maps, int_ms = run('nojit', 'JSC_useJIT=false')
        check('the page with the JIT off: the same results (%s ms)' % int_ms, int_ms is not None, text[-600:])
        # (GemBSD saw 3 times; Gem-X's WebKit runs on musl's malloc for now, USE_SYSTEM_MALLOC: libpas owed)
        check("the JIT well ahead of the interpreter (%s ms against %s ms)" % (jit_ms, int_ms),
              jit_ms is not None and int_ms is not None and jit_ms * 1.4 <= int_ms)
        check('with the JIT off, no JIT pool in the web process (largest executable mapping %d MB)' % pool_mb(maps),
              pool_mb(maps) < 512, maps[-500:])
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
