# app0.py - gate app0 (X8b): applications installed in /Applications, from the shell (appinst; the NetBSD edition's N9b)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app0.py [DISK]
#
# On Windows, tests/gem/axfhello.c's program is made into the gate's applications (bundles(), tools/mkaxf.py
# signing them with the gates' key, claudelocal\gemx\keys\axf-gate.pem, never in the repository): HELLO.AXF
# signed (an old 8.3 name), a second HELLO.AXF signed and then one of its files changed, PLAIN.AXF not
# signed, "My big application.axf" signed (a long name, spaces, mixed case: its program "My big
# application.prg"), and "My big program.prg" alone (no bundle).  A copy of the base0 disk boots under
# QEMU; as the gate person (an admin), over SSH, with the gates' public key in ~/.config/gemx/keys, each
# copied to /tmp/app; /Applications is root's (D22, D26: the overlay's upper half on Data), so appinst
# passes each install and removal to admind with the gate person's password:
#   - appinst HELLO.AXF: signed by a trusted key (OpenSSL's ECDSA over p256.py's signature): installed as
#     /Applications/HELLO.AXF, its program executable and run;
#   - the changed HELLO.AXF with -y: its files do not match its signature, refused (12), the old one kept;
#   - appinst PLAIN.AXF without a terminal: not signed, refused (10); with -y installed;
#   - HELLO.AXF again: there already (1); -y replaces it, no NEW or OLD left;
#   - "My big application.axf": installed under its own name, its program run by its path;
#   - "My big program.prg" with -y: becomes "My big program.axf/My big program.prg", run;
#   - appinst -r "My big application": gone; appinst -r HELLO: into the Trash; again: none (8);
#   - the system's applications (/Applications' lower half, /System/GEM/Applications) are still there.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import mkdisk  # noqa: E402
import mkaxf  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app0')
PW = mkdisk.GATE_PASSWORD
BIG_APP = 'My big application'
BIG_PRG = 'My big program'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app0: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-500:]) if detail and not ok else ''))
    sys.stdout.flush()


def put(data, remote, mode=0o644):
    """data into the guest's file remote (spaces allowed), as the gate person"""
    q = "'%s'" % remote
    r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                        '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                        '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                        'gate@127.0.0.1', 'mkdir -p "$(dirname %s)" && cat > %s && chmod %o %s' % (q, q, mode, q)],
                       input=data, capture_output=True)
    return r.returncode == 0


def bundle(prog, where, stem, name, signed=True, change=False, prg_type='.PRG', inf_type='.INF'):
    """the folder where/STEM.axf-or-.AXF: STEM.PRG (the program), STEM.INF, RESOURCE/README.TXT, SIGN/ if signed"""
    files = {stem + prg_type: open(prog, 'rb').read(),
             stem + inf_type: ('id = org.gemx.gate.%s\nname = %s\nversion = 1.0\nkind = console\n'
                               % (re.sub(r'\W', '', stem.lower()), name)).encode('utf-8'),
             'RESOURCE/README.TXT': b"The app0 gate's application.\n"}
    if signed:
        files = mkaxf.sign(files, mkaxf.load_key(None))
    if change:
        files['RESOURCE/README.TXT'] = b'Changed after signing.\n'     # its hash no longer the MANIFEST's
    if os.path.isdir(where):
        shutil.rmtree(where)
    mkaxf.write_dir(files, where)
    return files


def bundles(prog):
    """the gate's applications: {name on the guest: {path in it: bytes}} ('' a program on its own)"""
    top = os.path.join(OUT, 'app')
    return {'HELLO.AXF': bundle(prog, os.path.join(top, 'HELLO.AXF'), 'HELLO', 'Hello'),
            'bad/HELLO.AXF': bundle(prog, os.path.join(top, 'bad', 'HELLO.AXF'), 'HELLO', 'Hello', change=True),
            'PLAIN.AXF': bundle(prog, os.path.join(top, 'PLAIN.AXF'), 'PLAIN', 'Plain', signed=False),
            BIG_APP + '.axf': bundle(prog, os.path.join(top, BIG_APP + '.axf'), BIG_APP, BIG_APP,
                                     prg_type='.prg', inf_type='.inf'),
            BIG_PRG + '.prg': {'': open(prog, 'rb').read()}}


def send(apps, dest='/tmp/app'):
    ok = True
    for name, files in apps.items():
        for rel, data in files.items():
            path = '%s/%s' % (dest, name) + ('/' + rel if rel else '')
            ok &= put(data, path, 0o755 if not rel or rel.lower().endswith('.prg') else 0o644)
    return ok


