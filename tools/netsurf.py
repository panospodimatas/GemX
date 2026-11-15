# netsurf.py - NetSurf 3.11 for Gem-X (X6; GemBSD's N8c, tools\libs.py's build_netsurf)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\netsurf.py
#
# NetSurf's libraries and its core as libnetsurf.so.0 -- what NetSurf's GTK 3 front end and NAppGUI's web view
# share -- libnsembed.so.0 (OpenTOS's embedding, recipes/netsurf/embed: NetSurf drawing on a cairo context a
# host gives it; NAppGUI's web view loads it), and the front end itself, netsurf-gtk3, its resources in
# /System/share/netsurf.  The generated sources by tools/nsgen.py (OpenTOS's Python ports of NetSurf's Perl, C
# and gperf generators); libnslog's filter without flex and bison, PNG and JPEG by stb_image (SDL3's copy):
# recipes/netsurf, GemBSD's; GemBSD's patches there too (GEM's menu bar, its name).  Expat for libdom's XML,
# musl's iconv, OpenSSL and libcurl.  Everything goes to out\gemx\netsurf: lib, bin, share, include.
import glob, os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import gemx, nappgui, nsgen, pkg  # noqa: E402

OUT = os.path.join(gemx.OUT, 'netsurf')
OBJ = os.path.join(gemx.OBJ, 'netsurf')
OWN = os.path.join(REPO, 'recipes', 'netsurf')

NS_LIBS = {
    'libwapcaplet': (['src'], []),
    'libparserutils': (['src'], []),
    'libhubbub': (['src'], []),
    'libdom': (['src', 'bindings/hubbub', 'bindings/xml'], ['bindings/xml/libxml_xmlparser.c']),
    'libcss': (['src'], ['src/parse/properties/css_property_parser_gen.c']),
    'libnsutils': (['src'], []),
    'libnsbmp': (['src'], []),
    'libnsgif': (['src'], []),
    'libsvgtiny': (['src'], []),
    'libnspsl': (['src'], []),
    'libnslog': (['src'], []),
    'libutf8proc': (['src'], ['src/utf8proc_data.c']),
}
NS_CORE = (['content/' + f for f in '''content.c content_factory.c fetch.c hlcache.c llcache.c mimesniff.c
    textsearch.c urldb.c no_backing_store.c fs_backing_store.c fetchers/data.c fetchers/resource.c fetchers/curl.c
    fetchers/file/dirlist.c fetchers/file/file.c'''.split()] +
    ['content/fetchers/about/%s.c' % f for f in '''about blank certificate chart choices config imagecache
    nscolours query query_auth query_fetcherror query_privacy query_timeout testament'''.split()] +
    ['content/handlers/image/%s.c' % f for f in 'image image_cache bmp gif ico svg'.split()] +
    ['content/handlers/css/%s.c' % f for f in 'css dump internal hints select'.split()] +
    ['content/handlers/javascript/fetcher.c', 'content/handlers/javascript/none/none.c',
     'content/handlers/text/textplain.c'] +
    ['content/handlers/html/%s.c' % f for f in '''box_construct box_inspect box_manipulate box_normalise
    box_special box_textarea css css_fetcher dom_event font form forms html imagemap interaction layout
    layout_flex object redraw redraw_border script table textselection'''.split()] +
    ['desktop/%s.c' % f for f in '''cookie_manager knockout hotlist mouse plot_style print search searchweb
    scrollbar textarea version system_colour local_history global_history treeview page-info bitmap browser
    browser_window browser_history download frames netsurf cw_helper save_complete save_text selection
    textinput gui_factory save_pdf font_haru'''.split()] +
    ['utils/%s.c' % f for f in '''bloom corestrings file filename filepath hashmap hashtable idna libdom log
    messages nscolour nsoption punycode ssl_certs talloc time url useragent utf8 utils'''.split()] +
    ['utils/http/%s.c' % f for f in '''challenge generics primitives parameter cache-control
    content-disposition content-type strict-transport-security www-authenticate'''.split()] +
    ['utils/nsurl/nsurl.c', 'utils/nsurl/parse.c'])
NS_DEFS = ['-DWITH_CURL', '-DWITH_BMP', '-DWITH_GIF', '-DWITH_NS_SVG', '-DWITH_NSPSL', '-DWITH_NSLOG',
           '-DWITH_UTF8PROC', '-DWITH_STBIMAGE', '-DWITH_OPENSSL', '-DSTMTEXPR=1',
           '-DNETSURF_UA_FORMAT_STRING="Mozilla/5.0 (%s) NetSurf/%d.%d"', '-DNETSURF_HOMEPAGE="about:welcome"',
           '-DNETSURF_LOG_LEVEL=WARNING', '-DNETSURF_BUILTIN_LOG_FILTER="(level:WARNING || cat:jserrors)"',
           '-DNETSURF_BUILTIN_VERBOSE_FILTER="(level:VERBOSE || cat:jserrors)"']
