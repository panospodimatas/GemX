# gresources.py - glib-compile-resources for the build on Windows (the NetBSD edition's N7; GemX X6: meson's, the cross file's)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gresources.py [--sourcedir DIR ...] [--target FILE] [--generate | --generate-source |
#                              --generate-header | --generate-dependencies] [--dependency-file FILE]
#                             [--c-name NAME] [--internal] [--manual-register] [--external-data] FILE.gresource.xml
#
# GLib's glib-compile-resources is a C program the setups of gdk-pixbuf and GTK run on the build
# machine; Windows has none, so this does what it does, reimplemented from GLib 2.88's
# gio/glib-compile-resources.c and gvdb-builder.c (read, not copied):
#   - the XML: <gresource prefix=...> with <file alias= compressed= preprocess=>, each file
#     found in the --sourcedir folders in order;
#   - each file's value the variant (uuay): its size, its flags (1: compressed, by zlib at level
#     9, else the data with a NUL after it), its bytes; held in a GVDB table keyed by its path,
#     each folder of the path an item listing its children (sorted), as gvdb-builder lays a table
#     out (buckets by the djb hash, no Bloom filter, the strings, values aligned to 8, lists to 4);
#   - the output by the target's kind: the .gresource file; or C source -- the data in a
#     SECTION'd union, a GStaticResource, NAME_get_resource and its registration by
#     G_DEFINE_CONSTRUCTOR with GLib's own gconstructor.h -- or its header;
#   - --generate-dependencies: each file, a line each; --dependency-file: make's rule.
# preprocess="xml-stripblanks" and "json-stripblanks" leave the file as it is, as GLib's tool
# does when xmllint is missing; "to-pixdata" is refused.
import os, re, struct, sys, xml.etree.ElementTree as ET, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gvdb


def parse(xml_path, sourcedirs):
    files = {}                                      # key -> (real path, compressed)
    # GLib's GMarkup reads no XML declaration; WebKit's inspector manifest has one without quotes
    # (<?xml version=1.0 encoding=UTF-8?>, N12b), which Python's parser refuses: it is skipped, as GLib does
    text = open(xml_path, 'rb').read().decode('utf-8')
    root = ET.fromstring(re.sub(r'^﻿?\s*<\?xml[^>]*\?>', '', text))
    for res in root.findall('gresource'):
        prefix = res.get('prefix', '/')
        for f in res.findall('file'):
            name = (f.text or '').strip()
            alias = f.get('alias') or name
            key = '/' + '/'.join(p for p in (prefix.split('/') + alias.split('/')) if p)
            pre = [p.strip() for p in (f.get('preprocess') or '').split(',') if p.strip()]
            if 'to-pixdata' in pre:
                sys.exit('gresources: %s: to-pixdata is not supported' % name)
            real = None
            # the --sourcedir folders, then (N12b) the manifest's own folder and the one above it: WebKit's inspector
            # manifest names its files from WebInspectorUI's build folder (DerivedSources/InspectorResources/...)
            xml_dir = os.path.dirname(os.path.abspath(xml_path))
            for d in (sourcedirs or ['.']) + [xml_dir, os.path.dirname(xml_dir)]:
                p = os.path.join(d, name)
                if os.path.exists(p):
                    real = p
                    break
            if real is None:
                sys.exit('gresources: %s: not found in %s' % (name, ', '.join(sourcedirs or ['.'])))
            files[key] = (real, f.get('compressed') in ('true', 'TRUE', '1', 'yes'))
    return files


def table_bytes(files):
    """the GVDB file (tools\\gvdb.py): each file's key its path, each folder of the path an item listing
    its children, as glib-compile-resources lays it out"""
    t = gvdb.Table()

    def parent_of(key):
        if key == '/':
            return None
        k = key[:-1] if key.endswith('/') else key
        d = k[:k.rfind('/') + 1]
        if t.get(d) is None:
            it = t.insert(d)
            p = parent_of(d)
            if p is not None:
                it.set_parent(p)
        return t.get(d)

    for key, (real, compressed) in files.items():
        data = open(real, 'rb').read()
        content, flags = (zlib.compress(data, 9), 1) if compressed else (data + b'\0', 0)
        it = t.insert(key)
        p = parent_of(key)
        if p is not None:
            it.set_parent(p)
        # the variant "v" of (uuay): its value, a NUL, its type
        it.raw = struct.pack('<II', len(data), flags) + content + b'\0' + b'(uuay)'
    return gvdb.table_bytes(t)


def constructor_code():
    import pkg                                      # GemX: GLib's source as tools/pkg.py unpacked it (X4)
    return open(os.path.join(pkg.SRC, 'glib', 'glib', 'gconstructor.h'), encoding='utf-8').read()


