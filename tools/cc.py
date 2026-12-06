"""cc.py - compiling and linking for GemX's builds that are not a package's own (AbiWord, mail, NetSurf's core, Turbo
Vision, WPE's module, libpim): the target's compilers from tools/pkg.py's environment

    compile_all(items, objdir)      items (source, flags): each an object in OBJDIR, C or C++ by its extension, eight
                                    at a time; an object newer than its source kept
    link(args, what)                the C++ driver with LDFLAGS and ARGS

(X22: from tools/nappgui.py, which NAppGUI's going took with it.)

SPDX-License-Identifier: GPL-2.0-or-later
"""
import concurrent.futures, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pkg  # noqa: E402


def die(msg):
    sys.exit('cc: ' + msg)


def compile_all(items, objdir):
    """items: (source, flags); C++ by its extension.  Each object once, newer than its source."""
    env = pkg.tool_env()
    os.makedirs(objdir, exist_ok=True)

    def one(it):
        s, fl = it
        # its folder and name, and a short hash of its whole path: the same name in two libraries
        # (NetSurf's utils/errors.c) two objects
        tag = hashlib.sha1(os.path.abspath(s).encode()).hexdigest()[:6]
        o = os.path.join(objdir, os.path.basename(os.path.dirname(s)) + '_' + os.path.basename(s).rsplit('.', 1)[0] +
                         '_' + tag + '.o')
        cxx = s.endswith(('.cpp', '.cxx'))
        if os.path.exists(o) and os.path.getmtime(o) > os.path.getmtime(s):
            return o, ''
        if cxx:                             # (a C standard in shared flags: GEM's gem_flags)
            fl = [f for f in fl if not f.startswith(('-std=gnu1', '-std=c1', '-std=gnu9', '-std=c9'))]
        cmd = env['CXX' if cxx else 'CC'].split() + env['CXXFLAGS' if cxx else 'CFLAGS'].split() + \
            (['-std=c++17'] if cxx else ['-std=gnu11']) + fl + ['-c', s, '-o', o]
        exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
        r = subprocess.run([exe] + cmd[1:], env=env, capture_output=True, text=True)
        return (o, '') if r.returncode == 0 else (s, r.stderr)
    objs = []
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        for o, err in ex.map(one, items):
            if err:
                die('%s:\n%s' % (o, err[-2500:]))
            objs.append(o)
    return objs


def link(args, what):
    env = pkg.tool_env()
    cmd = env['CXX'].split()
    exe = shutil.which(cmd[0], path=env['PATH']) or cmd[0]
    r = subprocess.run([exe] + cmd[1:] + env['LDFLAGS'].split() + args, env=env, capture_output=True, text=True)
    if r.returncode:
        die('%s: the link failed:\n%s' % (what, r.stderr[-3000:]))