NS_GTK = '''gui misc schedule layout_pango bitmap plotters scaffolding gdk completion throbber accelerator selection
    window fetch download menu print search tabs toolbar gettext compat viewdata viewsource preferences about
    resources corewindow local_history global_history cookies hotlist page_info'''.split()
NS_GTK_RES = '''languages SearchEngines ca-bundle.txt default.css adblock.css quirks.css internal.css credits.html
    licence.html welcome.html default.ico favicon.png netsurf.png netsurf.xpm netsurf-16x16.xpm accelerators
    menu_cursor.png'''.split()
NS_GTK_LANGS = ['de', 'en', 'fr', 'it', 'ja', 'nl', 'zh_CN']
RESPATH = '/System/share/netsurf/'


def real(path):
    """path with the archive's relative links followed (their "/" is no Windows link's)"""
    for _ in range(8):
        if not os.path.islink(path):
            return path
        path = os.path.normpath(os.path.join(os.path.dirname(path), *os.readlink(path).split('/')))
    return path


def copy_tree(src, dst):
    for dp, subs, files in os.walk(real(src)):
        rel = os.path.relpath(dp, real(src))
        os.makedirs(os.path.join(dst, rel), exist_ok=True)
        for f in files:
            shutil.copyfile(real(os.path.join(dp, f)), os.path.join(dst, rel, f))


def ns_sources(root, lib):
    dirs, skip = NS_LIBS[lib]
    out = []
    for d in dirs:
        for dp, subs, files in os.walk(os.path.join(root, lib, *d.split('/'))):
            subs.sort()
            for f in sorted(files):
                rel = os.path.relpath(os.path.join(dp, f), os.path.join(root, lib)).replace(os.sep, '/')
                if f.endswith('.c') and rel not in skip:
                    out.append(os.path.join(dp, f))
    return out


def flags(root, gen):
    """NetSurf's compile flags: its libraries' (base, libinc), its core's (nsfl) and its GTK 3 front end's (gfl)"""
    ns = os.path.join(root, 'netsurf')
    libinc = ['-I' + os.path.join(root, l, 'include') for l in NS_LIBS] + ['-I' + os.path.join(gen, 'include')]
    base = ['-DNDEBUG', '-D_GNU_SOURCE', '-D_DEFAULT_SOURCE', '-D_ALIGNED=__attribute__((aligned))', '-DSTMTEXPR=1',
            '-w']
    nsfl = base + ['-I' + ns, '-I' + os.path.join(ns, 'include'), '-I' + os.path.join(ns, 'content', 'handlers'),
                   '-I' + os.path.join(ns, 'frontends'), '-I' + gen] + libinc + NS_DEFS + ['-Dnsgtk']
    gfl = nsfl + nappgui.gtk('--cflags') + ['-Dgtk', '-D_BSD_SOURCE', '-D_XOPEN_SOURCE=700', '-D_POSIX_C_SOURCE=200809L',
                                            '-DGTK_RESPATH="%s"' % RESPATH, '-DNETSURF_GTK_MAJOR=3',
                                            '-DG_DISABLE_SINGLE_INCLUDES', '-DGTK_DISABLE_SINGLE_INCLUDES',
                                            '-DGTK_MULTIHEAD_SAFE']
    return base, libinc, nsfl, gfl


