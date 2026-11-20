#!/usr/bin/env python3
# msgfmt.py - GNU gettext's msgfmt for the build on Windows (GemX X6), on tools/mkmo.py (the NetBSD edition's)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   msgfmt [-c|--check|--check-format|--statistics|-v ...] -o OUT.mo IN.po
#   msgfmt --desktop|--xml --template TEMPLATE -d PODIR -o OUT    (the file as its template: not translated)
#
# The builds of GTK (meson's i18n.gettext) and Geany (gettext's po/Makefile) make their catalogues with
# msgfmt, which the Windows host lacks.  A .po becomes a .mo by mkmo.py (plural forms included); the
# checks GNU's tool makes are not made.  A .desktop or XML file merged with translations (--desktop,
# --xml) comes out as its template, untranslated: GEM shows bundles' NAME.inf names instead.
import os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import mkmo  # noqa: E402


def main(argv):
    out, inputs, template, merge = None, [], None, False
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ('-o', '--output-file') and i + 1 < len(argv):
            out = argv[i + 1]
            i += 2
            continue
        if a.startswith('--output-file='):
            out = a.split('=', 1)[1]
        elif a.startswith('-o') and len(a) > 2:
            out = a[2:]
        elif a in ('--template', '-d', '--keyword', '-k') and i + 1 < len(argv):
            if a == '--template':
                template = argv[i + 1]
            i += 2
            continue
        elif a.startswith('--template='):
            template = a.split('=', 1)[1]
        elif a in ('--desktop', '--xml'):
            merge = True
        elif a == '--version':
            print('msgfmt (GNU gettext-tools) 0.22 (GemX: tools/msgfmt.py)')
            return 0
        elif a.startswith('-') and a != '-':
            pass                            # -c, --check, --statistics, -v, -f ...: checks not made
        else:
            inputs.append(a)
        i += 1
    if merge:
        if not template or not out:
            sys.stderr.write('msgfmt: --desktop/--xml needs --template and -o\n')
            return 1
        shutil.copyfile(template, out)
        return 0
    if not out:
        out = 'messages.mo'
    pairs = {}
    for p in inputs:
        pairs.update(mkmo.parse(p))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    mkmo.write(pairs, out)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
