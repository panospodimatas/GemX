#!/usr/bin/env python3
"""
msgpo.py - a GemX program's words: its English .msg pack and one gettext
.po per language, the .po the source (D19, N8d: every translation a .po,
once)

    py -I tools/msgpo.py po RESDIR LL OUT.po      a language's pack as a .po
    py -I tools/msgpo.py packs RESDIR PODIR OUT   the packs as NAppGUI's nrc took them

(No build runs it since X22: AESXCL reads an application's strings.msg and po/LL.po as they
are, tools/axapps.py.  "po" still turns a hand-written pack into its .po.)

A program's res/res_NAME/strings.msg is its English, the default pack:
"KEY  text" lines, /* comments */.  apps/NAME/po/LL.po holds a language:
msgid the program's key (TXT_NOTEPAD), msgstr its translation, the English
as the "#." comment translators' tools show (the bare-metal edition's msg2po.py's form).
The key stays when the English is reworded; two equal English words that
want different translations are two keys.  A .msg's \\n is a line's end.

"packs" makes OUT/res_NAME for the build: RESDIR's files, and LL/strings.msg
from each PODIR/LL.po, every key: its translation, or the English where
the .po has none (what the program would take from the default pack; the build
fails a language with a gap, WITH_WARNINGS).  The language folder is the language alone,
"el": the program asks for LANG's language (el_GR.UTF-8: "el").
"po" turns a pack someone wrote by hand (RESDIR/LL_cc/strings.msg) into
its .po, once.

This file is distributed under the GPL, version 2 or at your option any
later version.  See doc/license.txt for details.
"""
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkmo  # noqa: E402

LINE = re.compile(r'^([A-Za-z_][A-Za-z0-9_]*)[ \t]+(.*?)\s*$')


def parse_msg(path):
    """a .msg's (key, text) pairs in order, comments left out"""
    out, text = [], open(path, encoding='utf-8').read()
    text = re.sub(r'/\*.*?\*/', '', text, flags=re.S)
    for line in text.splitlines():
        m = LINE.match(line)
        if m:
            out.append((m.group(1), m.group(2)))
    return out


def unmsg(t):
    """a .msg's text as it means it: \\n a line's end, \\\\ a backslash"""
    return t.replace('\\\\', '\0').replace('\\n', '\n').replace('\0', '\\')


def remsg(t):
    return t.replace('\\', '\\\\').replace('\n', '\\n')


def quote(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t') + '"'


def po_text(base, tr, ll, domain):
    lines = ["# %s, %s: its words (tools/msgpo.py; msgid the program's key, the English its comment)" % (domain, ll),
             '# SPDX-License-Identifier: GPL-2.0-or-later',
             'msgid ""', 'msgstr ""', '"Content-Type: text/plain; charset=UTF-8\\n"', '"Language: %s\\n"' % ll, '']
    for key, english in base:
        for el in unmsg(english).split('\n'):
            lines.append('#. %s' % el)
        lines += ['msgid %s' % quote(key), 'msgstr %s' % quote(tr.get(key, '')), '']
    return '\n'.join(lines)


def to_po(resdir, ll, out):
    """RESDIR/LL_cc/strings.msg (or RESDIR/LL/) as a .po"""
    base = parse_msg(os.path.join(resdir, 'strings.msg'))
    d = next(x for x in sorted(os.listdir(resdir)) if x.split('_')[0] == ll and os.path.isdir(os.path.join(resdir, x)))
    tr = {k: unmsg(v) for k, v in parse_msg(os.path.join(resdir, d, 'strings.msg'))}
    domain = os.path.basename(os.path.normpath(resdir))
    open(out, 'w', encoding='utf-8', newline='\n').write(po_text(base, tr, ll, domain))


def packs(resdir, podir, out):
    """OUT/res_NAME: RESDIR's files and a language folder per .po; the folder made, its path"""
    name = os.path.basename(os.path.normpath(resdir))
    dst = os.path.join(out, name)
    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(dst)
    for f in os.listdir(resdir):
        if os.path.isfile(os.path.join(resdir, f)):
            shutil.copy2(os.path.join(resdir, f), os.path.join(dst, f))
    base = parse_msg(os.path.join(resdir, 'strings.msg'))
    for f in sorted(os.listdir(podir)) if os.path.isdir(podir) else []:
        if not f.endswith('.po'):
            continue
        ll, tr = f[:-3], mkmo.parse(os.path.join(podir, f))
        os.makedirs(os.path.join(dst, ll))
        with open(os.path.join(dst, ll, 'strings.msg'), 'w', encoding='utf-8', newline='\n') as o:
            o.write('/* %s in %s: made by tools/msgpo.py from po/%s */\n\n' % (name, ll, f))
            for key, english in base:      # (no translation: the English, as the program would take it)
                o.write('%-24s %s\n' % (key, remsg(tr[key]) if tr.get(key) else english))
    return dst


if __name__ == '__main__':
    if len(sys.argv) == 5 and sys.argv[1] == 'po':
        to_po(sys.argv[2], sys.argv[3], sys.argv[4])
    elif len(sys.argv) == 5 and sys.argv[1] == 'packs':
        print(packs(sys.argv[2], sys.argv[3], sys.argv[4]))
    else:
        print(__doc__)
        sys.exit(2)
