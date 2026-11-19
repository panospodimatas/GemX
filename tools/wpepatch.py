# wpepatch.py - a new recipes\wpe patch put into the unpacked WebKit at once (X10c)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\wpepatch.py PATCH...      the patches of one recipe, recipes\NAME\*.patch (X14: Mesa's too)
#
# WebKit's source (out of tools/pkg.py's unpack) takes many minutes to unpack again, and its build folder is kept
# between runs.  A patch added to recipes\wpe is applied here with Git's patch (busybox's skips a hunk it cannot
# place without a word), checked by a reverse dry run, and the unpack's stamp made anew for the patches as they
# are now -- so the next build goes on, with only the patched files compiled again.
import hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pkg  # noqa: E402

PATCH = r'C:\Program Files\Git\usr\bin\patch.exe'


def main(argv):
    names = set(os.path.basename(os.path.dirname(os.path.abspath(p))) for p in argv)
    if len(names) != 1:
        sys.exit('wpepatch: the patches of one recipe at a time (%s)' % ', '.join(sorted(names)))
    name = names.pop()
    top = os.path.join(pkg.SRC, name)
    for p in argv:
        data = open(p, 'rb').read()
        r = subprocess.run([PATCH, '-p1', '-s', '-N'], input=data, cwd=top)
        if r.returncode or subprocess.run([PATCH, '-p1', '-R', '--dry-run', '-s'], input=data, cwd=top).returncode:
            sys.exit('wpepatch: %s did not apply whole' % p)
        print('wpepatch: %s applied' % os.path.basename(p))
    d = os.path.join(pkg.REPO, 'recipes', name)
    h = hashlib.sha256(open(pkg.pin(name), 'rb').read(1 << 20))
    for p in sorted(os.path.join(d, f) for f in os.listdir(d) if f.endswith('.patch')):
        h.update(open(p, 'rb').read())
    for f in os.listdir(top):
        if f.startswith('.gemx-'):
            os.remove(os.path.join(top, f))
    open(os.path.join(top, '.gemx-' + h.hexdigest()[:16]), 'w').close()


if __name__ == '__main__':
    main(sys.argv[1:])
