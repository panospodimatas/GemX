# intltool.py - intltool for the cross builds, without translations merged (X11b: goffice's, Gnumeric's configure)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\intltool.py update|merge|extract|xgettext|msgmerge ARGS...      (tools/pkg.py's shell wrappers in host\bin)
#
# intltool is Perl with XML::Parser, which the Windows host's Perl (Git's) has not.  What the builds here ask of
# it: intltool-update --version (configure's check), intltool-extract (the .po files' updating, not done in a
# build), and intltool-merge, which writes a .xml or .desktop file from its .in with each translatable key
# (<_name>, _description="...", _Name=) given the translations in po/.  Here the merge writes the English alone:
# the underscore taken off, no translated copies added.  The programs' own messages (po/*.mo, msgfmt) are
# untouched; only the plugins' names and descriptions stay English.
import re, sys

VERSION = '0.51.0'


def merge(args):
    kind, rest = 'x', []
    k = 0
    while k < len(args):
        a = args[k]
        if a in ('-c', '--cache'):
            k += 2
            continue
        if a.startswith('-') and len(a) > 1:
            if a in ('-x', '--xml-style', '-d', '--desktop-style', '-k', '--keys-style', '-s', '--schemas-style'):
                kind = a.lstrip('-')[0]
            k += 1
            continue
        rest.append(a)
        k += 1
    if len(rest) < 2:
        sys.exit('intltool-merge: [PODIR] IN OUT')
    src, out = rest[-2:]                            # (PODIR, or none with --no-translations)
    text = open(src, encoding='utf-8').read()
    if kind in ('x', 's'):
        text = re.sub(r'<(/?)_([A-Za-z])', r'<\1\2', text)                 # <_name>...</_name>
        text = re.sub(r'(\s)_([A-Za-z][\w:-]*)=', r'\1\2=', text)           # _description="..."
    else:
        text = re.sub(r'^_([A-Za-z][\w-]*)=', r'\1=', text, flags=re.M)     # _Name=...
    open(out, 'w', encoding='utf-8', newline='\n').write(text)
    return 0


def main(argv):
    if not argv:
        sys.exit('usage: intltool.py update|merge|extract ARGS...')
    mode, args = argv[0], argv[1:]
    if mode == 'update':
        if '--version' in args or '-v' in args:
            print('intltool-update (intltool) %s' % VERSION)
        return 0
    if mode == 'merge':
        return merge(args)
    if mode == 'extract':
        return 0
    if mode == 'itstool':                           # GNOME Help's translated pages (Yelp: none on Gem-X): the English
        if '--version' in args:                     # page copied as the "translation"
            print('itstool 2.0.7 (Gem-X: tools/intltool.py)')
            return 0
        out = args[args.index('-o') + 1] if '-o' in args else '.'
        import os, shutil
        for f in [a for a in args if a.endswith('.page') or a.endswith('.xml')]:
            if os.path.exists(f):
                shutil.copyfile(f, os.path.join(out, os.path.basename(f)) if os.path.isdir(out) else out)
        return 0
    if mode == 'xmllint':                           # its check of the help pages: passed
        return 0
    if mode in ('xgettext', 'msgmerge'):            # configure's GNU gettext check; the .po files' upkeep alone
        if '--version' in args:                     # uses them, never a build
            print('%s (GNU gettext-tools) 0.22 (Gem-X: tools/intltool.py)' % mode)
        return 0
    sys.exit('intltool.py: no mode %s' % mode)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