def build():
    root = pkg.unpack('netsurf')
    nsgen.NS = root
    ns = os.path.join(root, 'netsurf')
    gen = os.path.join(OBJ, 'gen')
    nsgen.aliases(os.path.join(gen, 'aliases.inc'))
    nsgen.entities(os.path.join(gen, 'entities.inc'))
    nsgen.css_parsers(os.path.join(gen, 'css'))
    nsgen.svg_colours(os.path.join(gen, 'autogenerated_colors.c'))
    nsgen.element_types(os.path.join(gen, 'treebuilder', 'autogenerated-element-type.c'))
    if not os.path.exists(os.path.join(gen, 'testament.h')):
        nsgen.testament(os.path.join(gen, 'testament.h'))
    for b in ('hubbub', 'xml'):                 # libdom's bindings' headers where an installed libdom has them
        bd = os.path.join(root, 'libdom', 'bindings', b)
        for h in sorted(os.listdir(bd)):
            if h.endswith('.h'):
                dest = os.path.join(gen, 'include', 'dom', 'bindings', b, h)
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                shutil.copyfile(os.path.join(bd, h), dest)
    base, libinc, nsfl, gfl = flags(root, gen)
    items = []
    for lib in NS_LIBS:
        fl = base + ['-I' + os.path.join(root, lib, 'src'), '-I' + gen] + libinc
        if lib == 'libnslog':
            fl += ['-I' + OWN]
        if lib == 'libnsgif':
            fl += ['-DNSGIF_NAME=libnsgif', '-DNSGIF_VERSION=1.0.0']
        if lib == 'libutf8proc':
            fl += ['-DUTF8PROC_EXPORTS', '-I' + os.path.join(root, lib, 'include', 'libutf8proc')]
        if lib == 'libdom':
            fl += ['-I' + os.path.join(root, 'libdom', 'bindings')]
        srcs = ns_sources(root, lib)
        if lib == 'libcss':
            srcs += [os.path.join(gen, 'css', f) for f in sorted(os.listdir(os.path.join(gen, 'css')))]
        if lib == 'libsvgtiny':
            srcs += [os.path.join(gen, 'autogenerated_colors.c')]
        if lib == 'libhubbub':
            srcs += [os.path.join(gen, 'treebuilder', 'autogenerated-element-type.c')]
        items += [(f, fl) for f in srcs]
    items.append((os.path.join(OWN, 'nslog_filter.c'), base + ['-I' + OWN] + libinc))
    items += [(os.path.join(ns, *f.split('/')), nsfl) for f in NS_CORE]
    items.append((os.path.join(OWN, 'stbimage.c'), nsfl + ['-I' + os.path.join(pkg.unpack('sdl3'), 'src', 'video')]))
    objs = nappgui.compile_all(items, os.path.join(OBJ, 'core'))
    ld = os.path.join(OUT, 'lib')
    os.makedirs(ld, exist_ok=True)
    rsp = os.path.join(OBJ, 'libnetsurf.rsp')     # (its objects: past Windows' 32 KB command line)
    open(rsp, 'w', encoding='utf-8').write('\n'.join('"%s"' % o.replace(os.sep, '/') for o in objs) + '\n')
    nappgui.link(['-shared', '-Wl,-soname,libnetsurf.so.0', '-o', os.path.join(ld, 'libnetsurf.so.0'), '@' + rsp,
                  '-lcurl', '-lssl', '-lcrypto', '-lexpat', '-lz', '-lm', '-pthread'], 'libnetsurf.so.0')
    shutil.copyfile(os.path.join(ld, 'libnetsurf.so.0'), os.path.join(ld, 'libnetsurf.so'))

    # the embedding: NAppGUI's web view loads it (dlopen)
    emb = os.path.join(OWN, 'embed')
    efl = nsfl + ['-I' + emb, '-fvisibility=hidden'] + nappgui.gtk('--cflags')
    eobjs = nappgui.compile_all([(f, efl) for f in sorted(glob.glob(os.path.join(emb, '*.c')))], os.path.join(OBJ, 'embed'))
    nappgui.link(['-shared', '-Wl,-soname,libnsembed.so.0', '-o', os.path.join(ld, 'libnsembed.so.0')] + eobjs +
                 ['-L' + ld, '-lnetsurf', '-lcairo', '-lfreetype', '-lfontconfig', '-lm'], 'libnsembed.so.0')
    inc = os.path.join(OUT, 'include', 'netsurf')
    os.makedirs(inc, exist_ok=True)
    shutil.copyfile(os.path.join(emb, 'nsembed.h'), os.path.join(inc, 'nsembed.h'))

    # the GTK 3 front end: its files loaded from its resource folder (no GResource, no inline pixbufs)
    fe = nappgui.compile_all([(os.path.join(ns, 'frontends', 'gtk', f + '.c'), gfl) for f in NS_GTK],
                             os.path.join(OBJ, 'gtk'))
    exe = os.path.join(OUT, 'bin', 'netsurf-gtk3')
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    nappgui.link(['-fPIE', '-pie', '-o', exe] + fe + ['-L' + ld, '-lnetsurf'] + nappgui.gtk('--libs') + ['-lm'],
                 'netsurf-gtk3')
    share = os.path.join(OUT, 'share', 'netsurf')
    if os.path.isdir(share):
        shutil.rmtree(share)
    res = os.path.join(ns, 'frontends', 'gtk', 'res')
    os.makedirs(share)
    for f in NS_GTK_RES:
        shutil.copyfile(real(os.path.join(res, f)), os.path.join(share, f))
    for f in sorted(os.listdir(os.path.join(res, 'gtk3'))):
        if f.endswith('.ui'):
            shutil.copyfile(real(os.path.join(res, 'gtk3', f)), os.path.join(share, f))
    for d in ('icons', 'throbber') + tuple(NS_GTK_LANGS):
        if os.path.isdir(real(os.path.join(res, d))):
            copy_tree(os.path.join(res, d), os.path.join(share, d))
    for lang in NS_GTK_LANGS:
        nsgen.messages(os.path.join(share, lang, 'Messages'), lang.split('_')[0], 'gtk')
    nsgen.messages(os.path.join(share, 'Messages'), 'en', 'gtk')
    print('netsurf: libnetsurf.so.0 (%d objects), libnsembed.so.0, netsurf-gtk3 (%d bytes), share/netsurf'
          % (len(objs), os.path.getsize(exe)))
    return OUT


if __name__ == '__main__':
    build()
