# rename-gemx.py - the project's one name, GemX (user, 2026-11-20); repeatable on any branch
"""GemX everywhere: "I want GemX everywhere. Also rename previous names like GemBSD, openTos etc.
everywhere. Rename NetCon as EmuCon." (the user, 2026-11-20)

What this does, in a checkout's tracked text files and paths (byte for byte otherwise):
  Gem-X, GEM-X                  GemX, GEMX (on-disk names too: GemX-A/-B/-Data/-Swap, "GemX update 1",
                                the ST note "GemX", policy_name=GemX)
  NetCon, NETCON, netcon        EmuCon, EMUCON, emucon
  OpenTOS, OPENTOS, opentos     GemX, GEMX, gemx       (identifiers, file names, folders; __OPENTOS__ -> __GEMX__)
  GemBSD, GEMBSD, gembsd        GemX, GEMX, gemx
then the few strings whose lengths are written next to them.  History lines that name the older editions
are reworded by hand first ("the NetBSD edition", "the bare-metal edition"); whatever is left is an
identifier or a name the user sees, and becomes GemX.
Usage: py -I tools\\rename-gemx.py REPO [--apply]   (without --apply: what it would change)
"""
import os, re, subprocess, sys

SELF = 'tools/rename-gemx.py'
WORDS = [('Gem-X', 'GemX'), ('GEM-X', 'GEMX'),
         ('NetCon', 'EmuCon'), ('NETCON', 'EMUCON'), ('netcon', 'emucon'),
         ('OpenTOS', 'GemX'), ('OPENTOS', 'GEMX'), ('opentos', 'gemx'),
         ('GemBSD', 'GemX'), ('GEMBSD', 'GEMX'), ('gembsd', 'gemx')]
OLD = re.compile('|'.join(re.escape(o) for o, _ in WORDS))
NEW = dict(WORDS)
# names that would clash as plain gemx: gemlib already has <gemx.h>.  libtos's system header becomes
# <gemxsys.h>; CF-Lib's and WinDom's forced headers gemxlib.h.  Applied before WORDS.
FIRST = [(r"os\.path\.join\((cf|wd), 'opentos\.h'\)", r"os.path.join(\1, 'gemxlib.h')"),
         (r'D86\): opentos\.h, forced', 'D86): gemxlib.h, forced'),
         (r'(?<![\w/])opentos\.h\b', 'gemxsys.h'), (r'\bOPENTOS_H\b', 'GEMXSYS_H')]
FIRST_PATHS = {'third_party/cflib/opentos.h': 'third_party/cflib/gemxlib.h',
               'third_party/windom/opentos.h': 'third_party/windom/gemxlib.h',
               'lib/tos/include/opentos.h': 'lib/tos/include/gemxsys.h'}


def rename_text(text):
    for a, b in FIRST:
        text = re.sub(a, b, text)
    return OLD.subn(lambda m: NEW[m.group(0)], text)
# lengths that change with the name: (file, old text after the rename, new text)
FIXUPS = [
    ('lib/st/stnote.S', '.long\t6\t\t\t/* the name\'s size, with its NUL */',
     '.long\t5\t\t\t/* the name\'s size, with its NUL */'),
    ('lib/tos/global.c', 'n->n_namesz == 6 && !memcmp(name, "GemX", 6)', 'n->n_namesz == 5 && !memcmp(name, "GemX", 5)'),
    ('init/mediad.c', '"PARTNAME=GemX-", 15', '"PARTNAME=GemX-", 14'),
    ('init/update.c', '"GemX update 1\\n", 15', '"GemX update 1\\n", 14'),
    # one macro where there were two
    (None, '!defined(__GEMX__) && !defined(__GEMX__)', '!defined(__GEMX__)'),
]


def git(repo, *a):
    return subprocess.run(['git', '-C', repo] + list(a), capture_output=True, text=True, check=True).stdout


def main():
    repo, apply = sys.argv[1], '--apply' in sys.argv
    # paths first
    moved = 0
    for f in git(repo, 'ls-files').splitlines():
        if f != SELF and OLD.search(f):
            to = FIRST_PATHS.get(f) or OLD.sub(lambda m: NEW[m.group(0)], f)
            moved += 1
            print('move %s -> %s' % (f, to))
            if apply:
                os.makedirs(os.path.dirname(os.path.join(repo, to)) or '.', exist_ok=True)
                git(repo, 'mv', f, to)
    # then the text
    args = ['grep', '-lI']
    for o, _ in WORDS:
        args += ['-e', o]
    files = [f for f in git(repo, *args).splitlines() if f != SELF]
    changed = n = 0
    for f in files:
        p = os.path.join(repo, f)
        text = open(p, 'rb').read().decode('latin-1')     # byte for byte: the change is ASCII only
        new, k = rename_text(text)
        for path, a, b in FIXUPS:
            if path in (None, f):
                new = new.replace(a, b)
        if new != text:
            changed += 1
            n += k
            if apply:
                open(p, 'wb').write(new.encode('latin-1'))
    # the fix-ups must all have found their text
    if apply:
        for path, a, b in FIXUPS:
            if path and b not in open(os.path.join(repo, path), 'rb').read().decode('latin-1'):
                sys.exit('rename-gemx: %s: "%s" not found' % (path, a))
        left = subprocess.run(['git', '-C', repo, 'grep', '-nI'] + sum((['-e', o] for o, _ in WORDS), []) +
                              ['--', '.', ':!' + SELF], capture_output=True, text=True).stdout
        if left:
            sys.exit('rename-gemx: old names left:\n' + left[:4000])
    print('%d paths moved, %d files with %d names changed' % (moved, changed, n))


main()