def main(argv):
    opts = {'sourcedir': [], 'target': None, 'c-name': None, 'dependency-file': None}
    flags, src, i = set(), None, 0
    while i < len(argv):
        a = argv[i]
        if a.startswith('--') and '=' in a:
            k, v = a[2:].split('=', 1)
            argv[i:i + 1] = ['--' + k, v]
            continue
        if a in ('--sourcedir', '--target', '--c-name', '--dependency-file', '--compiler', '-C'):
            v = argv[i + 1]
            if a == '--sourcedir':
                opts['sourcedir'].append(v)
            elif a in ('--target', '--c-name', '--dependency-file'):
                opts[a[2:]] = v
            i += 2
            continue
        if a.startswith('--'):
            flags.add(a[2:])
        else:
            src = a
        i += 1
    if 'version' in flags:
        print('2.90.1')                            # GemX's GLib (X4)
        return
    files = parse(src, opts['sourcedir'])
    if 'generate-dependencies' in flags:
        print('\n'.join(real for real, _ in files.values()))
        return
    target = opts['target']
    if opts['dependency-file']:
        with open(opts['dependency-file'], 'w', encoding='utf-8', newline='\n') as f:
            f.write('%s: %s %s\n' % (target, src, ' '.join(r.replace(' ', '\\ ') for r, _ in files.values())))
    if 'generate' in flags:
        kind = 'source' if target.endswith('.c') else 'header' if target.endswith('.h') else 'binary'
    else:
        kind = 'source' if 'generate-source' in flags else 'header' if 'generate-header' in flags else 'binary'
    data = table_bytes(files)
    if kind == 'binary':
        open(target, 'wb').write(data)
        return
    c_name = opts['c-name']
    if not c_name:
        base = os.path.basename(src).split('.', 1)[0]
        c_name = ''
        for ch in base:
            if ch.isalpha() or ch == '_' or (ch.isdigit() and c_name):
                c_name += ch
            elif ch == '-':
                c_name += '_'
    plain = c_name.lstrip('_')
    linkage = 'G_GNUC_INTERNAL' if 'internal' in flags else 'extern'
    export = 'G_GNUC_INTERNAL' if 'internal' in flags else 'G_MODULE_EXPORT'
    o = []
    if kind == 'header':
        o.append('#ifndef __RESOURCE_%s_H__\n#define __RESOURCE_%s_H__\n\n#include <gio/gio.h>\n\n'
                 '%s GResource *%s_get_resource (void);\n' % (c_name, c_name, linkage, c_name))
        if 'manual-register' in flags:
            o.append('\n%s void %s_register_resource (void);\n%s void %s_unregister_resource (void);\n\n'
                     % (linkage, c_name, linkage, c_name))
        o.append('#endif\n')
    else:
        o.append('#include <gio/gio.h>\n\n'
                 '#if defined (__ELF__) && ( __GNUC__ > 2 || (__GNUC__ == 2 && __GNUC_MINOR__ >= 6))\n'
                 '# define SECTION __attribute__ ((section (".gresource.%s"), aligned (sizeof(void *) > 8 ? '
                 'sizeof(void *) : 8)))\n#else\n# define SECTION\n#endif\n\n' % plain)
        o.append('static const SECTION union { const guint8 data[%d]; const double alignment; void * const ptr;}  '
                 '%s_resource_data = {\n  "' % (len(data) + 1, c_name))
        for k, b in enumerate(data):
            o.append('\\%03o' % b)
            if k % 16 == 15:
                o.append('"\n  "')
        o.append('" };\n')
        o.append('\nstatic GStaticResource static_resource = { %s_resource_data.data, sizeof (%s_resource_data.data)'
                 ' - 1 /* nul terminator */, NULL, NULL, NULL };\n\n%s\nGResource *%s_get_resource (void);\n'
                 'GResource *%s_get_resource (void)\n{\n  return g_static_resource_get_resource (&static_resource);\n}\n'
                 % (c_name, c_name, export, c_name, c_name))
        if 'manual-register' in flags:
            o.append('\n%s\nvoid %s_unregister_resource (void);\nvoid %s_unregister_resource (void)\n{\n'
                     '  g_static_resource_fini (&static_resource);\n}\n\n%s\nvoid %s_register_resource (void);\n'
                     'void %s_register_resource (void)\n{\n  g_static_resource_init (&static_resource);\n}\n'
                     % (export, c_name, c_name, export, c_name, c_name))
        else:
            o.append(constructor_code())
            o.append('\n#ifdef G_HAS_CONSTRUCTORS\n\n#ifdef G_DEFINE_CONSTRUCTOR_NEEDS_PRAGMA\n'
                     '#pragma G_DEFINE_CONSTRUCTOR_PRAGMA_ARGS(%sresource_constructor)\n#endif\n'
                     'G_DEFINE_CONSTRUCTOR(%sresource_constructor)\n#ifdef G_DEFINE_DESTRUCTOR_NEEDS_PRAGMA\n'
                     '#pragma G_DEFINE_DESTRUCTOR_PRAGMA_ARGS(%sresource_destructor)\n#endif\n'
                     'G_DEFINE_DESTRUCTOR(%sresource_destructor)\n\n#else\n'
                     '#warning "Constructor not supported on this compiler, linking in resources will not work"\n'
                     '#endif\n\nstatic void %sresource_constructor (void)\n{\n'
                     '  g_static_resource_init (&static_resource);\n}\n\nstatic void %sresource_destructor (void)\n'
                     '{\n  g_static_resource_fini (&static_resource);\n}\n'
                     % (c_name, c_name, c_name, c_name, c_name, c_name))
    open(target, 'w', encoding='utf-8', newline='\n').write(''.join(o))


if __name__ == '__main__':
    main(sys.argv[1:])