def appinst(args):
    """appinst ARGS as the gate person, admind doing it (the password the input's first line): (code, output)"""
    r, out = base0.ssh('echo %s | appinst -A gate %s; echo "rc=$?"' % (PW, args), timeout=120)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    prog = gemx.program([os.path.join(REPO, 'tests', 'gem', 'axfhello.c')], os.path.join(OUT, 'axfhello'))
    apps = bundles(prog)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 29)
    A = '/Applications'
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        pub = open(os.path.splitext(mkaxf.gate_key())[0] + '.pub', 'rb').read()
        check("the gates' key in ~/.config/gemx/keys, the applications in /tmp/app",
              put(pub, '/home/gate/.config/gemx/keys/GATE.PEM') and send(apps))

        code, out = appinst('-q /tmp/app/HELLO.AXF')
        check('HELLO.AXF: signed by a trusted key, installed as /Applications/HELLO.AXF (an 8.3 name kept)',
              code == 0 and A + '/HELLO.AXF installed' in out, out)
        r, out = base0.ssh('ls -l %s/HELLO.AXF/HELLO.PRG; %s/HELLO.AXF/HELLO.PRG' % (A, A), timeout=30)
        check('its program executable, and run', '-rwxr-xr-x' in out and
              'AXFHELLO: running as %s/HELLO.AXF/HELLO.PRG' % A in out, out)
        r, out = base0.ssh('ls %s/HELLO.AXF %s/HELLO.AXF/SIGN' % (A, A), timeout=30)
        check('the bundle whole, SIGN/ kept', 'MANIFEST.SIG' in out and 'HELLO.INF' in out and 'RESOURCE' in out, out)

        code, out = appinst('-y -q /tmp/app/bad/HELLO.AXF')      # -y: a mismatch is refused all the same
        r, ls = base0.ssh('ls %s; cat %s/HELLO.AXF/RESOURCE/README.TXT' % (A, A), timeout=30)
        check('a changed HELLO.AXF: its files do not match its signature, refused even with -y; the old one stays',
              code == 12 and 'do not match' in out and 'README.TXT' in out and 'NEW' not in ls and
              "The app0 gate's application." in ls, out + ls)

        code, out = appinst('-q /tmp/app/PLAIN.AXF')
        check('PLAIN.AXF without a terminal: not signed, refused', code == 10 and 'not signed' in out, out)
        code, out = appinst('-y -q /tmp/app/PLAIN.AXF')
        check('PLAIN.AXF with -y: installed', code == 0 and A + '/PLAIN.AXF installed' in out, out)

        code, out = appinst('-q /tmp/app/HELLO.AXF')
        check('HELLO.AXF again: there already, nothing done', code == 1 and 'installed already' in out, out)
        code, out = appinst('-y -q /tmp/app/HELLO.AXF')
        r, ls = base0.ssh('ls %s' % A, timeout=30)
        check('with -y: replaced, no NEW or OLD left', code == 0 and 'NEW' not in ls and 'OLD' not in ls, out + ls)

        code, out = appinst("-q '/tmp/app/%s.axf'" % BIG_APP)
        r, run = base0.ssh("ls '%s/%s.axf'; '%s/%s.axf/%s.prg'" % (A, BIG_APP, A, BIG_APP, BIG_APP), timeout=30)
        check('"%s.axf": signed, installed under its own long name, its program run' % BIG_APP,
              code == 0 and '%s/%s.axf installed' % (A, BIG_APP) in out and
              'AXFHELLO: running as %s/%s.axf/%s.prg' % (A, BIG_APP, BIG_APP) in run and '%s.inf' % BIG_APP in run,
              out + run)
        code, out = appinst("-y -q '/tmp/app/%s.prg'" % BIG_PRG)
        r, run = base0.ssh("'%s/%s.axf/%s.prg'" % (A, BIG_PRG, BIG_PRG), timeout=30)
        check('"%s.prg" on its own: installed as "%s.axf/%s.prg", run' % (BIG_PRG, BIG_PRG, BIG_PRG),
              code == 0 and '%s/%s.axf installed' % (A, BIG_PRG) in out and
              'AXFHELLO: running as %s/%s.axf/%s.prg' % (A, BIG_PRG, BIG_PRG) in run, out + run)
        code, out = appinst("-r -q '%s'" % BIG_APP)
        r, ls = base0.ssh('ls %s' % A, timeout=30)
        check('appinst -r "%s": gone, "%s.axf" stays' % (BIG_APP, BIG_PRG),
              code == 0 and BIG_APP not in ls and BIG_PRG + '.axf' in ls, out + ls)

        code, out = appinst('-r -q HELLO')
        r, ls = base0.ssh('ls %s' % A, timeout=30)
        check("appinst -r HELLO: gone from /Applications (admind's, into root's Trash)",
              code == 0 and 'HELLO.AXF' not in ls and 'moved into the Trash' in out, out + ls)
        code, out = appinst('-r -q HELLO')
        check('appinst -r HELLO again: no such application', code == 8, out)
        r, ls = base0.ssh('ls %s /System/GEM/Applications' % A, timeout=30)
        sys_apps = [l for l in ls.split('/System/GEM/Applications:')[-1].split() if l.endswith('.axf')]
        check("the system's applications still in /Applications (%d)" % len(sys_apps),
              sys_apps and all(a in ls.split('/System/GEM/Applications:')[0] for a in sys_apps), ls)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
