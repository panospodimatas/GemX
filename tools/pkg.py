# pkg.py - GemX's packages, cross-built on the Windows host (D4, D5; X2)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\pkg.py NAME...       build NAME (and what it needs first, once)
#   py -I tools\pkg.py list          the recipes and whether each is built
#
# A recipe (RECIPES below) names the pinned source (pins.txt, folder pkg/NAME), the build style
# and its arguments, taken from Chimera's cports at the pinned commit (D4): configure flags,
# and the musl patches in recipes/NAME/*.patch.  Styles:
#   autoconf  the package's configure with --host=x86_64-linux-musl, run by busybox's sh; in a
#             cross build configure runs no target programs
#   cmake     a CMake cross build (tools/sysroot.py's cmake_cross)
#   meson     a meson cross build (a cross file, no target programs)
#   make      the package's Makefile with the variables given
#   custom    a function of its own (bzip2, OpenSSL's Configure)
# Other keys: deps, pin, in_tree, install (more install targets), move (cports' rename), remove
# (cports' uninstall), hook.
# Every package is installed with DESTDIR into D:\claudelocal\gemx\out\pkg\NAME, then merged
# into the sysroot (so later packages build against it) and into out\root, the system tree
# mkdisk.py puts in the slots (/usr there is /System, D26).  Symlinks in an install go to
# out\root.spec as spec lines (patches/e2fsprogs-win), copies into the sysroot.
import hashlib, json, os, shutil, struct, subprocess, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, fetch, hostw, sysroot  # noqa: E402

GEMX = hostw.GEMX
SRC = os.path.join(GEMX, 'src', 'pkg' + arch.SUFFIX)   # (each arch its own: bzip2, dhcpcd, S-Lang build in the source)
OBJ = os.path.join(arch.OBJ, 'pkg')         # (GEMX_ARCH's folders, X13a)
DEST = os.path.join(arch.OUT, 'pkg')
ROOT = os.path.join(arch.OUT, 'root')
SPEC = os.path.join(arch.OUT, 'root.spec')
S = sysroot.SYSROOT
TARGET = sysroot.TARGET
LOADER = '/System/lib/' + arch.LOADER

# every GemX program (plan section 9); _FORTIFY_SOURCE through fortify-headers once installed
HARDEN = ('-O2 -fstack-protector-strong %s -ftrivial-auto-var-init=zero -fPIC' % arch.STACK_CLASH)
# the build machine's C compiler for the programs a build runs (RISC-V: clang on PATH is GemX's LLVM, D52 -- the
# build machine's through host\llvmw, llvm-mingw's, X27g)
BUILD_CC = os.path.join(hostw.HOST, 'llvmw', 'clang.exe').replace('\\', '/') if hostw.RISCV else 'clang'
# arm64: atomics inline, not compiler-rt's helpers (libtool links C++ libraries with -nostdlib, so a
# helper is left to the program, where it is hidden: Geany); the Pi 4's A72 has no LSE to choose anyway
if arch.ARCH == 'aarch64':
    HARDEN += ' -mno-outline-atomics'

# intltool's scripts named to configure (its AC_PATH_PROG does not see extension-less scripts on Windows), X11b
INTLTOOL = ['INTLTOOL_%s=%s' % (v.upper(), os.path.join(hostw.HOST, 'bin', 'intltool-' + v).replace(chr(92), '/'))
            for v in ('update', 'merge', 'extract', 'perl')] + \
    ['%s=%s' % (v.upper(), os.path.join(hostw.HOST, 'bin', v).replace(chr(92), '/')) for v in ('xgettext', 'msgmerge', 'msgfmt', 'itstool', 'xmllint')] + \
    ['%s=%s' % (v.upper().replace('-', '_'), os.path.join(hostw.HOST, 'bin', v).replace(chr(92), '/'))
     for v in ('glib-genmarshal', 'glib-mkenums', 'glib-compile-schemas', 'glib-compile-resources')]
# a package's own translations on with autoconf's gettext (2026-11-22): musl's gettext has not GNU libc's
# _nl_msg_cat_cntr, which gettext's test looks for -- told the answer; the host's msgfmt (GMSGFMT) for po/
NLS_ON = ['gt_cv_func_gnugettext1_libc=yes', 'gt_cv_func_gnugettext2_libc=yes',
          'GMSGFMT=' + os.path.join(hostw.HOST, 'bin', 'msgfmt').replace(chr(92), '/')] + INTLTOOL

RECIPES = {
    # headers only: _FORTIFY_SOURCE for musl (Chimera's choice)
    'fortify-headers': {'style': 'make', 'make': ['PREFIX=/usr'], 'install': ['install'], 'deps': []},
    # zlib with zlib-ng's speed; the zlib API (cports zlib-ng-compat)
    'zlib-ng': {'style': 'cmake', 'cmake': ['-DZLIB_COMPAT=ON', '-DZLIB_ENABLE_TESTS=OFF', '-DWITH_GTEST=OFF',
                                            '-DBUILD_TESTING=OFF'], 'deps': ['fortify-headers'],
                # (X27h: its Zbc CRC on without RVV leaves RISCV_FEATURES undefined -- functable.c's riscv member)
                'cmake_riscv64': ['-DWITH_RISCV_ZBC=OFF']},
    # (cports removes the grep/diff/less wrappers: chimerautils has its own)
    'xz': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-doc', '--disable-static'],
           'deps': ['fortify-headers'],
           'remove': ['usr/bin/' + n for n in ('xzgrep', 'xzfgrep', 'xzegrep', 'lzgrep', 'lzfgrep', 'lzegrep', 'xzdiff',
                                                'lzdiff', 'xzcmp', 'lzcmp', 'xzless', 'xzmore', 'lzless', 'lzmore')]},
    'bzip2': {'style': 'custom', 'deps': ['fortify-headers']},
    # sys/cdefs.h, queue.h, tree.h, error.h: files in cports itself
    'musl-bsd-headers': {'style': 'cports-files', 'files': {
        'cdefs.h': 'usr/include/sys/cdefs.h', 'queue.h': 'usr/include/sys/queue.h',
        'tree.h': 'usr/include/sys/tree.h', 'error.h': 'usr/include/error.h'}, 'deps': []},
    # its terminfo database: cports' ncurses-base terminals, compiled by Git for Windows' tic (ncurses_post, X28g)
    'ncurses': {'style': 'autoconf', 'configure': [
        '--disable-root-access', '--disable-setuid-environ', '--enable-big-core', '--enable-ext-colors',
        '--enable-fvisibility', '--enable-pc-files', '--enable-widec', '--without-debug', '--without-ada',
        '--with-shared', '--without-manpages', '--without-tests', '--without-progs', '--disable-db-install',
        '--with-pkg-config-libdir=/usr/lib/pkgconfig', '--without-cxx-binding', '--disable-stripping',
        '--with-build-cc=' + BUILD_CC, '--without-pkg-config'],      # it wants a /path; the libdir is given
        'hook': 'ncurses_post', 'deps': ['fortify-headers']},
    'libedit': {'style': 'make', 'make': ['PREFIX=/usr'], 'install': ['install'], 'hook': 'libedit_post',
                # its readline stand-ins (a libreadline.so of INPUT(-ledit), readline.h, readline.pc) left out:
                # GNU readline's own are the ones (bash), whichever of the two the sysroot took last (X13b)
                'remove': ['usr/lib/libreadline.so', 'usr/include/readline/readline.h',
                           'usr/include/readline/history.h', 'usr/lib/pkgconfig/readline.pc'],
                'deps': ['ncurses']},
    'libxo': {'style': 'autoconf', 'configure': ['--disable-gettext', '--disable-static'],
              'deps': ['musl-bsd-headers']},
    'attr': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-static'], 'deps': ['fortify-headers']},
    'acl': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-static'], 'deps': ['attr']},
    # D10: Chimera's BSD-derived core tools (cports' options; tiny = the smaller set of features)
    'chimerautils': {'style': 'meson', 'meson': [
        '--libexecdir=/usr/libexec/chimerautils', '-Dchimera_realpath=enabled', '-Dtiny=enabled',
        '-Dzstd=disabled', '-Dpam=disabled', '-Dselinux=disabled'],
        'remove': ['usr/bin/zless', 'usr/share/man/man1/zless.1'],     # (less's, X28g: cports' "# less")
        'deps': ['acl', 'libedit', 'libxo', 'openssl', 'zlib-ng', 'xz', 'bzip2', 'ncurses', 'musl-bsd-headers']},
    # bash needs GNU readline's own API (cports: libedit can't stand in for it here)
    'readline': {'style': 'autoconf', 'configure': [
        '--disable-static', '--enable-multibyte', '--with-curses', 'bash_cv_termcap_lib=libncursesw'],
        'deps': ['ncurses']},
    # the person's shell (the NetBSD edition's D12): cports' options
    'bash': {'style': 'autoconf', 'configure': [*NLS_ON, 
        '--without-bash-malloc', '--with-curses', '--with-installed-readline', 'gl_cv_func_working_acl_get_file=yes', 'ac_cv_lib_error_at_line=no', 'ac_cv_header_sys_cdefs_h=no'],
        'deps': ['ncurses', 'readline']},
    # keys-only SSH (the NetBSD edition's D9): cports' options without PAM, Kerberos, security keys, X11
    'openssh': {'style': 'autoconf', 'configure': [
        '--datadir=/usr/share/ssh', '--sysconfdir=/etc/ssh', '--disable-wtmp', '--disable-utmp',
        '--without-selinux', '--without-rpath', '--without-zlib-version-check', '--with-mantype=doc',
        '--with-libedit', '--with-pid-dir=/run', '--with-privsep-user=nobody',
        '--with-privsep-path=/var/chroot/ssh', '--disable-strip', '--without-pam',
        'ac_cv_header_sys_cdefs_h=false'],
        # cports: the defaults in /usr/share/ssh (confd.patch), an admin's changes in /etc/ssh
        'move': [('etc/ssh', 'usr/share/ssh')],
        'deps': ['openssl', 'zlib-ng', 'libedit']},
    'dhcpcd': {'style': 'autoconf', 'configure': [
        '--sbindir=/usr/bin', '--libexecdir=/usr/libexec', '--rundir=/run/dhcpcd', '--dbdir=/var/lib/dhcpcd',
        '--privsepuser=_dhcpcd', '--enable-privsep', '--without-libpcap'], 'in_tree': True,
        'deps': ['fortify-headers']},
    # X28g: network time -- chrony, cports' version and its re-resolving patch; its configure is chrony's own, not
    # autoconf's (build_chrony).  libcap's static library to drop root to _chrony; no NTS (GnuTLS), no seccomp filter
    # (cports' service does not ask for one either), chronyc without line editing
    'chrony': {'style': 'custom', 'deps': ['libcap', 'fortify-headers']},
    # X28g: the command-line tools Chimera's full install has (cports 8ffd6bc's versions, options and musl patches).
    # procps: ps, top, free, pgrep, pkill, uptime, watch (its kill left to chimerautils', as cports does)
    'procps': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-static', '--disable-kill', '--enable-watch8bit',
        '--disable-modern-top', '--without-systemd',
        # (the sysroot's error.h -- Chimera's musl-compat, inline -- links in no test: told it is there, as bash's)
        'ac_cv_func_error=yes', 'ac_cv_func_error_at_line=yes'],
        # (its translated man pages are po4a's, not on the build machine: po-man and the test suite left out)
        'make_args': ['SUBDIRS=local po'], 'deps': ['ncurses', 'fortify-headers']},
    # less and more, zless (cports' scripts)
    'less': {'style': 'autoconf', 'configure': ['--with-regex=posix'], 'hook': 'less_post',
             'deps': ['ncurses', 'fortify-headers']},
    # file and libmagic: its type database installed as text, not compiled -- compiling it needs a file of the same
    # version on the build machine (cports' cross build), Windows has none; libmagic reads the text at each start
    'file': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-libseccomp', '--disable-bzlib',
             '--disable-xzlib'], 'make_args': ['SUBDIRS=src'], 'hook': 'file_post', 'deps': ['zlib-ng', 'fortify-headers']},
    # nano (its syntax files in /usr/share/nano; libmagic for a file's syntax)
    'nano': {'style': 'autoconf', 'configure': [*NLS_ON, '--enable-utf8'], 'deps': ['ncurses', 'file', 'fortify-headers']},
    'ethtool': {'style': 'autoconf', 'configure': ['--sbindir=/usr/bin'], 'deps': ['libmnl', 'fortify-headers']},
    # the network's tools (for X28e on the real machines): iw, traceroute; iproute2's ip and ss; iputils' ping below
    'iw': {'style': 'custom', 'deps': ['libnl', 'fortify-headers']},
    'traceroute': {'style': 'custom', 'deps': ['fortify-headers']},
    'iproute2': {'style': 'custom', 'deps': ['libmnl', 'libcap', 'fortify-headers']},
    'bc': {'style': 'custom', 'deps': ['fortify-headers']},
    # lspci (its IDs hwdata's); lsusb below
    'pciutils': {'style': 'custom', 'deps': ['zlib-ng', 'hwdata', 'fortify-headers']},
    # lsusb: libusb without udev (its hotplug by netlink), usbutils with gemx-udev-ids.c for its names (hwdata's)
    'libusb': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-udev'], 'deps': ['fortify-headers']},
    'usbutils': {'style': 'meson', 'pre': 'usbutils_udev', 'remove': ['usr/bin/lsusb.py'],
                 'deps': ['libusb', 'hwdata', 'fortify-headers']},
    # ping and tracepath (iputils): no setuid and no file capabilities -- ping by ICMP datagram sockets, which INIT
    # opens to everyone (net.ipv4.ping_group_range); no arping, clockdiff (raw sockets); its man pages are DocBook's
    'iputils': {'style': 'meson', 'meson': ['-DNO_SETCAP_OR_SUID=true', '-DUSE_IDN=false', '-DUSE_CAP=true',
        '-DBUILD_ARPING=false', '-DBUILD_CLOCKDIFF=false', '-DBUILD_MANS=false', '-DBUILD_HTML_MANS=false',
        '-DUSE_GETTEXT=false', '-DSKIP_TESTS=true'], 'deps': ['libcap', 'fortify-headers']},
    # util-linux's dmesg, lsblk, lscpu, fdisk, fstrim (the plan's): its libraries static and in those programs only --
    # e2fsprogs' libblkid and libuuid stay the system's (the same names); the rest it always builds left out
    'util-linux': {'style': 'meson', 'meson': ['--sbindir=bin', '-Dauto_features=disabled', '-Ddefault_library=static',
                   '-Ddefault_both_libraries=static',     # (its programs on its own libblkid: the system's is e2fsprogs')
        '-Dbuild-libblkid=enabled', '-Dbuild-libuuid=enabled', '-Dbuild-libmount=enabled',
        '-Dbuild-libsmartcols=enabled', '-Dbuild-libfdisk=enabled', '-Dbuild-fdisks=enabled', '-Dbuild-lsblk=enabled',
        '-Dbuild-dmesg=enabled', '-Dbuild-fstrim=enabled', '-Dwidechar=enabled', '-Dprogram-tests=false',
        '-Dncursesw=enabled',           # (build-fdisks builds cfdisk too, curses or not: it links only with ncursesw)
        '-Dbuild-python=disabled'], 'hook': 'util_linux_keep', 'deps': ['ncurses', 'fortify-headers']},
    # man, apropos: mandoc (cports' patches; the pager less)
    'mandoc': {'style': 'custom', 'deps': ['zlib-ng', 'less', 'fortify-headers']},
    # cports' options, but e2fsprogs' own libuuid and libblkid (no util-linux in the base) and no
    # FUSE; the host tools pin the same source (mke2fs.exe).  Its own two asked for by name: on a rebuild configure
    # finds the first build's in the sysroot, takes them as the system's and leaves them out (and puts -LD:/... among
    # e2fsck's prerequisites, which make reads as a target pattern)
    'e2fsprogs': {'style': 'autoconf', 'pin': ('host', 'e2fsprogs-1.47.4'), 'configure': [*NLS_ON,
        '--enable-libuuid', '--enable-libblkid', '--enable-elf-shlibs', '--enable-symlink-install', '--enable-relative-symlinks', '--disable-rpath',
        '--disable-fsck', '--disable-uuidd', '--disable-fuse2fs', '--with-root-prefix=/usr',
        '--sbindir=/usr/bin', '--without-udev-rules-dir', '--without-crond-dir', '--without-systemd-unit-dir',
        'e2fsprogs_cv_struct_st_flags=no'],
        # (32-bit ARM: musl 1.2.5's lseek64 is a macro, not a symbol -- configure's link test misses it and the
        # code falls back to a raw _llseek of the 1990s; off_t is 64-bit in musl anyway, X18)
        'configure_arm': ['ac_cv_func_lseek64=yes', 'CPPFLAGS=-D_LARGEFILE64_SOURCE'],
        'configure_riscv32': ['ac_cv_func_lseek64=yes', 'CPPFLAGS=-D_LARGEFILE64_SOURCE'],   # (X27g: the same)
        'install': ['-j1', 'install-libs']},
    'dosfstools': {'style': 'autoconf', 'configure': ['--enable-compat-symlinks', '--without-udev',
                                                      '--sbindir=/usr/bin']},
    # ---- X4: the libraries (cports' options; no X11, Wayland, ICU, graphite2, introspection, docs) ----
    'libpng': {'style': 'autoconf', 'configure': ['--disable-static'], 'deps': ['zlib-ng']},
    'expat': {'style': 'autoconf', 'configure': ['--without-examples', '--without-tests', '--without-docbook',
                                                 '--disable-static']},
    'libffi': {'style': 'autoconf', 'configure': ['--includedir=/usr/include', '--disable-multi-os-directory',
                                                  '--with-pic', '--disable-exec-static-tramp', '--disable-static']},
    'pcre2': {'style': 'autoconf', 'configure': [
        '--with-pic', '--enable-pcre2-16', '--enable-pcre2-32', '--enable-pcre2test-libedit',
        '--enable-pcre2grep-libz', '--enable-pcre2grep-libbz2', '--enable-newline-is-anycrlf', '--enable-jit',
        '--disable-static', '--disable-symvers'], 'deps': ['zlib-ng', 'bzip2', 'libedit']},
    'brotli': {'style': 'cmake', 'cmake': ['-DBROTLI_DISABLE_TESTS=ON']},
    'pixman': {'style': 'meson', 'meson': ['-Dgnu-inline-asm=enabled', '-Dlibpng=enabled', '-Dgtk=disabled',
                                           '-Dopenmp=disabled', '-Dtests=disabled', '-Ddemos=disabled'],
               'deps': ['libpng']},
    # (without HarfBuzz: cports' two-stage bootstrap avoided; HarfBuzz uses FreeType)
    'freetype': {'style': 'meson', 'meson': ['-Dbrotli=enabled', '-Dbzip2=enabled', '-Dharfbuzz=disabled',
                                             '-Dmmap=enabled', '-Dpng=enabled', '-Dtests=disabled', '-Dzlib=enabled'],
                 'deps': ['brotli', 'bzip2', 'libpng', 'zlib-ng']},
    'fribidi': {'style': 'meson', 'meson': ['-Ddocs=false', '-Dtests=false'], 'deps': []},
    # GLib's run-time checks answered for musl on x86-64 (its meson.build's cross properties)
    'glib': {'style': 'meson', 'meson': ['-Ddocumentation=false', '-Dintrospection=disabled', '-Dman-pages=disabled',
                                         '-Dselinux=disabled', '-Dsysprof=disabled', '-Dlibmount=disabled',
                                         '-Dtests=false', '-Dlibelf=disabled',
                                         '-Dnls=enabled'],      # its translations (glib20.mo), 2026-11-22: were off
             'cross_props': {'have_c99_vsnprintf': 'true', 'have_c99_snprintf': 'true',
                             'have_unix98_printf': 'true', 'growing_stack': 'false',
                             'have_strlcpy': 'true'},
             'hook': 'glib_tools', 'deps': ['libffi', 'pcre2', 'zlib-ng']},
    'harfbuzz': {'style': 'meson', 'meson': ['-Db_ndebug=true', '-Dcpp_std=c++17', '-Dcairo=disabled', '-Ddocs=disabled',
                                             '-Dfreetype=enabled', '-Dglib=enabled', '-Dgobject=disabled',
                                             '-Dgraphite2=disabled', '-Dicu=enabled', '-Dintrospection=disabled',
                                             '-Dtests=disabled', '-Dutilities=disabled'],
                 'deps': ['freetype', 'glib', 'icu']},   # (ICU: WebKit's harfbuzz-icu, X10a),
    # the fonts in /System/Fonts (D26); its cache on Data; gperf on the host (tools/hostw.py gperf)
    'fontconfig': {'style': 'autoconf', 'configure': [
        '--disable-static', '--disable-docs', '--disable-cache-build', '--with-cache-dir=/var/cache/fontconfig',
        '--with-default-fonts=/System/Fonts', '--with-add-fonts=no', '--sysconfdir=/etc', 'ac_cv_prog_GPERF=gperf',
        # its run-time checks, answered for musl
        'ac_cv_va_copy=C99', 'fc_cv_c99_vsnprintf=yes'],
        'deps': ['freetype', 'expat']},
    'cairo': {'style': 'meson', 'meson': ['-Dtee=enabled', '-Dspectre=disabled', '-Dtests=disabled',
                                          '-Ddefault_library=shared', '-Dxlib=disabled', '-Dxcb=disabled',
                                          '-Dfreetype=enabled', '-Dfontconfig=enabled', '-Dpng=enabled',
                                          '-Dzlib=enabled', '-Dglib=enabled', '-Dlzo=disabled', '-Dgtk_doc=false'],
              'deps': ['pixman', 'freetype', 'fontconfig', 'libpng', 'glib']},
    # Mozilla's certificate bundle (curl.se's): curl's path, and OpenSSL's default file linked to it
    'ca-certificates': {'style': 'custom'},
    'nghttp2': {'style': 'autoconf', 'configure': ['--enable-lib-only', '--disable-static']},
    # cports' options without c-ares (the threaded resolver), libpsl, libidn2, libssh2, HTTP/3, zstd
    'curl': {'style': 'autoconf', 'configure': [
        '--enable-ipv6', '--enable-threaded-resolver', '--enable-websockets', '--disable-ldap', '--disable-static',
        '--with-ca-bundle=/etc/ssl/certs/ca-certificates.crt', '--with-openssl', '--with-zlib', '--with-brotli',
        '--with-nghttp2', '--without-libpsl', '--without-libidn2', '--without-libssh2', '--without-zstd',
        'ac_cv_sizeof_off_t=8'], 'deps': ['openssl', 'zlib-ng', 'brotli', 'nghttp2']},
    # cports' options; no audio or video servers yet: GEM's video driver (X5h, the pre step), dummy and
    # offscreen (KMS: X7); ALSA (X5j: dlopen'd, the default device, dmix)
    'sdl3': {'style': 'cmake', 'pre': 'sdl3_gem', 'deps': ['cairo', 'freetype', 'fribidi', 'libdrm', 'alsa-lib'],
        'cmake': ['-DCMAKE_BUILD_TYPE=Release', '-DSDL_ALSA=ON', '-DSDL_ALSA_SHARED=OFF', '-DSDL_PULSEAUDIO=OFF', '-DSDL_PIPEWIRE=OFF', '-DSDL_JACK=OFF',
        '-DSDL_SNDIO=OFF', '-DSDL_X11=OFF', '-DSDL_WAYLAND=OFF', '-DSDL_KMSDRM=OFF', '-DSDL_OPENGL=OFF',
        '-DSDL_OPENGLES=OFF', '-DSDL_VULKAN=OFF', '-DSDL_DBUS=OFF', '-DSDL_IBUS=OFF', '-DSDL_LIBUDEV=OFF',
        '-DSDL_HIDAPI_LIBUSB=OFF', '-DSDL_LIBURING=OFF', '-DSDL_RPATH=OFF', '-DSDL_TESTS=OFF',
        '-DSDL_TEST_LIBRARY=OFF', '-DSDL_STATIC=OFF', '-DSDL_UNIX_CONSOLE_BUILD=ON']},
    # ---- X15, Atari games (D32) ----
    # SDL 2's calls over SDL3 (cports' defaults; no X11): libSDL2-2.0.so.0 dlopens libSDL3.so.0 -- GEM's window (SDL3's GEM
    # driver) and the full screen from the one SDL
    'sdl2-compat': {'style': 'cmake', 'deps': ['sdl3'],
        'cmake': ['-DCMAKE_BUILD_TYPE=Release', '-DSDL2COMPAT_TESTS=OFF', '-DSDL2COMPAT_STATIC=OFF', '-DSDL2COMPAT_X11=OFF']},
    # Hatari 2.6.1, the Atari ST/STE/TT/Falcon emulator (games boot in it; GEM68 runs GEM programs): SDL 2
    # (sdl2-compat), zlib (compressed disk images), libpng (screenshots), EmuTOS as its TOS; hmsa (.MSA <-> .ST) kept
    # for drive A:.  No X11, MIDI (PortMidi), IPF images (CapsImage), udev, disassembler (Capstone), Python tools,
    # man pages, or the shell helpers wanting mtools, mkdosfs and unzip
    'hatari': {'style': 'cmake', 'pre': 'hatari_cpu', 'deps': ['sdl2-compat', 'zlib-ng', 'libpng', 'emutos'],
        'cmake': ['-DCMAKE_BUILD_TYPE=Release', '-DENABLE_MAN_PAGES=0', '-DCMAKE_DISABLE_FIND_PACKAGE_X11=ON',
                  '-DCMAKE_DISABLE_FIND_PACKAGE_PortMidi=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_CapsImage=ON',
                  '-DCMAKE_DISABLE_FIND_PACKAGE_Udev=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_Capstone=ON',
                  '-DCMAKE_DISABLE_FIND_PACKAGE_Readline=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_Python=ON'],
        'remove': ['usr/bin/' + n for n in ('atari-convert-dir', 'atari-hd-image', 'hatari-prg-args', 'hatari_profile',
                                             'zip2st')] + ['usr/share/hatari/hconsole']},
    # EmuTOS 1.4's 1 MB ROM image as Hatari's own TOS (/System/share/hatari/tos.img, where Hatari looks first), its
    # licence and readme beside it
    'emutos': {'style': 'custom'},
    # ---- X5: GEM ----
    # sound (cports' options): every program's streams mixed by the default device, dmix (shared memory,
    # no server); libtos's <sound.h> and SDL's ALSA driver dlopen libasound.so.2
    'alsa-lib': {'style': 'autoconf', 'configure': [
        '--disable-alisp', '--disable-old-symbols', '--disable-python', '--with-versioned=no']},
    # libdrm's core and KMS for GEM's server (the GPU drivers' parts with Mesa, X7); no udev
    'libdrm': {'style': 'meson', 'meson': ['-Dudev=false', '-Dvalgrind=disabled', '-Dtests=false',
                                           '-Dradeon=disabled', '-Damdgpu=disabled', '-Dnouveau=disabled',
                                           '-Dvmwgfx=disabled', '-Dman-pages=disabled', '-Dcairo-tests=disabled'],
               'meson_x86_64': ['-Dintel=enabled', '-Dnouveau=enabled',   # (the Mac mini's Intel GPU; NVIDIA's: the
                                '-Damdgpu=enabled'],                      # MacBook Air 2010's GeForce 320M; AMD's
                                                                          # radeonsi and radv, X26a)
               'meson_aarch64': ['-Dintel=disabled', '-Dvc4=enabled'],    # (the Pi 4's VideoCore)
               'meson_arm': ['-Dintel=disabled', '-Dvc4=enabled'],        # (the 32-bit Pis' VideoCore IV, X18)
                'deps': ['libpciaccess']},
    # the PCI ids libdrm_intel asks for (mac0's VA-API driver); no scanpci, no zlib'd pci.ids
    'libpciaccess': {'style': 'meson', 'meson': ['-Dzlib=disabled']},
    # ---- X6: GTK 3 and what it needs (no X11, Wayland, GL, introspection or D-Bus) ----
    'libepoxy': {'style': 'meson', 'meson': ['-Ddocs=false', '-Dglx=no', '-Degl=yes', '-Dx11=false', '-Dtests=false'],
                 'deps': ['mesa']},   # (EGL: WPE's platform, X10c; Mesa's EGL headers)
    # the loaders built in (no loaders.cache to make on the machine): PNG and GIF; JPEG and TIFF later
    'gdk-pixbuf': {'style': 'meson', 'meson': [
        '-Dpng=enabled', '-Dgif=enabled', '-Djpeg=disabled', '-Dtiff=disabled', '-Dglycin=disabled',
        '-Dandroid=disabled', '-Dothers=disabled', '-Dbuiltin_loaders=all', '-Dintrospection=disabled', '-Dman=false',
        '-Dtests=false', '-Dinstalled_tests=false', '-Dgio_sniffing=false', '-Dthumbnailer=disabled'],
        'deps': ['glib', 'libpng']},
    # ATK alone (atk_only): GTK 3's accessibility interfaces without the D-Bus bridge
    'at-spi2-core': {'style': 'meson', 'meson': ['-Datk_only=true', '-Dintrospection=disabled', '-Ddocs=false',
                                                 '-Dx11=disabled', '-Duse_systemd=false', '-Dgtk2_atk_adaptor=false'],
                     'deps': ['glib']},
    'pango': {'style': 'meson', 'meson': [
        '-Dintrospection=disabled', '-Dbuild-testsuite=false', '-Dbuild-examples=false', '-Dfontconfig=enabled',
        '-Dfreetype=enabled', '-Dcairo=enabled', '-Dlibthai=disabled', '-Dxft=disabled', '-Dsysprof=disabled'],
        'deps': ['glib', 'harfbuzz', 'fribidi', 'cairo', 'fontconfig', 'freetype']},
    # GTK 3 on GEM alone (gemx_backend: recipes/gtk3, gem/gdk, gem/gtk); no X11, Wayland, Broadway, print
    # backends (GEM's own dialog), colord, cloud providers, tracker, introspection
    'gtk3': {'style': 'meson', 'pre': 'gtk3_gem', 'meson': [
        '-Dgemx_backend=true', '-Dx11_backend=false', '-Dwayland_backend=false', '-Dbroadway_backend=false',
        '-Dwin32_backend=false', '-Dquartz_backend=false',
        '-Dprint_backends=file', '-Dcolord=no', '-Dcloudproviders=false', '-Dtracker3=false', '-Dintrospection=false',
        '-Ddemos=false', '-Dexamples=false', '-Dtests=false', '-Dinstalled_tests=false', '-Dgtk_doc=false', '-Dman=false',
        '-Dxinerama=no'],
        'deps': ['glib', 'pango', 'gdk-pixbuf', 'at-spi2-core', 'libepoxy', 'cairo', 'fribidi', 'harfbuzz']},
    # Geany 2.1, the first GTK application (gtk0): Scintilla inside; no VTE or docs; its catalogues by tools/msgfmt.py
    'geany': {'style': 'autoconf', 'configure': [
        '--disable-vte', '--disable-api-docs', '--disable-html-docs', '--disable-pdf-docs',
        '--disable-gtkdoc-header', '--disable-binreloc', '--disable-static'],
        'install': ['desktop_DATA='],       # (its .desktop is msgfmt's, which the host lacks; GEM has bundles)
        'deps': ['gtk3']},
    # Midnight Commander (cports' options but S-Lang for its screen, as in the NetBSD edition: it knows xterm without a
    # terminfo database; no gpm)
    'slang': {'style': 'autoconf', 'in_tree': True, 'configure': ['--without-x', '--without-png', '--without-pcre',
                                                               '--without-onig', '--without-iconv', '--without-z',
                                                               ],
              'ldflags': ['-Wl,--undefined-version']},
    'libssh2': {'style': 'autoconf', 'configure': ['--disable-docker-tests', '--disable-static', '--with-crypto=openssl'],
                'deps': ['openssl', 'zlib-ng']},
    'mc': {'style': 'autoconf', 'configure': ['--with-screen=slang', '--without-x', '--without-gpm-mouse',
                                            '--disable-static'] + NLS_ON,       # (its translations, 2026-11-22)
           'deps': ['glib', 'slang', 'libssh2', 'e2fsprogs']},
    # ---- X7: the GPU ----
    # Mesa (the NetBSD edition's options, N12): EGL with the gemx platform (GL in GEM windows: recipes/mesa, the NetBSD
    # edition's patches), GLES, GBM.  The Pis without LLVM: their own drivers and softpipe.
    # X26a (G1), the PC: every PC GPU's driver -- GL iris (Intel Gen8 on), crocus (Gen4-Gen8: the Mac mini's HD 5000),
    # radeonsi (AMD GCN on, its shaders by ACO: GemX's LLVM has no AMDGPU back end), nouveau (NV30 to Ampere, the
    # MacBook Air's 320M an NV50), zink (GL on Vulkan), llvmpipe (the CPU, with LLVM: QEMU's GL), softpipe; Vulkan anv
    # (Intel Gen9 on), hasvk (Gen7-Gen8: the Mac mini's Haswell), radv (AMD), lavapipe (the CPU).  LLVM is GemX's
    # libLLVM.so.23.1 (the llvm package, tools/llvmconfig.py answering for it); the OpenCL C shaders of iris, anv and
    # hasvk by the build machine's mesa_clc and vtn_bindgen2, the Vulkan drivers' GLSL by its glslangValidator
    # (tools/mesaclc.py).  No RTTI: GemX's LLVM is built without -- so llvmpipe on LLVM's MCJIT (its ORC JIT code wants
    # dynamic_cast).
    # X26b: NVK too (Vulkan for NVIDIA from Turing, the GSP firmware's; its compiler NAK) -- partly Rust: GemX's Rust
    # 1.96.1 (tools/rust.py) for the driver, the build machine's for its proc macros, bindgen for its bindings
    # (tools/bindgen.py), the crates Mesa's wraps name from pkg/mesa-crates in its packagecache.
    'mesa': {'style': 'meson', 'meson': [
        '-Db_ndebug=true', '-Dplatforms=gemx',
        '-Degl-native-platform=gemx', '-Degl=enabled', '-Dgles1=disabled', '-Dgles2=enabled', '-Dopengl=true',
        '-Dglx=disabled', '-Dgbm=enabled', '-Dglvnd=disabled', '-Dshader-cache=disabled',
        '-Dzstd=disabled', '-Dxmlconfig=disabled', '-Dexpat=disabled', '-Dvalgrind=disabled',
        '-Dlibunwind=disabled', '-Dlmsensors=disabled', '-Dbuild-tests=false', '-Dtools=', '-Dgallium-va=disabled',
        '-Dgallium-extra-hud=false', '-Dmicrosoft-clc=disabled', '-Dintel-rt=disabled',
        '-Dzlib=disabled', '-Dspirv-tools=disabled', '-Dexecmem=false', '-Dselinux=false',
        '-Dvideo-codecs=', '-Dperfetto=false', '-Ddisplay-info=disabled'],
        'meson_x86_64': ['-Dgallium-drivers=iris,crocus,radeonsi,nouveau,zink,llvmpipe,softpipe',
                         '-Dvulkan-drivers=intel,intel_hasvk,amd,nouveau,swrast', '-Dintel-elk=true',
                         '-Dllvm=enabled', '-Dshared-llvm=enabled', '-Dllvm-orcjit=false', '-Damd-use-llvm=false',
                         '-Dcpp_rtti=false', '-Dmesa-clc=system', '-Dprecomp-compiler=system'],
        # (the NetBSD edition's way: no LLVM, so no mesa_clc -- crocus's OpenCL helper hand-written)
        'meson_aarch64': ['-Dgallium-drivers=v3d,vc4,softpipe', '-Dvulkan-drivers=', '-Dllvm=disabled',
                          '-Dmesa-clc=auto'],                                         # (the Pi 4's V3D and VC4)
        'meson_arm': ['-Dgallium-drivers=vc4,softpipe', '-Dvulkan-drivers=', '-Dllvm=disabled',
                      '-Dmesa-clc=auto'],                                             # (the Pi 1 to 3's VC4, D37)
        # (X27e: the 32-bit PC's Pentium M era -- r300 for the Radeon 9500 to X1950, softpipe; no LLVM, so neither
        # i915, which needs it, nor r300's fast vertex path on IGPs)
        'meson_i386': ['-Dgallium-drivers=r300,softpipe', '-Dvulkan-drivers=', '-Dllvm=disabled',
                       '-Dmesa-clc=auto'],
        # (X27h: RISC-V 64 -- virgl for QEMU's virtio-gpu, etnaviv for the boards' Vivante GPUs (its build wants
        # Python's pycparser in the tools venv), softpipe; no LLVM)
        'meson_riscv64': ['-Dgallium-drivers=virgl,etnaviv,softpipe', '-Dvulkan-drivers=', '-Dllvm=disabled',
                          '-Dmesa-clc=auto'],
        'mesa_tools_x86_64': True,
        'deps': ['libdrm'], 'deps_x86_64': ['llvm', 'vulkan-loader', 'libelf']},
    # X26a: GemX's LLVM for Mesa (llvmpipe, lavapipe): tools/devkit.py's libLLVM.so.23.1 in /System/lib, now the
    # system's (the Developer component's clang links the same file), and its headers for the build
    'llvm': {'style': 'custom', 'nosrc': True},
    # X26a: libelf (elfutils' alone) for radeonsi and radv
    'libelf': {'style': 'custom', 'pin': ('host', 'elfutils'), 'deps': ['zlib-ng']},
    # X26a: Vulkan's loader, libvulkan.so.1: the drivers' lists in /usr/share/vulkan/icd.d (/System/share); no X11,
    # Wayland or DirectFB surfaces (a GEM window's Vulkan comes later), its headers for the build alone
    'vulkan-headers': {'style': 'cmake', 'cmake': ['-DVULKAN_HEADERS_ENABLE_MODULE=OFF',
                                                   '-DVULKAN_HEADERS_ENABLE_TESTS=OFF'],
                       'remove': ['usr/share/vulkan/registry']},
    'vulkan-loader': {'style': 'cmake', 'cmake': [
        '-DCMAKE_BUILD_TYPE=Release', '-DBUILD_TESTS=OFF', '-DBUILD_WSI_XCB_SUPPORT=OFF', '-DBUILD_WSI_XLIB_SUPPORT=OFF',
        '-DBUILD_WSI_WAYLAND_SUPPORT=OFF', '-DBUILD_WSI_DIRECTFB_SUPPORT=OFF', '-DLOADER_CODEGEN=OFF'],
        'deps': ['vulkan-headers']},
    # video (cports' options, no X11, GLX or Wayland): VA-API's library and FFmpeg on it (tools/pkg.py's build_ffmpeg)
    'libva': {'style': 'meson', 'meson': ['-Dwith_x11=no', '-Dwith_glx=no', '-Dwith_wayland=no', '-Denable_docs=false'],
              'ldflags': ['-Wl,--undefined-version'], 'deps': ['libdrm']},
    'ffmpeg': {'style': 'custom', 'deps': ['libva', 'libdrm', 'zlib-ng']},
    # Intel's VA-API driver for Gen4-Gen9 (i965_drv_video.so: the Mac mini's HD 5000 decodes and encodes H.264,
    # MPEG-2, VC-1, JPEG); libva's driver folder /System/lib/dri; no X11 or Wayland
    'intel-vaapi-driver': {'style': 'meson', 'meson': ['-Dwith_x11=no', '-Dwith_wayland=no', '-Denable_tests=false'],
                           'deps': ['libva', 'libdrm']},
    # ---- X8: admin and hardening ----
    # the firewall (cports' options, but no JSON, mini-gmp in place of GMP, no man pages or Python)
    'libmnl': {'style': 'autoconf', 'configure': ['--disable-static']},
    'libnftnl': {'style': 'autoconf', 'configure': ['--disable-static'], 'deps': ['libmnl']},
    'nftables': {'style': 'autoconf', 'configure': ['--with-cli=editline', '--without-json', '--with-mini-gmp',
                                                  '--disable-man-doc', '--disable-python', '--disable-static'],
                 'deps': ['libnftnl', 'libedit']},
    # ---- X9: network, media, printing ----
    # Wi-Fi: netlink's library and wpa_supplicant (cports' versions; the build's .config GemX's own:
    # nl80211, WPA2/WPA3, enterprise EAP, the control socket and AP mode; no D-Bus, smart cards, P2P, WPS)
    # (configure looks for flex and bison without .exe: named whole)
    'libnl': {'style': 'autoconf', 'configure': [
        '--disable-static', '--disable-cli',
        'FLEX=' + os.path.join(hostw.HOST, 'bin', 'win_flex.exe').replace('\\', '/'),
        'YACC=' + os.path.join(hostw.HOST, 'bin', 'win_bison.exe').replace('\\', '/')], 'deps': ['fortify-headers']},
    'wpa_supplicant': {'style': 'custom', 'deps': ['libnl', 'openssl']},
    # X9e: the Developer component's make (tools/devkit.py): GNU make, the source the host's make is built from
    'make': {'style': 'autoconf', 'pin': ('host', 'make-4.4.1'), 'configure': [*NLS_ON, '--without-guile', ],
             'deps': ['fortify-headers']},
    # A12: binaryen for the Developer component's web kit (tools/devkit.py): wasm-opt (Asyncify) and
    # wasm-emscripten-finalize, the steps of an Emscripten link after wasm-ld; the commit AESBuilder's Emscripten
    # (emsdk 7.0.4) has, its tools on libbinaryen.so, no tests
    'binaryen': {'style': 'cmake', 'cmake': ['-DBUILD_TESTS=OFF', '-DENABLE_WERROR=OFF',
                                             '-DBYN_ENABLE_ASSERTIONS=OFF',
                                             '-DCMAKE_BUILD_TYPE=Release']},
    # ---- X10a: WPE WebKit's libraries (the NetBSD edition's N12b versions; cports' options) ----
    'libjpeg-turbo': {'style': 'cmake', 'cmake': ['-DENABLE_STATIC=OFF', '-DWITH_JAVA=OFF',
                                                  '-DWITH_SIMD=OFF']},     # (SIMD needs nasm)
    'libwebp': {'style': 'cmake', 'cmake': ['-DBUILD_SHARED_LIBS=ON', '-DWEBP_BUILD_ANIM_UTILS=OFF',
                                            '-DWEBP_BUILD_CWEBP=OFF', '-DWEBP_BUILD_DWEBP=OFF',
                                            '-DWEBP_BUILD_GIF2WEBP=OFF', '-DWEBP_BUILD_IMG2WEBP=OFF',
                                            '-DWEBP_BUILD_VWEBP=OFF', '-DWEBP_BUILD_WEBPINFO=OFF',
                                            '-DWEBP_BUILD_WEBPMUX=OFF', '-DWEBP_BUILD_EXTRAS=OFF']},
    'lcms2': {'style': 'autoconf', 'configure': ['--disable-static']},
    'woff2': {'style': 'cmake', 'cmake': ['-DBUILD_SHARED_LIBS=ON', '-DCMAKE_POLICY_VERSION_MINIMUM=3.5'],
              'deps': ['brotli']},
    'libxml2': {'style': 'autoconf', 'configure': ['--disable-static', '--without-python', '--with-threads',
                                                   '--without-icu'], 'deps': ['zlib-ng', 'xz']},
    'libxslt': {'style': 'autoconf', 'configure': ['--disable-static', '--without-python', '--without-crypto'],
                'deps': ['libxml2']},
    'libtasn1': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-doc']},
    'libgpg-error': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-static', '--disable-doc', '--disable-tests',
                                                        '--enable-install-gpg-error-config']},
    # (gpgrt-config found in the sysroot, libgpg-error's: configure looks in PREFIX/bin)
    'libgcrypt': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-doc', '--disable-padlock-support',
                                                     '--with-libgpg-error-prefix=' + S.replace('\\', '/') + '/usr'],
                  'deps': ['libgpg-error']},
    'sqlite': {'style': 'custom'},
    'icu': {'style': 'custom'},
    # the MIME types by name (GIO's, WebKit's: a file: page's type), the database's text files
    'shared-mime-info': {'style': 'custom'},
    # ---- X11a: the applications' libraries ----
    'librsvg': {'style': 'custom', 'deps': ['cairo', 'pango', 'gdk-pixbuf', 'libxml2', 'glib', 'harfbuzz', 'freetype', 'fontconfig']},
    # structured files for AbiWord and Gnumeric: zip, OLE2, ODF and OOXML packages
    'libgsf': {'style': 'autoconf', 'configure': [*NLS_ON, '--disable-static', '--without-gdk-pixbuf', '--disable-introspection',
                                                  ], 'deps': ['glib', 'libxml2', 'zlib-ng', 'bzip2']},
    # spelling: the library (its tools beside it), Enchant over it; the dictionaries are LibreOffice's (dicts)
    'hunspell': {'style': 'custom'},
    'dicts': {'style': 'custom', 'pin': ('libreoffice-26.8.3', 'dictionaries')},
    # X11d0: IANA's time zones, compiled, in /usr/share/zoneinfo (musl's /etc/localtime, libical's zones)
    'tzdata': {'style': 'custom', 'pin': ('tzdata', 'tzdata-')},
    # System Info's names (2026-12-09): hwdata's PCI, USB and PnP tables in /usr/share/hwdata
    'hwdata': {'style': 'custom'},
    # ---- X11b: goffice and Gnumeric (D23; the NetBSD edition's N17b1): GTK 3, no Python, Perl or databases ----
    'goffice': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-introspection', '--with-gtk',
                                                  '--without-lasem', '--with-config-backend=keyfile',
                                                  ] + INTLTOOL,
                'deps': ['gtk3', 'libgsf', 'librsvg', 'libxslt', 'libxml2']},
    'gnumeric': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-introspection', '--with-gtk',
                                                   '--without-python', '--without-perl', '--without-gda',
                                                   '--without-psiconv', '--without-paradox', '--disable-schemas-compile',
                                                   'PERL=' + os.path.join(hostw.HOST, 'bin', 'intltool-perl').replace(chr(92), '/'),
                                                   'YACC=' + os.path.join(hostw.BIN, 'win_bison.exe').replace(chr(92), '/') + ' -y',
                                                   ] + INTLTOOL,
                 # (configure takes pkg-config's /usr/bin path for it: the host's wrapper given to make)
                 # (and its plugins' version put in by Perl: the wrapper that runs Git's, a path without spaces)
                 'make_args': ['GLIB_COMPILE_RESOURCES=' + os.path.join(hostw.HOST, 'bin', 'glib-compile-resources').replace(chr(92), '/'),
                               'PERL=' + os.path.join(hostw.HOST, 'bin', 'intltool-perl').replace(chr(92), '/'),
                               'HELP_LINGUAS='],     # (GNOME Help's translations: no itstool, no Yelp)
                 'deps': ['goffice']},
    # ---- X11b2: wv and AbiWord without configure (tools/abiword.py; the NetBSD edition's N17b2) ----
    'wv': {'style': 'custom', 'deps': ['libgsf', 'libxml2', 'glib']},
    'abiword': {'style': 'custom', 'deps': ['wv', 'goffice', 'enchant', 'librsvg', 'libxslt', 'fribidi', 'gtk3',
                                            'libjpeg-turbo', 'libpng']},
    # ---- X11g: Movies -- libmpv on libplacebo, libass, libunibreak (cports' versions; no GPU APIs of mpv's own:
    #      Movies draws libmpv's software render API's frames in its GEM window); VA-API's decoding with its frames
    #      copied back (vaapi-copy): mpv's drm feature, on libdisplay-info (its PnP names hwdata's pnp.ids) ----
    'libdisplay-info': {'style': 'meson', 'pre': 'hwdata_pnp'},
    'libunibreak': {'style': 'autoconf', 'configure': ['--disable-static']},
    'libass': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-asm', '--enable-fontconfig',
                                                  '--disable-coretext', '--disable-directwrite', '--enable-libunibreak'],
               'deps': ['freetype', 'fribidi', 'harfbuzz', 'fontconfig', 'libunibreak']},
    # libplacebo: its CPU parts alone (mpv's core needs it): no Vulkan, OpenGL, D3D11 or shader compilers; fast_float
    # in its 3rdparty folder (a git submodule, its archive's own)
    'libplacebo': {'style': 'meson', 'pre': 'placebo_ff', 'meson': [
        '-Dvulkan=disabled', '-Dopengl=disabled', '-Dd3d11=disabled', '-Dshaderc=disabled', '-Dglslang=disabled',
        '-Dlcms=enabled', '-Dxxhash=disabled', '-Dlibdovi=disabled', '-Dunwind=disabled', '-Ddemos=false',
        '-Dtests=false', '-Dbench=false', '-Dfuzz=false'],
        'deps': ['lcms2']},
    'mpv': {'style': 'meson', 'meson': [
        '-Dlibmpv=true', '-Dcplayer=false', '-Dbuild-date=false', '-Dtests=false', '-Dmanpage-build=disabled',
        '-Dhtml-build=disabled', '-Dpdf-build=disabled', '-Dlua=disabled', '-Djavascript=disabled',
        '-Dcplugins=disabled', '-Dalsa=enabled', '-Dlibarchive=enabled', '-Dlcms2=enabled', '-Dzlib=enabled',
        '-Diconv=enabled', '-Dvaapi=enabled', '-Dvaapi-drm=enabled', '-Ddrm=enabled', '-Dgbm=disabled',
        '-Dgl=disabled',
        '-Degl=disabled', '-Dvulkan=disabled', '-Dx11=disabled', '-Dwayland=disabled', '-Dsdl2-audio=disabled',
        '-Dsdl2-video=disabled', '-Dsdl2-gamepad=disabled', '-Dpulse=disabled', '-Dpipewire=disabled',
        '-Djack=disabled', '-Dopenal=disabled', '-Doss-audio=disabled', '-Dcaca=disabled', '-Dsixel=disabled',
        '-Dlibbluray=disabled', '-Ddvdnav=disabled', '-Dcdda=disabled', '-Duchardet=disabled',
        '-Drubberband=disabled', '-Dvapoursynth=disabled', '-Dzimg=disabled', '-Dvdpau=disabled',
        '-Ddvbin=disabled', '-Djpeg=enabled'],
        'deps': ['ffmpeg', 'libass', 'libplacebo', 'alsa-lib', 'libarchive', 'lcms2', 'libva', 'libdrm',
                 'libdisplay-info', 'libjpeg-turbo', 'zlib-ng']},

    # ---- X11f4: archives -- libarchive (the Desktop's through Archives) and bsdtar ----
    'libarchive': {'style': 'autoconf', 'configure': [
        '--disable-static', '--enable-bsdtar=shared', '--disable-bsdcpio', '--disable-bsdcat', '--disable-bsdunzip',
        '--with-zlib', '--with-bz2lib', '--with-lzma', '--with-openssl', '--without-xml2', '--without-expat',
        '--without-lz4', '--without-zstd', '--without-lzo2', '--without-libb2', '--without-nettle',
        '--without-mbedtls', '--without-cng', '--enable-acl', '--enable-xattr'],
        'hook': 'libarchive_tar', 'deps': ['zlib-ng', 'bzip2', 'xz', 'openssl', 'acl', 'attr']},
    # ---- X11c: Claws Mail 4.3.1 on GnuTLS (nettle, GMP) and libetpan; the NetBSD edition's N17c ----
    # GMP's C alone (pkgsrc's generic MPN_PATH, as the NetBSD edition's); its table generators built for the host and run
    'gmp': {'style': 'autoconf', 'pre': 'm4', 'configure': ['--disable-static', '--disable-assembly', '--disable-cxx',
                                                           '--without-readline']},
    # nettle's x86-64 assembly kept (m4), chosen at run time; no OpenSSL glue, no manual
    'nettle': {'style': 'autoconf', 'pre': 'm4', 'configure': ['--disable-static', '--disable-openssl',
                                                              '--disable-documentation', '--enable-fat'],
               'deps': ['gmp']},
    # Claws' TLS: no p11-kit, TPM, IDN, DANE, compression, tools, C++ or Guile; its own libunistring; the
    # system's certificates
    'gnutls': {'style': 'autoconf', 'configure': [*NLS_ON, 
        '--disable-static', '--disable-openssl-compatibility', '--without-idn', '--without-tpm', '--without-tpm2',
        '--without-p11-kit', '--disable-libdane', '--without-brotli', '--without-zstd', '--with-included-unistring',
        '--disable-tools', '--disable-cxx', '--disable-doc', '--disable-tests', '--disable-manpages',
        '--disable-guile', '--disable-full-test-suite', '--disable-valgrind-tests',
        '--with-default-trust-store-file=/System/Settings/ssl/cert.pem'],
        'deps': ['nettle', 'libtasn1', 'zlib-ng']},
    # the HTML5 parser of Claws' litehtml viewer
    'gumbo': {'style': 'meson', 'meson': ['-Dtests=false']},
    # IMAP, POP3, NNTP and SMTP: a git tag without configure, built from its Makefile.am files (tools/mail.py)
    'libetpan': {'style': 'custom', 'deps': ['openssl', 'zlib-ng']},
    # Mail: GTK 3, GnuTLS, libetpan, Enchant, OAuth2, librsvg; of the plugins the litehtml viewer alone (HTML mail)
    'claws': {'style': 'autoconf', 'configure': [
        '--disable-static', '--enable-gnutls', '--enable-libetpan', '--enable-enchant', '--enable-ipv6',
        '--enable-oauth2', '--enable-svg', '--disable-compface', '--disable-libsm', '--disable-startup-notification',
        '--disable-dbus', '--disable-ldap', '--disable-jpilot', '--disable-networkmanager', '--disable-manual',
        '--disable-valgrind', '--disable-tests', '--disable-alternate-addressbook', '--disable-crash-dialog',
        '--enable-litehtml_viewer-plugin', 'ac_cv_path_GPGME_CONFIG=no', 'ac_cv_path_GNOME_CONFIG=no',
        # (REAL_CXX: AC_PATH_PROG of $CXX, which carries its options here -- the compiler is there)
        'ac_cv_path_REAL_CXX=clang++'] +
        ['--disable-%s-plugin' % p for p in (
            'acpi_notifier address_keeper archive att_remover attachwarner bogofilter bsfilter clamd dillo fancy '
            'fetchinfo keyword_warner libravatar mailmbox managesieve newmail notification pdf_viewer perl python '
            'pgpcore pgpmime pgpinline rssyl smime spamassassin spam_report tnef_parse vcalendar demo').split()] +
        INTLTOOL,
        'deps': ['gtk3', 'gnutls', 'libetpan', 'enchant', 'librsvg', 'gumbo', 'libxml2']},
    'enchant': {'style': 'autoconf', 'configure': ['--disable-static', '--with-hunspell', '--without-aspell',
                                                   '--without-nuspell', '--without-hspell', '--without-voikko',
                                                   '--without-zemberek', '--without-applespell', '--disable-relocatable'],
                'make_args': ['nodist_doc_DATA='],          # (its HTML manual is groff's, which the host has not)
                'deps': ['glib', 'hunspell']},
    # iCalendar (Calendar, Reminders): the C library alone; the zones the system's
    'libical': {'style': 'cmake', 'cmake': ['-DSHARED_ONLY=ON', '-DWITH_CXX_BINDINGS=OFF', '-DICAL_GLIB=OFF',
                                            '-DICAL_BUILD_DOCS=OFF', '-DGOBJECT_INTROSPECTION=OFF',
                                            '-DLIBICAL_BUILD_TESTING=OFF', '-DUSE_BUILTIN_TZDATA=OFF',
                                            '-DCMAKE_DISABLE_FIND_PACKAGE_ICU=ON', '-DCMAKE_DISABLE_FIND_PACKAGE_BDB=ON',
                                            '-DPERL_EXECUTABLE=C:/Program Files/Git/usr/bin/perl.exe']},
    'openjpeg': {'style': 'cmake', 'cmake': ['-DBUILD_CODEC=OFF', '-DBUILD_STATIC_LIBS=OFF', '-DBUILD_TESTING=OFF',
                                             '-DBUILD_DOC=OFF']},
    # PDF for Preview (poppler-glib, cairo) and the office programs' import: no utilities, C++ or Qt wrappers,
    # Boost, NSS, GPGME, TIFF or curl; fonts through fontconfig, JPEG libjpeg-turbo's, JPEG 2000 OpenJPEG's
    'poppler': {'style': 'cmake', 'pre': 'poppler_mkenums', 'cmake': [
        '-DENABLE_UTILS=OFF', '-DENABLE_CPP=OFF', '-DENABLE_QT5=OFF', '-DENABLE_QT6=OFF', '-DENABLE_BOOST=OFF',
        '-DENABLE_NSS3=OFF', '-DENABLE_GPGME=OFF', '-DENABLE_LIBTIFF=OFF', '-DENABLE_LIBCURL=OFF', '-DENABLE_GLIB=ON',
        '-DENABLE_GOBJECT_INTROSPECTION=OFF', '-DENABLE_LCMS=ON', '-DENABLE_LIBOPENJPEG=openjpeg2',
        '-DENABLE_DCTDECODER=libjpeg', '-DENABLE_GTK_DOC=OFF', '-DBUILD_GTK_TESTS=OFF', '-DBUILD_MANUAL_TESTS=OFF',
        '-DBUILD_CPP_TESTS=OFF', '-DBUILD_QT5_TESTS=OFF', '-DBUILD_QT6_TESTS=OFF', '-DENABLE_ZLIB=ON'],
        'deps': ['cairo', 'glib', 'fontconfig', 'freetype', 'libjpeg-turbo', 'openjpeg', 'lcms2', 'libpng']},
    # WPE's keyboard: its keymaps compiled from XKB's rules (WPE platform API); no X11, Wayland, tools or registry
    'libxkbcommon': {'style': 'meson', 'meson': ['-Denable-x11=false', '-Denable-wayland=false', '-Denable-docs=false',
                                                 '-Denable-tools=false', '-Denable-xkbregistry=false',
                                                 '-Denable-bash-completion=false']},
    'wpe': {'style': 'custom', 'pin': ('wpe', 'wpewebkit-2.54.5'),
            'deps': ['icu', 'harfbuzz', 'libsoup', 'libxml2', 'libxslt', 'sqlite', 'libjpeg-turbo', 'libwebp', 'lcms2',
                     'woff2', 'libgcrypt', 'libtasn1', 'gstreamer', 'gst-plugins-base', 'gst-plugins-good',
                     'gst-plugins-bad', 'gst-libav', 'libepoxy', 'mesa', 'libxkbcommon', 'libseccomp', 'bubblewrap']},
    # ---- X14: WebKit's sandbox -- bubblewrap (bwrap) for the web processes, libseccomp for WebKit's filter;
    #      libcap only as bwrap's static library (its capability calls and names), not installed on the disk ----
    'libcap': {'style': 'custom'},
    'libseccomp': {'style': 'autoconf', 'configure': ['--disable-static', '--disable-python',
                                                      'GPERF=' + os.path.join(hostw.BIN, 'gperf.exe').replace('\\', '/')],
                   'deps': ['fortify-headers']},
    'bubblewrap': {'style': 'meson', 'meson': ['-Dman=disabled', '-Dselinux=disabled', '-Dtests=false',
                                               '-Dbash_completion=disabled', '-Dzsh_completion=disabled', '-Dassume_kernel=6.18.0',
                                               '-Dpython=' + sys.executable.replace('\\', '/')],
                   'deps': ['libcap']},
    'libpsl': {'style': 'meson', 'meson': ['-Druntime=no', '-Dbuiltin=true', '-Dtests=false', '-Ddocs=false']},
    'glib-networking': {'style': 'meson', 'meson': ['-Dgnutls=disabled', '-Dopenssl=enabled', '-Dlibproxy=disabled',
                                                    '-Dgnome_proxy=disabled', '-Dinstalled_tests=false'],
                        'deps': ['glib', 'openssl']},
    'libsoup': {'style': 'meson', 'meson': ['-Dtests=false', '-Dautobahn=disabled', '-Dsysprof=disabled',
                                            '-Dvapi=disabled', '-Dintrospection=disabled', '-Ddocs=disabled',
                                            '-Dgssapi=disabled', '-Dntlm=disabled', '-Dbrotli=enabled',
                                            '-Dpkcs11_tests=disabled', '-Dtls_check=false'],
                'deps': ['glib', 'glib-networking', 'libpsl', 'nghttp2', 'sqlite', 'brotli']},
    # ---- X10b: GStreamer 1.28.10 (the NetBSD edition's N12b5 choices; ALSA in place of OSS, VA-API's decoders, gst-libav's
    #      FFmpeg for the rest) ----
    'gstreamer': {'style': 'meson', 'meson': [
        '-Dtests=disabled', '-Dexamples=disabled', '-Dbenchmarks=disabled', '-Dintrospection=disabled',
        '-Dnls=enabled', '-Ddoc=disabled', '-Dlibunwind=disabled', '-Dlibdw=disabled', '-Dptp-helper=disabled',
        '-Dbash-completion=disabled', '-Dcheck=disabled', '-Dtools=enabled'], 'deps': ['glib']},
    'gst-plugins-base': {'style': 'meson', 'meson': [
        '-Dauto_features=disabled', '-Dapp=enabled', '-Daudioconvert=enabled', '-Daudiomixer=enabled',
        '-Daudioresample=enabled', '-Daudiotestsrc=enabled', '-Dcompositor=enabled', '-Dencoding=enabled',
        '-Dgio=enabled', '-Dgio-typefinder=enabled', '-Doverlaycomposition=enabled', '-Dpbtypes=enabled',
        '-Dplayback=enabled', '-Drawparse=enabled', '-Dtypefind=enabled', '-Dvideoconvertscale=enabled',
        '-Dvideorate=enabled', '-Dvideotestsrc=enabled', '-Dvolume=enabled', '-Dalsa=enabled', '-Dgl=enabled',
        '-Dgl_api=gles2', '-Dgl_platform=egl', '-Dgl_winsys=egl', '-Dtools=enabled', '-Dexamples=disabled',
        '-Dtests=disabled', '-Dintrospection=disabled', '-Dnls=enabled', '-Ddoc=disabled', '-Dorc=disabled'],
        'deps': ['gstreamer', 'alsa-lib', 'mesa']},
    'gst-plugins-good': {'style': 'meson', 'meson': [
        '-Dauto_features=disabled', '-Dautodetect=enabled', '-Disomp4=enabled', '-Dmatroska=enabled',
        '-Daudioparsers=enabled', '-Dwavparse=enabled', '-Did3demux=enabled', '-Dapetag=enabled', '-Daudiofx=enabled',
        '-Dexamples=disabled', '-Dtests=disabled', '-Dnls=enabled', '-Ddoc=disabled', '-Dorc=disabled'],
        # (the Pis' VideoCore by bcm2835-codec: v4l2h264dec, a stateful memory-to-memory decoder, X18d2)
        'meson_arm': ['-Dv4l2=enabled', '-Dv4l2-gudev=disabled', '-Dv4l2-libv4l2=disabled'],
        'deps': ['gst-plugins-base']},
    'gst-plugins-bad': {'style': 'meson', 'meson': [
        '-Dauto_features=disabled', '-Dvideoparsers=enabled', '-Ddebugutils=enabled', '-Dsubenc=enabled',
        '-Dva=enabled', '-Dexamples=disabled', '-Dtests=disabled', '-Dnls=enabled', '-Ddoc=disabled',
        '-Dorc=disabled', '-Dintrospection=disabled', '-Dtools=disabled'],
        'deps': ['gst-plugins-base', 'libva', 'libdrm']},
    'gst-libav': {'style': 'meson', 'meson': ['-Ddoc=disabled', '-Dtests=disabled'],
                  'deps': ['gst-plugins-base', 'ffmpeg']},
    # the system's OpenSSL 3 (the NetBSD edition's D9 carried over); the host tools pin its source
    'openssl': {'style': 'custom', 'pin': ('host', 'openssl-3.6.5'), 'deps': ['zlib-ng']},
}


# ---- recipe hooks (cports' install functions, as Python) --------------------------------------------
def cports_file(path):
    """A file from the pinned cports tree (main/NAME/files/...)."""
    tgz = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'cports'][0]
    with tarfile.open(tgz) as t:
        top = t.getnames()[0].split('/')[0]
        return t.extractfile(top + '/' + path).read()


def put(dest, rel, data, mode=None):
    p = os.path.join(dest, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, 'wb').write(data)


def link(dest, rel, target):
    p = os.path.join(dest, *rel.split('/'))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    if os.path.lexists(p):
        os.remove(p)
    os.symlink(target, p)


def build_bzip2(src, obj, dest, env, runner):
    make = os.path.join(hostw.BIN, 'make.exe')
    cc = env['CC']
    flags = ['CC=' + cc, 'AR=llvm-ar', 'RANLIB=llvm-ranlib', 'CFLAGS=' + env['CFLAGS'] + ' -D_FILE_OFFSET_BITS=64',
             'LDFLAGS=' + env['LDFLAGS']]
    runner([make, '-f', 'Makefile-libbz2_so'] + flags, src)
    runner([make, 'bzip2recover', 'libbz2.a'] + flags, src)
    put(dest, 'usr/bin/bzip2', open(os.path.join(src, 'bzip2-shared'), 'rb').read())
    put(dest, 'usr/bin/bzip2recover', open(os.path.join(src, 'bzip2recover'), 'rb').read())
    for a in ('bunzip2', 'bzcat'):
        link(dest, 'usr/bin/' + a, 'bzip2')
    put(dest, 'usr/lib/libbz2.so.1.0.8', open(os.path.join(src, 'libbz2.so.1.0.8'), 'rb').read())
    for a in ('libbz2.so', 'libbz2.so.1', 'libbz2.so.1.0'):
        link(dest, 'usr/lib/' + a, 'libbz2.so.1.0.8')
    put(dest, 'usr/lib/libbz2.a', open(os.path.join(src, 'libbz2.a'), 'rb').read())
    put(dest, 'usr/include/bzlib.h', open(os.path.join(src, 'bzlib.h'), 'rb').read())


def build_libcap(src, obj, dest, env, runner):
    """libcap 2.78 as a static library only (X14: bubblewrap's capget/capset and capability names): its Makefile's
    generated headers made here -- cap_names.list.h from its own uapi capability.h (the Makefile's egrep and sed),
    cap_names.h as its _makenames writes it -- the library's files compiled as its Makefile does, without gperf
    (cap_text.c's plain lookup) and without libpsx (_LIBPSX_PTHREAD_LINKAGE: its weak calls)."""
    import re
    d = os.path.join(src, 'libcap')
    uapi = open(os.path.join(d, 'include', 'uapi', 'linux', 'capability.h'), encoding='utf-8').read()
    # (the names whole, cap_sys_time, as the Makefile's sed keeps them -- without cap_ cap_from_text knew none, X28g)
    caps = [(n.lower(), int(v)) for n, v in re.findall(r'^#define\s+(CAP_\S+)\s+([0-9]+)\s*$', uapi, re.M)]
    open(os.path.join(d, 'cap_names.list.h'), 'w', newline='\n').write(''.join('{"%s",%d},\n' % c for c in caps))
    bits = max(v for _, v in caps) + 1
    names = dict((v, n) for n, v in caps)
    h = ['/*\n * DO NOT EDIT: this file is generated automatically from\n *\n *     <uapi/linux/capability.h>\n */\n\n',
         '#define __CAP_BITS       %d\n#define __CAP_NAME_SIZE  %d\n\n' % (bits, max(len(n) for n, _ in caps) + 1),
         '#ifdef LIBCAP_PLEASE_INCLUDE_ARRAY\n#define LIBCAP_CAP_NAMES { \\\n']
    h += ['      /* %d */\t"%s", \\\n' % (i, names[i]) if i in names else
          '      /* %d */\tNULL,\t\t/* - presently unused */ \\\n' % i for i in range(bits)]
    h.append('  }\n#endif /* LIBCAP_PLEASE_INCLUDE_ARRAY */\n\n/* END OF FILE */\n')
    open(os.path.join(d, 'cap_names.h'), 'w', newline='\n').write(''.join(h))
    cc = env['CC'].split() + env['CFLAGS'].split() + ['-fPIC', '-D_LIBPSX_PTHREAD_LINKAGE', '-D_LARGEFILE64_SOURCE',
                                                      '-D_FILE_OFFSET_BITS=64', '-Iinclude', '-I.']
    objs = []
    for f in ('cap_alloc', 'cap_proc', 'cap_extint', 'cap_flag', 'cap_text', 'cap_file', 'cap_syscalls'):
        o = os.path.join(obj, f + '.o')
        runner(cc + ['-c', f + '.c', '-o', o], d)
        objs.append(o)
    a = os.path.join(obj, 'libcap.a')
    runner(['llvm-ar', 'rcs', a] + objs, d)
    put(dest, 'usr/lib/libcap.a', open(a, 'rb').read())
    for hdr in ('capability.h', 'securebits.h'):
        put(dest, 'usr/include/sys/' + hdr, open(os.path.join(d, 'include', 'sys', hdr), 'rb').read())
    put(dest, 'usr/lib/pkgconfig/libcap.pc', b'prefix=/usr\nexec_prefix=/usr\nlibdir=/usr/lib\nincludedir=/usr/include\n\n'
        b'Name: libcap\nDescription: libcap - linux capabilities library\nVersion: 2.78\nLibs: -L${libdir} -lcap\n'
        b'Cflags: -I${includedir}\n')


def ncurses_post(src, obj, dest, env):
    """As cports: the narrow names point at the wide libraries (linker scripts), libtinfo links."""
    lib = os.path.join(dest, 'usr', 'lib')
    for name in ('curses', 'ncurses', 'form', 'panel', 'menu'):
        p = os.path.join(lib, 'lib%s.so' % name)
        if os.path.lexists(p):
            os.remove(p)
        put(dest, 'usr/lib/lib%s.so' % name, b'INPUT(-l%sw)\n' % name.encode())
    put(dest, 'usr/lib/libcursesw.so', b'INPUT(-lncursesw)\n')
    link(dest, 'usr/lib/libtinfo.so', 'libncursesw.so')
    link(dest, 'usr/lib/libtinfo.so.6.6', 'libncursesw.so.6.6')
    link(dest, 'usr/lib/libtinfo.so.6', 'libtinfo.so.6.6')
    link(dest, 'usr/lib/pkgconfig/tinfo.pc', 'ncursesw.pc')
    terminfo(src, obj, dest)


def terminfo(src, obj, dest):
    """X28g: the terminfo database of cports' ncurses-base (its _base_tinfos: linux, xterm and the like; GEM's console
    is TERM=xterm) in /usr/share/terminfo, by letter (this ncurses' MIXEDCASE_FILENAMES) -- ncurses' terminfo.src
    compiled with -x by Git for Windows' tic, the same ncurses (6.6): its database by hex folder (63 for c, a Windows
    build's), the files the same.  Without it top, nano, less and man's pager stop at "terminals database is
    inaccessible"."""
    import re
    host = shutil.which('tic', path=os.path.join(os.environ.get('ProgramFiles', r'C:\Program Files'), 'Git', 'usr', 'bin'))
    got = subprocess.run([host, '-V'], capture_output=True, text=True).stdout.strip() if host else ''
    if not got.startswith('ncurses 6.'):
        die('ncurses: its terminfo database needs a tic of ncurses 6 (found: %s)' % (got or 'none'))
    names = re.findall(r'"(\S/[^"]+)"', re.search(r'_base_tinfos = \[(.*?)\]', cports_file('main/ncurses/template.py')
                                                   .decode(), re.S).group(1))
    work = os.path.join(obj, 'terminfo')
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    run([host, '-x', '-o', work, os.path.join(src, 'misc', 'terminfo.src')], obj, os.environ.copy(),
        os.path.join(obj, 'terminfo.log'))
    for n in sorted(names, key=lambda n: (n[0].isupper(), n)):  # (a/ before A/Apple_Terminal: the folder a, on NTFS and
        letter, name = n.split('/', 1)                         # in the slot, case-folded, D27)
        f = os.path.join(work, '%02x' % ord(letter), name)
        if not os.path.isfile(f):
            die('ncurses: tic made no %s' % n)
        put(dest, 'usr/share/terminfo/%s/%s' % (letter, name), open(f, 'rb').read())
    print('pkg: ncurses: terminfo, %d terminals (cports\' ncurses-base, %s)' % (len(names), got))


def libedit_post(src, obj, dest, env):
    """As cports: readline's names for libedit."""
    for f, rel in (('readline.h', 'usr/include/readline/readline.h'), ('history.h', 'usr/include/readline/history.h'),
                   ('libhistory.so', 'usr/lib/libhistory.so'), ('libreadline.so', 'usr/lib/libreadline.so')):
        put(dest, rel, cports_file('main/libedit/files/' + f))
    link(dest, 'usr/lib/pkgconfig/readline.pc', 'libedit.pc')


# GLib's tools that GTK's setups run on the build machine (X6): glib-mkenums and glib-genmarshal are Python
# scripts GLib's build makes, kept in host\glib; glib-compile-resources is tools/gresources.py (the NetBSD edition's).  The
# cross file names them ([binaries]: meson's gnome module looks there first).
HOST_GLIB = os.path.join(hostw.HOST, 'glib')


def glib_tools(src, obj, dest, env):
    os.makedirs(HOST_GLIB, exist_ok=True)
    for f in ('glib-mkenums', 'glib-genmarshal'):
        shutil.copyfile(os.path.join(obj, 'build', 'gobject', f), os.path.join(HOST_GLIB, f))
    # gdbus-codegen: its script and the codegen package beside it (the script puts its parent on the path)
    cg = os.path.join(HOST_GLIB, 'codegen')
    if os.path.isdir(cg):
        hostw.rmtree(cg)
    shutil.copytree(os.path.join(obj, 'build', 'gio', 'gdbus-2.0', 'codegen'), cg)


def glib_binaries():
    """the cross file's [binaries] lines for GLib's build-time tools, those there are"""
    py = sys.executable.replace('\\', '/')
    tools = {'glib-compile-resources': os.path.join(HERE, 'gresources.py'),
             'glib-compile-schemas': os.path.join(HERE, 'gschemas.py'),
             'msgfmt': os.path.join(HERE, 'msgfmt.py'),          # (meson's i18n: the catalogues)
             'xgettext': os.path.join(HERE, 'xgettext.py'),      # (found: libsoup's, at-spi2-core's po built, 2026-11-22)
             'gio-querymodules': os.path.join(HERE, 'gioquery.py')}  # (gnome.post_install: no cache needed)
    for f, rel in (('glib-mkenums', 'glib-mkenums'), ('glib-genmarshal', 'glib-genmarshal'),
                   ('gdbus-codegen', os.path.join('codegen', 'gdbus-codegen'))):
        if os.path.exists(os.path.join(HOST_GLIB, rel)):
            tools[f] = os.path.join(HOST_GLIB, rel)
    # meson's own Python (its venv: mako and yaml) for a setup that asks for python3.N itself (Mesa's
    # generators) -- in the cross file too: a find_program without native: looks there
    venv = MESON[0].replace('\\', '/')
    pys = ''.join("%s = '%s'\n" % (n, venv) for n in ['python', 'python3'] + ['python3.%d' % v for v in range(10, 17)])
    # bison: winflexbison's (the host's bison.exe breaks on some grammars: libnl's, X10a)
    bison = "bison = '%s'\n" % os.path.join(hostw.BIN, 'win_bison.exe').replace('\\', '/')
    return ''.join("%s = ['%s', '-I', '%s']\n" % (k, py, v.replace('\\', '/')) for k, v in sorted(tools.items())) + \
        pys + bison


def less_post(src, obj, dest, env):
    """X28g: cports' lesspipe.sh and zless, more as less, the other compressors' less as zless"""
    put(dest, 'usr/bin/lesspipe.sh', cports_file('main/less/files/lesspipe.sh'))
    put(dest, 'usr/bin/zless', cports_file('main/less/files/zless.sh'))
    link(dest, 'usr/bin/more', 'less')
    for n in ('bzless', 'xzless', 'lzless', 'zstdless'):
        link(dest, 'usr/bin/' + n, 'zless')


def file_post(src, obj, dest, env):
    """X28g: file's type database compiled, /usr/share/misc/magic.mgc: its fragments (magic/Makefile.am's) compiled by
    an installed file of the same version (file -C), as its own cross-compiling make does -- Git for Windows' file;
    the text alone would have libmagic warn of its duplicate entries at each use"""
    import re
    am = open(os.path.join(src, 'magic', 'Makefile.am'), encoding='utf-8').read()
    frags = re.search(r'^MAGIC_FRAGMENTS = \\\n(.*?)\n\n', am, re.M | re.S).group(1)
    names = [f.replace('$(MAGIC_DIR)', 'magic').replace('$(MAGIC_FRAGMENT_DIR)', 'magic/Magdir').strip(' \\')
             for f in frags.split('\n') if f.strip(' \\')]
    version = re.search(r'AC_INIT\(\[file\],\[([0-9.]+)\]', open(os.path.join(src, 'configure.ac'), encoding='utf-8').read())
    host = shutil.which('file', path=os.path.join(os.environ.get('ProgramFiles', r'C:\Program Files'), 'Git', 'usr', 'bin'))
    got = subprocess.run([host, '--version'], capture_output=True, text=True).stdout.split('\n')[0] if host else ''
    if not version or got != 'file-' + version.group(1):
        die('file: its database needs an installed file %s to compile it (found: %s)' %
            (version.group(1) if version else '?', got or 'none'))
    work = os.path.join(obj, 'mgc')
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, 'magic'))
    for n in names:
        shutil.copyfile(os.path.join(src, *n.split('/')), os.path.join(work, 'magic', n.split('/')[-1]))
    run([host, '-C', '-m', 'magic'], work, env, os.path.join(obj, 'mgc.log'))
    data = open(os.path.join(work, 'magic.mgc'), 'rb').read()
    if data[:8] != bytes.fromhex('1c041ef115000000'):           # (libmagic's MAGICNO, VERSIONNO 21: file.h)
        die('file: magic.mgc is not version 21 (%s)' % data[:8].hex())
    put(dest, 'usr/share/misc/magic.mgc', data)
    print('pkg: file: its database compiled, %d fragments, %d KB' % (len(names), len(data) // 1024))


UTIL_LINUX = ('dmesg', 'lsblk', 'lscpu', 'fdisk', 'fstrim')


def util_linux_keep(src, obj, dest, env):
    """X28g: of util-linux's install, the plan's five programs and their man pages; its static libraries, their
    headers and pkg-config files, its other programs and their data left out"""
    usr = os.path.join(dest, 'usr')
    for d in ('include', 'lib', 'libexec', 'sbin', os.path.join('share', 'bash-completion'), os.path.join('share', 'doc'),
              os.path.join('share', 'locale')):
        if os.path.isdir(os.path.join(usr, d)):
            hostw.rmtree(os.path.join(usr, d))
    kept = []
    for d in ('bin', os.path.join('share', 'man', 'man1'), os.path.join('share', 'man', 'man8')):
        p = os.path.join(usr, d)
        for f in os.listdir(p) if os.path.isdir(p) else []:
            if f.split('.')[0] in UTIL_LINUX:
                kept.append(f)
            else:
                os.remove(os.path.join(p, f))
    missing = [n for n in UTIL_LINUX if n not in kept]
    if missing:
        die('util-linux: not built: ' + ' '.join(missing))
    print('pkg: util-linux: kept ' + ' '.join(sorted(kept)))


def libarchive_tar(src, obj, dest, env):
    """X28g: tar as bsdtar, as Chimera's tar package has it"""
    link(dest, 'usr/bin/tar', 'bsdtar')
    link(dest, 'usr/share/man/man1/tar.1', 'bsdtar.1')


HOOKS = {'ncurses_post': ncurses_post, 'libedit_post': libedit_post, 'glib_tools': glib_tools,
         'libarchive_tar': libarchive_tar,
         'util_linux_keep': util_linux_keep,
         'less_post': less_post, 'file_post': file_post}


def sdl3_gem(src, env):
    """X5h: SDL's GEM video driver (gem/sdl3/SDL_gemvideo.c, the bare-metal and NetBSD editions') as SDL's private one
    (SDL_VIDEO_DRIVER_PRIVATE, PRIVATE_bootstrap, the first SDL tries): put beside the dummy driver,
    whose folder SDL's CMake takes whole; libSDL3 then needs libaes, libvdi and libtos (tools/gemx.py's,
    built first)."""
    import gemx
    gout = os.path.join(gemx.OUT, 'gem')
    if not os.path.exists(os.path.join(gout, 'libaes.so')):
        gemx.gem()
    shutil.copyfile(os.path.join(REPO, 'gem', 'sdl3', 'SDL_gemvideo.c'),
                    os.path.join(src, 'src', 'video', 'dummy', 'SDL_gemvideo.c'))
    fw = lambda p: p.replace('\\', '/')
    inc = ['-I' + fw(os.path.join(REPO, *d.split('/'))) for d in ('gem/lib/aes', 'gem/lib/vdi', 'gem/lib/sys',
                                                                   'lib/tos/include')]
    libs = ['-L' + fw(gout), '-L' + fw(os.path.join(gemx.OUT, 'tos')), '-laes', '-lvdi', '-ltos']
    return {'cflags': inc, 'ldflags': libs, 'cmake': ['-DSDL_VIDEO_DRIVER_PRIVATE=ON']}


def gtk3_gem(src, env):
    """X6: GDK's GEM backend (gem/gdk, the NetBSD edition's) as gdk/gemx and GTK's side of GEM (gem/gtk) as gtk/gemx,
    each with a meson.build of its own; recipes/gtk3/gemx-backend.patch wires them in (gemx_backend).
    GEM's libraries are found by the backend's meson.build (tools/gemx.py's, built first)."""
    import gemx
    gout, tout = os.path.join(gemx.OUT, 'gem'), os.path.join(gemx.OUT, 'tos')
    if not os.path.exists(os.path.join(gout, 'libaes.so')):
        gemx.gem()
    fw = lambda p: p.replace('\\', '/')
    for side in ('gdk', 'gtk'):
        d = os.path.join(src, side, 'gemx')
        if os.path.isdir(d):
            hostw.rmtree(d)
        shutil.copytree(os.path.join(REPO, 'gem', side), d)
    cs = lambda side: ', '.join("'%s'" % f for f in sorted(os.listdir(os.path.join(src, side, 'gemx'))) if f.endswith('.c'))
    open(os.path.join(src, 'gdk', 'gemx', 'meson.build'), 'w', newline='\n').write(
        "# GemX (X6): GDK's GEM backend, written by tools/pkg.py's gtk3_gem\n"
        "gdk_gemx_sources = files(%s)\n"
        "gdk_gemx_deps = [cc.find_library('aes', dirs: ['%s']), cc.find_library('vdi', dirs: ['%s']),\n"
        "                 cc.find_library('tos', dirs: ['%s'])]\n"
        "libgdk_gemx = static_library('gdk-gemx', gdk_gemx_sources, gdkconfig, gdkenum_h,\n"
        "  include_directories: [confinc, gdkinc],\n"
        "  c_args: ['-DGDK_COMPILATION', '-DG_LOG_DOMAIN=\"Gdk\"'] + common_cflags,\n"
        "  link_args: common_ldflags,\n"
        "  dependencies: [gdk_deps, gdk_gemx_deps])\n" % (cs('gdk'), fw(gout), fw(gout), fw(tout)))
    open(os.path.join(src, 'gtk', 'gemx', 'meson.build'), 'w', newline='\n').write(
        "# GemX (X6): GTK's side of GEM, written by tools/pkg.py's gtk3_gem\n"
        "gtk_gemx_sources = files(%s)\n"
        "gtk_deps += gdk_gemx_deps\n" % cs('gtk'))
    inc = ['-I' + fw(os.path.join(REPO, *d.split('/'))) for d in ('gem/lib/aes', 'gem/lib/vdi', 'gem/lib/sys',
                                                                   'gem/lib/theme', 'lib/tos/include')]
    return {'cflags': ['-D__GEMX__', '-I' + fw(os.path.join(src, 'gdk', 'gemx'))] + inc}


def poppler_mkenums(src, env):
    """X11a: poppler-glib's enum types by GLib's glib-mkenums, a Windows launcher (glib_launchers, X10c)"""
    # (Poppler runs it with Python itself: the script, not a launcher)
    return {'cmake': ['-DGLIB2_MKENUMS=' + os.path.join(HOST_GLIB, 'glib-mkenums').replace('\\', '/')]}


def m4_build(src, env):
    """X11c: GMP's and nettle's configure -- GNU m4 (host_m4) and a compiler for the programs they build and run on
    the host (GMP's tables, nettle's eccdata)"""
    fw = lambda p: p.replace(chr(92), '/')
    return {'configure': ['M4=' + fw(host_m4()),
                          'CC_FOR_BUILD=' + fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe'))]}


def hatari_cpu(src, env):
    """X15a: Hatari's 68000-68060 core (WinUAE's), made by two programs of its own at build time -- build68k (the
    opcode table, cpudefs.c) and gencpu (cpustbl.c, cputbl.h, cpuemu_*.c).  Its CMake runs them in a cross build
    with `cc` and a shell's redirections; here they are built for the Windows host (llvm-mingw) and run in the
    source's src/cpu, where the CPU's CMakeLists finds the files they write, and its cross rules are emptied."""
    cpu = os.path.join(src, 'src', 'cpu')
    if not os.path.exists(os.path.join(cpu, 'cpuemu_50.c')):
        hcc = os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe')
        tmp = os.path.join(OBJ, 'hatari-gen')
        os.makedirs(tmp, exist_ok=True)
        b68k, gen = os.path.join(tmp, 'build68k.exe'), os.path.join(tmp, 'gencpu.exe')
        run = lambda args: subprocess.run(args, cwd=cpu, check=True)
        run([hcc, '-O1', '-w', '-I' + cpu, 'build68k.c', 'writelog.c', '-o', b68k])
        with open(os.path.join(cpu, 'table68k'), 'rb') as i, open(os.path.join(cpu, 'cpudefs.c'), 'wb') as o:
            subprocess.run([b68k], stdin=i, stdout=o, cwd=cpu, check=True)
        run([hcc, '-O1', '-w', '-I' + cpu, 'cpudefs.c', 'gencpu.c', 'readcpu.c', '-o', gen])
        run([gen])
        print('pkg: hatari: the CPU core generated on the host (%d cpuemu files)' %
              len([f for f in os.listdir(cpu) if f.startswith('cpuemu_')]))
    cm = os.path.join(cpu, 'CMakeLists.txt')
    t = open(cm, encoding='utf-8').read()
    a, b = t.index('if(CMAKE_CROSSCOMPILING)'), t.index('else()\t# Rules for normal build follow')
    if 'add_custom_command' in t[a:b]:
        open(cm, 'w', encoding='utf-8', newline='\n').write(
            t[:a] + 'if(CMAKE_CROSSCOMPILING)\n\t# GemX: generated on the host before (tools/pkg.py hatari_cpu)\n' + t[b:])
    return {}


def placebo_ff(src, env):
    """X11g: libplacebo's 3rdparty/fast_float (a git submodule: its archive has the folder empty), fast_float 8.0.2's
    archive put there"""
    to = os.path.join(src, '3rdparty', 'fast_float')
    if not os.path.exists(os.path.join(to, 'include', 'fast_float', 'fast_float.h')):
        ff = unpack('fast_float')
        if os.path.isdir(to):
            hostw.rmtree(to)
        shutil.copytree(ff, to)
    # (its Vulkan stubs, built with Vulkan off, include <vulkan/vulkan.h>: Khronos' headers as Mesa carries them)
    return {'cflags': ['-I' + os.path.join(unpack('mesa'), 'include').replace(chr(92), '/')]}


def hwdata_pnp(src, env):
    """libdisplay-info's PnP vendor table from hwdata's pnp.ids (a build input here; the hwdata recipe ships it too), put beside
    its meson.build in place of /usr/share/hwdata's"""
    shutil.copyfile(os.path.join(unpack('hwdata'), 'pnp.ids'), os.path.join(src, 'pnp.ids'))
    mb = os.path.join(src, 'meson.build')
    text = open(mb, encoding='utf-8').read()
    if "files('/usr/share/hwdata/pnp.ids')" in text:
        open(mb, 'w', encoding='utf-8', newline='\n').write(
            text.replace("files('/usr/share/hwdata/pnp.ids')", "files('pnp.ids')"))
    return {}


def usbutils_udev(src, env):
    """X28g: lsusb's names without udev -- recipes/usbutils' gemx-udev-ids.c and its libudev.h into the source,
    which its patched meson.build builds into lsusb"""
    for f in ('gemx-udev-ids.c', 'libudev.h'):
        shutil.copyfile(os.path.join(REPO, 'recipes', 'usbutils', f), os.path.join(src, f))
    return {}


PRE = {'sdl3_gem': sdl3_gem, 'gtk3_gem': gtk3_gem, 'poppler_mkenums': poppler_mkenums, 'm4': m4_build,
       'placebo_ff': placebo_ff, 'hwdata_pnp': hwdata_pnp, 'hatari_cpu': hatari_cpu, 'usbutils_udev': usbutils_udev}
def build_emutos(src, obj, dest, env, runner):
    """X15a: EmuTOS 1.4's release image (emutos-1024k) as Hatari's TOS; its source is pinned beside it (emutos-src)"""
    top = os.path.join(src, 'emutos-1024k-1.4') if os.path.isdir(os.path.join(src, 'emutos-1024k-1.4')) else src
    put(dest, 'usr/share/hatari/tos.img', open(os.path.join(top, 'etos1024k.img'), 'rb').read())
    for f in ('doc/license.txt', 'doc/authors.txt', 'readme.txt'):
        put(dest, 'usr/share/hatari/emutos/' + os.path.basename(f), open(os.path.join(top, *f.split('/')), 'rb').read())


def build_libelf(src, obj, dest, env, runner):
    """X26a: elfutils 0.193's libelf alone (the host tools' pinned tarball), libelf.so.1 -- radeonsi and radv
    read and write their shader binaries with it; its sources from libelf/Makefile.am, recipes/libelf/config.h
    for musl, zlib for compressed sections (zstd's off)"""
    import re
    am = open(os.path.join(src, 'libelf', 'Makefile.am'), encoding='utf-8').read()
    m = re.search(r'^libelf_a_SOURCES\s*=\s*((?:.*\\\n)*.*)', am, re.M)
    sources = [os.path.join(src, 'libelf', s) for s in m.group(1).replace('\\\n', ' ').split()]
    sources.append(os.path.join(src, 'lib', 'eu-search.c'))
    fw = lambda p: p.replace('\\', '/')
    so = os.path.join(obj, 'libelf.so.1')
    cc = env['CC'].split()
    cmd = (cc + env['CFLAGS'].split() + ['-std=gnu11', '-fPIC', '-shared', '-w', '-DHAVE_CONFIG_H', '-DPIC',
                                          '-I' + fw(os.path.join(REPO, 'recipes', 'libelf')),
                                          '-I' + fw(os.path.join(src, 'libelf')), '-I' + fw(os.path.join(src, 'lib'))]
           + env['LDFLAGS'].split() + ['-Wl,-soname,libelf.so.1', '-Wl,--no-undefined']
           + [fw(s) for s in sources] + ['-lz', '-o', fw(so)])
    runner(cmd, obj)
    put(dest, 'usr/lib/libelf.so.1', open(so, 'rb').read())
    link(dest, 'usr/lib/libelf.so', 'libelf.so.1')
    for h in ('libelf.h', 'gelf.h', 'nlist.h'):
        put(dest, 'usr/include/' + h, open(os.path.join(src, 'libelf', h), 'rb').read())
    put(dest, 'usr/lib/pkgconfig/libelf.pc', (
        'prefix=/usr\nexec_prefix=${prefix}\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\n'
        'Name: libelf\nDescription: elfutils libelf library to read and write ELF files\nVersion: 0.193\n'
        'Libs: -L${libdir} -lelf\nCflags: -I${includedir}\nRequires.private: zlib\n').encode())
    print('pkg: libelf: libelf.so.1 (%d sources)' % len(sources))


def build_llvm(src, obj, dest, env, runner):
    """X26a: tools/devkit.py's libLLVM.so.23.1 as the system's (Mesa's llvmpipe and lavapipe link it), with the
    headers a build against it needs -- the source's and those its cross build generated (llvm/Config ...), from a
    build folder of the same back ends, the newest -- and LLVM's component table for tools/llvmconfig.py"""
    import devkit, glob, re
    so = os.path.join(devkit.DEST, 'llvm', 'usr', 'lib', devkit.LIBS[0])
    if not os.path.exists(so):
        die('no %s (py -I tools\\devkit.py llvm)' % so)
    data = open(so, 'rb').read()

    def targets(d):
        c = os.path.join(d, 'CMakeCache.txt')
        m = re.search(r'^LLVM_TARGETS_TO_BUILD:STRING=(.*)$', open(c).read(), re.M) if os.path.exists(c) else None
        return m.group(1).strip() if m else None
    built_in = sorted((d for d in glob.glob(os.path.join(arch.OBJ, 'llvm-gemx*'))
                       if targets(d) == devkit.TARGETS and os.path.exists(os.path.join(d, 'lib', devkit.LIBS[0]))),
                      key=lambda d: os.path.getmtime(os.path.join(d, 'lib', devkit.LIBS[0])))
    if not built_in:
        die('no build folder of LLVM for %s in %s (py -I tools\\devkit.py llvm)' % (devkit.TARGETS, arch.OBJ))
    top = devkit.full_src()
    put(dest, 'usr/lib/' + devkit.LIBS[0], data)
    for n in ('libLLVM.so', 'libLLVM-%s.so' % devkit.MAJOR):
        link(dest, 'usr/lib/' + n, devkit.LIBS[0])
    for base, subs in ((os.path.join(top, 'llvm', 'include'), ('llvm', 'llvm-c')),
                       (os.path.join(built_in[-1], 'include'), ('llvm',))):
        for sub in subs:
            for root, _, files in os.walk(os.path.join(base, sub)):
                for f in files:
                    if f.endswith(('.h', '.def', '.inc', '.modulemap')):
                        p = os.path.join(root, f)
                        put(dest, 'usr/include/' + os.path.relpath(p, base).replace('\\', '/'), open(p, 'rb').read())
    table = open(os.path.join(built_in[-1], 'tools', 'llvm-config', 'LibraryDependencies.inc'), encoding='utf-8').read()
    names = re.findall(r'^\{ "([a-z0-9-]+)"', table, re.M)
    open(os.path.join(DEST, 'llvm.components'), 'w', newline='\n').write('\n'.join(names) + '\n')
    print('pkg: llvm: %s (%s), %d components' % (devkit.LIBS[0], os.path.basename(built_in[-1]), len(names)))


def build_ca(src, obj, dest, env, runner):
    put(dest, 'etc/ssl/certs/ca-certificates.crt', open(pin('ca-certificates'), 'rb').read())
    link(dest, 'etc/ssl/cert.pem', 'certs/ca-certificates.crt')


def build_ffmpeg(src, obj, dest, env, runner):
    """FFmpeg (X7, vid0): its own configure run by busybox's sh, cross-compiling for GemX -- VA-API (the
    GPU's decoders and encoders, libva), libdrm, zlib, the native codecs; no assembly (FFmpeg's x86 asm wants
    nasm, which the Windows host lacks), no autodetection (what is there is named); the ffmpeg and ffprobe
    programs"""
    fw = lambda p: p.replace('\\', '/')
    rel = os.path.relpath(src, obj).replace('\\', '/')
    args = ['--prefix=/usr', '--enable-cross-compile', '--target-os=linux', '--arch=' + arch.ARCH,
            '--cc=%s' % env['CC'], '--cxx=%s' % env['CXX'], '--ar=llvm-ar', '--nm=llvm-nm', '--ranlib=llvm-ranlib',
            '--strip=llvm-strip', '--pkg-config=%s' % fw(env['PKG_CONFIG']),
            '--host-cc=%s' % fw(hostw.CC), '--extra-cflags=%s' % (env['CFLAGS'] + (
                ' -D__NR_riscv_hwprobe=258' if arch.ARCH.startswith('riscv') else '')),   # (musl 1.2.5 hasn't it, X27h)
            '--extra-ldflags=%s' % env['LDFLAGS'],
            '--enable-shared', '--disable-static', '--disable-debug', '--disable-stripping', '--disable-doc',
            '--disable-x86asm', '--disable-autodetect', '--enable-vaapi', '--enable-libdrm', '--enable-zlib',
            '--enable-pthreads', '--disable-ffplay']
    if arch.ARCH == 'i386':
        args += ['--enable-pic', '--disable-asm']   # (its i386 inline assembly isn't PIC: text relocations, X27e)
    if arch.ARCH == 'arm':
        args.append('--enable-v4l2-m2m')    # (the Pis' VideoCore by bcm2835-codec: h264_v4l2m2m and the rest, X18d2)
    runner([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', '-c', '%s/configure %s' % (rel, ' '.join(
        "'%s'" % a for a in args))], obj)
    make = os.path.join(hostw.BIN, 'make.exe')
    runner([make, '-j4'], obj)
    runner([make, 'install', 'DESTDIR=' + fw(dest)], obj)


SQLITE_OPTS = ['-DSQLITE_ENABLE_COLUMN_METADATA', '-DSQLITE_ENABLE_DBSTAT_VTAB', '-DSQLITE_ENABLE_FTS3',
               '-DSQLITE_ENABLE_FTS3_PARENTHESIS', '-DSQLITE_ENABLE_FTS4', '-DSQLITE_ENABLE_FTS5',
               '-DSQLITE_ENABLE_JSON1', '-DSQLITE_ENABLE_MATH_FUNCTIONS', '-DSQLITE_ENABLE_RTREE',
               '-DSQLITE_ENABLE_UNLOCK_NOTIFY', '-DSQLITE_SECURE_DELETE', '-DSQLITE_THREADSAFE=1',
               '-DSQLITE_USE_URI=1', '-DHAVE_USLEEP=1', '-DHAVE_FDATASYNC=1', '-DHAVE_MALLOC_USABLE_SIZE=1']


def build_sqlite(src, obj, dest, env, runner):
    """libsqlite3.so.0 from the amalgamation (sqlite3.c, its SHA3-256 the release log's), its header and .pc; the
    sqlite3 shell (shell.c, on the library; X25a: libpim's pim.db looked into, the gates' too)."""
    cc = env['CC'].split()
    exe = shutil.which(cc[0], path=env['PATH'])
    so = os.path.join(obj, 'libsqlite3.so.0.8.6')
    runner([exe] + cc[1:] + env['CFLAGS'].split() + SQLITE_OPTS + ['-fPIC', '-shared', '-Wl,-soname,libsqlite3.so.0'] +
           env['LDFLAGS'].split() + [os.path.join(src, 'sqlite3.c'), '-o', so, '-lm'], obj)
    put(dest, 'usr/lib/libsqlite3.so.0.8.6', open(so, 'rb').read())
    link(dest, 'usr/lib/libsqlite3.so.0', 'libsqlite3.so.0.8.6')
    link(dest, 'usr/lib/libsqlite3.so', 'libsqlite3.so.0.8.6')
    shell = os.path.join(obj, 'sqlite3')
    runner([exe] + cc[1:] + env['CFLAGS'].split() + ['-fPIE', '-pie', '-I' + src, os.path.join(src, 'shell.c'), '-o',
           shell, '-L' + obj, '-l:libsqlite3.so.0.8.6', '-lm'] + env['LDFLAGS'].split(), obj)
    put(dest, 'usr/bin/sqlite3', open(shell, 'rb').read())
    for h in ('sqlite3.h', 'sqlite3ext.h'):
        put(dest, 'usr/include/' + h, open(os.path.join(src, h), 'rb').read())
    put(dest, 'usr/lib/pkgconfig/sqlite3.pc', b'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\n'
        b'Name: SQLite\nDescription: SQL database engine\nVersion: 3.55.0\nLibs: -L${libdir} -lsqlite3\n'
        b'Libs.private: -lm\nCflags: -I${includedir}\n')


def build_icu(src, obj, dest, env, runner):
    """ICU 78 (X10a, WebKit's): first a build for Windows (its tools: icupkg, pkgdata, genrb ... the cross build
    runs them), then GemX's with --with-cross-build; the data as one archive, icudt78l.dat in
    /usr/share/icu/78.3 (ICU's prebuilt data, source/data/in), not a library made from generated assembly."""
    fw = lambda p: p.replace('\\', '/')
    bb = os.path.join(hostw.BIN, 'busybox.exe')
    make = os.path.join(hostw.BIN, 'make.exe')
    host = os.path.join(OBJ, 'icu-host')
    if not os.path.exists(os.path.join(host, 'bin', 'icupkg.exe')):
        if os.path.isdir(host):
            hostw.rmtree(host)
        os.makedirs(host)
        # the cross builds' environment (busybox's sed and the rest on the path), Windows' compilers
        he = dict(env)
        he.update({'CC': fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe')),
                   'CXX': fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang++.exe')),
                   'CFLAGS': '-O2', 'CXXFLAGS': '-O2', 'CPPFLAGS': '', 'LDFLAGS': '-static', 'LD': 'ld.lld'})
        for k in ('PKG_CONFIG', 'PKG_CONFIG_LIBDIR', 'PKG_CONFIG_SYSROOT_DIR', 'PKG_CONFIG_PATH'):
            he.pop(k, None)
        rel = os.path.relpath(os.path.join(src, 'source'), host).replace('\\', '/')
        runner([bb, 'sh', '-c', '%s/configure --build=x86_64-w64-mingw32 --host=x86_64-w64-mingw32 --enable-static '
                '--disable-shared --disable-tests --disable-samples --disable-extras --disable-icuio '
                '--disable-layoutex --with-data-packaging=archive' % rel], host, he)
        # static on Windows the libraries are libsicu*.a, but the tools link -licu*: the libraries first, the plain
        # names beside them, then the rest
        for d in ('lib', 'bin'):                    # (the top Makefile makes them; the parts alone do not)
            os.makedirs(os.path.join(host, d), exist_ok=True)
        for d in ('stubdata', 'common', 'i18n', 'tools/toolutil'):
            runner([make, '-j4', '-C', d], host, he)
        for n, d in (('uc', 'lib'), ('in', 'lib'), ('tu', 'lib'), ('dt', 'stubdata')):     # (the stub data stays put)
            shutil.copyfile(os.path.join(host, d, 'libsicu%s.a' % n), os.path.join(host, 'lib', 'libicu%s.a' % n))
        runner([make, '-j4'], host, he)
    rel = os.path.relpath(os.path.join(src, 'source'), obj).replace('\\', '/')
    args = ['--host=' + arch.GNU_TRIPLE, '--build=x86_64-w64-mingw32', '--prefix=/usr', '--libdir=/usr/lib',
            '--with-cross-build=' + fw(host), '--disable-static', '--enable-shared', '--disable-tests',
            '--disable-samples', '--disable-extras', '--disable-layoutex', '--with-data-packaging=archive',
            # (its install-sh is run by make itself, which on Windows cannot start a shell script)
            'INSTALL=%s install -c' % fw(bb)]
    runner([bb, 'sh', '-c', '%s/configure %s' % (rel, ' '.join("'%s'" % a for a in args))], obj, env)
    for d in ('out/tmp', 'out/build'):               # (the data's folders: made by a rule that busybox's sh skips)
        os.makedirs(os.path.join(obj, 'data', *d.split('/')), exist_ok=True)
    runner([make, '-j4'], obj, env)
    runner([make, 'install', 'DESTDIR=' + fw(dest)], obj, env)


# ---- X10c: WPE WebKit 2.54.5 (the NetBSD edition's N12b options; recipes/wpe: its patches kept for the Windows host,
#      the JIT build's includes, Skia's sources, printing) ----
WPE_OPTS = '''-DPORT=WPE -DENABLE_WPE_PLATFORM=ON -DENABLE_WPE_PLATFORM_DRM=OFF -DENABLE_WPE_PLATFORM_HEADLESS=ON
-DENABLE_WPE_PLATFORM_WAYLAND=OFF -DENABLE_WPE_LEGACY_API=OFF -DENABLE_WPE_QT_API=OFF -DUSE_ATK=OFF -DUSE_FLITE=OFF
-DUSE_LIBBACKTRACE=OFF -DUSE_LIBHYPHEN=OFF -DENABLE_DOCUMENTATION=OFF -DENABLE_INTROSPECTION=OFF
-DENABLE_JOURNALD_LOG=OFF -DUSE_SYSPROF_CAPTURE=OFF -DENABLE_BUBBLEWRAP_SANDBOX=ON -DENABLE_VIDEO=ON
-DENABLE_WEB_AUDIO=ON -DENABLE_MEDIA_STREAM=OFF -DENABLE_WEB_RTC=OFF -DENABLE_JIT=ON -DENABLE_FTL_JIT=ON
-DENABLE_DFG_JIT=ON -DENABLE_WEBASSEMBLY=ON -DENABLE_WEBASSEMBLY_BBQJIT=ON -DENABLE_WEBASSEMBLY_OMGJIT=ON
-DENABLE_C_LOOP=OFF -DUSE_AVIF=OFF -DUSE_JPEGXL=OFF -DUSE_LCMS=ON -DUSE_WOFF2=ON -DENABLE_SPEECH_SYNTHESIS=OFF
-DENABLE_GAMEPAD=OFF -DUSE_GBM=OFF -DUSE_LIBDRM=OFF -DENABLE_WEBDRIVER=OFF -DENABLE_MINIBROWSER=OFF
-DENABLE_API_TESTS=OFF -DENABLE_WEBXR=OFF -DUSE_SPIEL=OFF -DENABLE_XSLT=ON -DUSE_SYSTEM_UNIFDEF=ON
-DENABLE_SPELLCHECK=OFF -DUSE_SYSTEM_SYSPROF_CAPTURE=OFF -DUSE_GSTREAMER=ON -DUSE_GSTREAMER_GL=OFF
-DUSE_GSTREAMER_WEBRTC=OFF -DENABLE_MEDIA_SOURCE=ON -DENABLE_MEDIA_RECORDER=OFF -DENABLE_ENCRYPTED_MEDIA=OFF
-DCMAKE_POSITION_INDEPENDENT_CODE=ON -DUSE_SYSTEM_MALLOC=OFF -DENABLE_WEBGL=OFF -DCMAKE_NINJA_FORCE_RESPONSE_FILE=ON
-DCMAKE_CXX_USE_RESPONSE_FILE_FOR_INCLUDES=ON -DCMAKE_C_USE_RESPONSE_FILE_FOR_INCLUDES=ON
-DBWRAP_EXECUTABLE=/System/bin/bwrap -DDBUS_PROXY_EXECUTABLE=/System/libexec/xdg-dbus-proxy'''.split()
# X14: libpas (WebKit's own allocator, USE_SYSTEM_MALLOC off), the separated W^X heap (recipes/wpe 13-15), the
# bubblewrap sandbox (16; bwrap and libseccomp).  xdg-dbus-proxy is not built: WebKit runs it only for a D-Bus
# session bus or accessibility's, and GemX has neither.


def host_unifdef():
    """unifdef for Windows (WebKit's build runs it): its MinGW recipe, llvm-mingw's clang, static."""
    exe = os.path.join(hostw.BIN, 'unifdef.exe')
    if os.path.exists(exe):
        return exe
    src = unpack('unifdef')
    w = os.path.join(src, 'win32')
    for f in ('unifdef.c', 'version.h'):
        shutil.copyfile(os.path.join(src, f), os.path.join(w, f))
    r = subprocess.run([os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe'), '-O2', '-static', '-I.', '-o', exe,
                        'unifdef.c', 'win32.c', os.path.join('..', 'FreeBSD', 'getopt.c'),
                        os.path.join('..', 'FreeBSD', 'err.c')], cwd=w)
    if r.returncode:
        die('unifdef for Windows failed')
    return exe


def host_m4():
    """GNU m4 for GMP's and nettle's configure (X11c): MSYS2's m4.exe (pins: msys2) beside the two DLLs it needs from
    Git's own usr\\bin (msys-2.0.dll, the runtime it was built for, and msys-iconv-2.dll).  Its path, M4= for
    configure."""
    out = os.path.join(hostw.HOST, 'm4')
    exe = os.path.join(out, 'm4.exe')
    git = os.path.join(os.environ.get('ProgramFiles', r'C:\Program Files'), 'Git', 'usr', 'bin')
    dlls = ('msys-2.0.dll', 'msys-iconv-2.dll')
    if os.path.exists(exe) and all(os.path.exists(os.path.join(out, d)) for d in dlls):
        return exe
    import tarfile
    os.makedirs(out, exist_ok=True)
    pkg = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'msys2' and '/m4-' in u][0]
    with tarfile.open(pkg, 'r:zst') as t:
        with t.extractfile('usr/bin/m4.exe') as f, open(exe, 'wb') as o:
            shutil.copyfileobj(f, o)
    for d in dlls:
        shutil.copyfile(os.path.join(git, d), os.path.join(out, d))
    return exe


def glib_launchers():
    """GLib's tools for CMake's custom commands, run by name through cmd.exe (WebKit's enum types, resources):
    tools/winhost/launch.c's program copied as NAME.exe beside NAME.cmdline (Python, -I, the script) -- a .bat
    would cut its arguments at a newline, and a .bat run from CMake's own .bat without "call" never comes back
    (the NetBSD edition's N12b).  The folder, for the front of the PATH."""
    out = os.path.join(OBJ, 'glib-launchers')
    os.makedirs(out, exist_ok=True)
    launch = os.path.join(hostw.BIN, 'launch.exe')
    if not os.path.exists(launch):
        r = subprocess.run([os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe'), '-O2', '-static', '-municode',
                            os.path.join(HERE, 'winhost', 'launch.c'), '-o', launch])
        if r.returncode:
            die('launch.exe failed')
    tools = {'glib-compile-resources': os.path.join(HERE, 'gresources.py'),
             'glib-mkenums': os.path.join(HOST_GLIB, 'glib-mkenums'),
             'glib-genmarshal': os.path.join(HOST_GLIB, 'glib-genmarshal'),
             'gdbus-codegen': os.path.join(HOST_GLIB, 'codegen', 'gdbus-codegen')}
    for name, script in tools.items():
        shutil.copyfile(launch, os.path.join(out, name + '.exe'))
        open(os.path.join(out, name + '.cmdline'), 'w', encoding='utf-8').write('"%s" -I "%s"' % (sys.executable, script))
    return out


def build_wpe(src, obj, dest, env, runner):
    """WPE WebKit by its own CMake and ninja, cross: the sysroot, pkg-config's (the env's), Ruby (RubyInstaller),
    Git's Perl (WebKit's generators want its whole library), meson's venv Python, gperf and unifdef for Windows.
    Its build folder is kept (obj\\pkg\\wpe-build): a long build goes on where it stopped."""
    fw = lambda p: p.replace('\\', '/')
    w = lambda n: fw(os.path.join(hostw.LLVMW, n + '.exe'))
    host_unifdef()
    if arch.ARCH == 'riscv64':
        # (X27h: PlatformEnable.h turns WebAssembly's in-place interpreter on for RISC-V 64 whatever CMake says, and
        # it wants the JIT's registers; without the JIT, CMake's choice -- this architecture's tree only, so the
        # recipe's patches and the other trees stay as they are)
        pe = os.path.join(src, 'Source', 'WTF', 'wtf', 'PlatformEnable.h')
        t = open(pe, encoding='utf-8', newline='').read()
        if '#if CPU(RISCV64)\n#undef ENABLE_WEBASSEMBLY\n' in t:
            open(pe, 'w', encoding='utf-8', newline='').write(t.replace(
                '#if CPU(RISCV64)\n#undef ENABLE_WEBASSEMBLY\n', '#if CPU(RISCV64) && ENABLE(JIT)\n#undef ENABLE_WEBASSEMBLY\n'))
    build = os.path.join(OBJ, 'wpe-build')
    os.makedirs(build, exist_ok=True)
    e = dict(env)
    ruby = os.path.join(hostw.HOST, 'rubyinstaller-3.4.12-1-x64', 'bin')
    launchers = glib_launchers()
    e['PATH'] = os.pathsep.join([launchers, ruby, hostw.BIN, e['PATH']])
    rt = '-resource-dir=%s --rtlib=compiler-rt -Qunused-arguments' % fw(sysroot.RESOURCE)
    cxx = '%s -stdlib=libc++ -nostdinc++ -isystem %s' % (rt, fw(os.path.join(S, 'usr', 'include', 'c++', 'v1')))
    ld = '-fuse-ld=lld --unwindlib=libunwind -stdlib=libc++ -Wl,-z,relro,-z,now -Wl,--dynamic-linker=' + LOADER
    flags = '-O2 -fstack-protector-strong ' + arch.STACK_CLASH
    if arch.ARCH == 'aarch64':
        flags += ' -mno-outline-atomics'           # (HARDEN's: atomics inline on arm64)
    if arch.ARCH == 'arm':
        # ARMv7 alone (D37): the Pi 2's Cortex-A7, the Pi 3's A53 running it too -- Thumb-2 for JavaScriptCore's JIT,
        # NEON, the divide instructions; the ARMv6 sysroot's libraries beneath it run there as they are (X18e)
        flags += ' -mcpu=cortex-a7 -mfpu=neon-vfpv4 -mthumb'
    args = [sysroot.CMAKE, '-G', 'Ninja', '-S', fw(src), '-B', fw(build), '-DCMAKE_MAKE_PROGRAM=' + fw(sysroot.NINJA),
            '-DCMAKE_SYSTEM_NAME=Linux', '-DCMAKE_SYSTEM_PROCESSOR=' + arch.A['cmake'], '-DCMAKE_BUILD_TYPE=Release',
            '-DCMAKE_C_COMPILER=' + w('clang'), '-DCMAKE_CXX_COMPILER=' + w('clang'), '-DCMAKE_ASM_COMPILER=' + w('clang'),
            '-DCMAKE_C_COMPILER_TARGET=' + TARGET, '-DCMAKE_CXX_COMPILER_TARGET=' + TARGET,
            '-DCMAKE_ASM_COMPILER_TARGET=' + TARGET, '-DCMAKE_SYSROOT=' + fw(S), '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
            '-DCMAKE_AR=' + w('llvm-ar'), '-DCMAKE_RANLIB=' + w('llvm-ranlib'), '-DCMAKE_NM=' + w('llvm-nm'),
            '-DCMAKE_C_FLAGS=%s %s' % (flags, rt), '-DCMAKE_CXX_FLAGS=%s %s' % (flags, cxx),
            '-DCMAKE_EXE_LINKER_FLAGS=' + ld, '-DCMAKE_SHARED_LINKER_FLAGS=' + ld, '-DCMAKE_MODULE_LINKER_FLAGS=' + ld,
            '-DCMAKE_CXX_STANDARD_LIBRARIES=-lc++', '-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_INSTALL_LIBDIR=lib',
            '-DPERL_EXECUTABLE=' + fw(r'C:\Program Files\Git\usr\bin\perl.exe'),
            '-DPython_EXECUTABLE=' + fw(MESON[0]), '-DRUBY_EXECUTABLE=' + fw(os.path.join(ruby, 'ruby.exe')),
            '-DGPERF_EXECUTABLE=' + fw(os.path.join(hostw.BIN, 'gperf.exe')),
            '-DUNIFDEF_EXECUTABLE=' + fw(os.path.join(hostw.BIN, 'unifdef.exe')),
            # (pkg-config's glib_compile_resources is the sysroot's, a Linux program)
            '-DGLIB_COMPILE_RESOURCES_EXECUTABLE=' + fw(os.path.join(launchers, 'glib-compile-resources.exe'))] + WPE_OPTS
    if arch.ARCH in ('i386', 'riscv64'):
        # (X27e: libpas is 64-bit only, and JavaScriptCore has no 32-bit x86 JIT -- the system's malloc, the C
        # interpreter (CLoop), no WebAssembly; the later -D wins.  X27h: RISC-V 64's JIT is half there in 2.50 --
        # MacroAssemblerRISCV64 without add8, LOLJIT without the architecture -- so the same, but libpas, 64-bit)
        args += ('-DUSE_SYSTEM_MALLOC=' + ('ON' if arch.ARCH == 'i386' else 'OFF')).split() + '''-DENABLE_JIT=OFF -DENABLE_FTL_JIT=OFF -DENABLE_DFG_JIT=OFF -DENABLE_C_LOOP=ON
-DENABLE_WEBASSEMBLY=OFF -DENABLE_WEBASSEMBLY_BBQJIT=OFF -DENABLE_WEBASSEMBLY_OMGJIT=OFF
-DENABLE_SAMPLING_PROFILER=OFF'''.split()
    runner(args, build, e)
    runner([sysroot.NINJA, '-C', fw(build), '-k', '0'], build, e)       # (every failure in one run)
    runner([sysroot.CMAKE, '--install', fw(build)], build, dict(e, DESTDIR=fw(dest)))


def build_mime(src, obj, dest, env, runner):
    """shared-mime-info 2.4's MIME types (X10d; the NetBSD edition's N12b) as the text files of a MIME database in
    /usr/share/mime: globs2, globs, aliases, subclasses, types, generic-icons, written from its
    freedesktop.org.xml as update-mime-database writes them -- that program (C++) is not built; GIO's and
    WebKit's xdgmime read these files when there is no mime.cache.  No magic file: types by name only."""
    import xml.etree.ElementTree as ET
    ns = '{http://www.freedesktop.org/standards/shared-mime-info}'
    root = ET.parse(os.path.join(src, 'data', 'freedesktop.org.xml.in')).getroot()
    globs, aliases, subclasses, types, icons = [], [], [], [], []
    for mt in root.findall(ns + 'mime-type'):
        t = mt.get('type')
        types.append(t)
        for g in mt.findall(ns + 'glob'):
            globs.append((int(g.get('weight', '50')), t, g.get('pattern'), g.get('case-sensitive') == 'true'))
        aliases += ['%s %s' % (a.get('type'), t) for a in mt.findall(ns + 'alias')]
        subclasses += ['%s %s' % (t, s.get('type')) for s in mt.findall(ns + 'sub-class-of')]
        icons += ['%s:%s' % (t, i.get('name')) for i in mt.findall(ns + 'generic-icon')]
    head = '# This file was automatically generated by the\n# update-mime-database command. DO NOT EDIT!\n'

    def write(name, lines, header=True):
        put(dest, 'usr/share/mime/' + name, ((head if header else '') + ''.join(l + '\n' for l in lines)).encode())
    globs.sort(key=lambda g: (-g[0], g[1], g[2]))
    write('globs2', ['%d:%s:%s%s' % (w, t, p, ':cs' if cs else '') for w, t, p, cs in globs])
    write('globs', ['%s:%s' % (t, p) for w, t, p, cs in globs])
    write('aliases', sorted(aliases), header=False)
    write('subclasses', sorted(subclasses), header=False)
    write('types', sorted(types), header=False)
    write('generic-icons', sorted(icons), header=False)
    # each type's description in every language GemX speaks (2026-11-22): MEDIA/SUBTYPE.xml as update-mime-database
    # writes them (GIO's g_content_type_get_description reads them) -- shared-mime-info's own translations, the
    # free desktops' where it has none (recipes/l10n/shared-mime-info, tools/l10nfill.py)
    import mkmo
    from xml.sax.saxutils import escape
    langs = sorted(d for d in os.listdir(os.path.join(REPO, 'gem', 'lang')) if os.path.isdir(os.path.join(REPO, 'gem', 'lang', d)))
    tr = {}
    for ll in langs:
        pairs = {}
        p = os.path.join(src, 'po', {'no': 'nb'}.get(ll, ll) + '.po')
        if os.path.exists(p):
            pairs.update(mkmo.parse(p))
        add = os.path.join(REPO, 'recipes', 'l10n', 'shared-mime-info', 'shared-mime-info', ll + '.po')
        if os.path.exists(add):
            for k, v in mkmo.parse(add).items():
                pairs.setdefault(k, v)
        tr[ll] = pairs
    for mt in root.findall(ns + 'mime-type'):
        c = mt.find(ns + 'comment')
        if c is None or not c.text:
            continue
        lines = ['<?xml version="1.0" encoding="utf-8"?>',
                 '<mime-type xmlns="http://www.freedesktop.org/standards/shared-mime-info" type="%s">' % mt.get('type'),
                 '  <comment>%s</comment>' % escape(c.text)]
        lines += ['  <comment xml:lang="%s">%s</comment>' % (ll, escape(tr[ll][c.text])) for ll in langs if tr[ll].get(c.text)]
        lines.append('</mime-type>')
        put(dest, 'usr/share/mime/%s.xml' % mt.get('type'), ('\n'.join(lines) + '\n').encode())


# ---- X11a: librsvg 2.62, the Rust one (D23; the NetBSD edition's N17a) ----
PIXBUF_LOADERS = '/usr/lib/gdk-pixbuf-2.0/2.10.0'
# the SVG loader's lines in loaders.cache, as gdk-pixbuf-query-loaders writes them from the loader's fill_info
SVG_LOADER = '''"%s/loaders/libpixbufloader_svg.so"
"svg" 6 "gdk-pixbuf" "Scalable Vector Graphics" "LGPL"
"image/svg+xml" "image/svg" "image/svg-xml" "image/vnd.adobe.svg+xml" "text/xml-svg" "image/svg+xml-compressed" ""
"svg" "svgz" "svg.gz" ""
" <svg" "*    " 100
" <!DOCTYPE svg" "*             " 100

''' % PIXBUF_LOADERS


def build_rsvg(src, obj, dest, env, runner):
    """librsvg 2.62.4: Rust 1.96.1 on the build host only (tools/rust.py), the 357 pinned crates vendored, cargo
    --offline --frozen; librsvg-c as a static library linked by our clang into librsvg-2.so.2 (Rust's std inside,
    upstream's export lists, full RELRO), its headers and .pc; and gdk-pixbuf's SVG loader (a cdylib on it, in
    loaders.cache) -- GTK's icons and every GdkPixbuf program read SVG through it.  A loader has no base file:
    the document's own references only (data: and fragments); librsvg caps elements and nesting."""
    import re
    import rust
    rust.install()
    work = os.path.join(OBJ, 'rsvg-build')            # kept: cargo's target folder goes on where it stopped
    os.makedirs(work, exist_ok=True)
    vend = os.path.join(work, 'vendor')
    have = os.path.join(vend, '.gemx-crates')       # the crates vendored: again when the pins change (X28h)
    want = '\n'.join(sorted(f for f in os.listdir(rust.CRATES) if f.endswith('.crate')))
    if not os.path.isdir(vend) or not os.path.exists(have) or open(have, encoding='utf-8').read() != want:
        rust.vendor(vend)
        open(have, 'w', encoding='utf-8').write(want)
    e = rust.cargo_env(vend)
    target = os.path.join(work, 'target')

    def cargo(args, what):
        rargs = args[args.index('--'):] if '--' in args else []
        args = args[:len(args) - len(rargs)]
        cmd = [rust.cargo()] + args + ['--release', '--frozen', '--offline', '--target', rust.TARGET,
                                       '--manifest-path', os.path.join(src, 'Cargo.toml'), '--target-dir', target] + rargs
        r = subprocess.run(cmd, env=e, cwd=src, capture_output=True, text=True, encoding='utf-8', errors='replace')
        out = r.stdout + r.stderr
        open(os.path.join(work, what + '.log'), 'w', encoding='utf-8').write(out)
        if r.returncode:
            die('librsvg: cargo (%s) failed:\n%s' % (what, out[-4000:]))
        return out

    out = cargo(['rustc', '-p', 'librsvg-c', '--lib', '--features', 'capi,pixbuf', '--crate-type', 'staticlib',
                 '--', '--print', 'native-static-libs'], 'librsvg-c')
    m = re.findall(r'native-static-libs: (.*)', out)
    keep = os.path.join(work, 'native-static-libs.txt')
    if m:
        open(keep, 'w').write(m[-1])
    native = (m[-1] if m else (open(keep).read() if os.path.exists(keep) else '')).split()
    a = os.path.join(target, rust.TARGET, 'release', 'liblibrsvg_c.a')
    # upstream's exports (win32/librsvg*.symbols), as its meson's makedef.py writes the version script
    ver = os.path.join(work, 'librsvg-2.0.def')
    r = subprocess.run([sys.executable, '-I', os.path.join(src, 'meson', 'makedef.py'), '--regex', '^rsvg_.', '--os',
                        'linux', '--prefix', '', '--list', os.path.join(src, 'win32', 'librsvg.symbols'),
                        os.path.join(src, 'win32', 'librsvg-pixbuf.symbols')], capture_output=True, text=True)
    if r.returncode:
        die('librsvg: makedef: ' + r.stderr)
    open(ver, 'w', encoding='utf-8', newline='\n').write(r.stdout)
    libs = ['-lcairo-gobject', '-lcairo', '-lpangocairo-1.0', '-lpangoft2-1.0', '-lpango-1.0', '-lharfbuzz',
            '-lgdk_pixbuf-2.0', '-lgio-2.0', '-lgobject-2.0', '-lgmodule-2.0', '-lglib-2.0', '-lxml2', '-lfreetype',
            '-lfontconfig'] + [n for n in native if n.startswith('-l') and n not in ('-lgcc_s', '-lc', '-lgcc')]
    so = os.path.join(work, 'librsvg-2.so.2')
    cc = env['CC'].split()
    exe = shutil.which(cc[0], path=env['PATH'])
    # (not arm's compiler-rt archive from LDFLAGS: Rust's compiler_builtins, whole in the archive, has the same
    # __aeabi_idiv and the like, and lld would take compiler-rt's first -- duplicates; X18)
    ld = [f for f in env['LDFLAGS'].split() if 'libclang_rt.builtins' not in f]
    runner([exe] + cc[1:] + ld + ['-shared', '-Wl,-soname,librsvg-2.so.2', '-o', so,
           '-Wl,--whole-archive', a, '-Wl,--no-whole-archive', '-Wl,--gc-sections', '-Wl,-Bsymbolic-functions',
           '-Wl,--version-script=' + ver.replace('\\', '/')] + list(dict.fromkeys(libs)), work)
    put(dest, 'usr/lib/librsvg-2.so.2', open(so, 'rb').read())
    link(dest, 'usr/lib/librsvg-2.so', 'librsvg-2.so.2')
    # the headers, rsvg-features.h and rsvg-version.h as its meson writes them, and the .pc
    inc = os.path.join(src, 'include', 'librsvg')
    for h in ('rsvg.h', 'rsvg-cairo.h', 'rsvg-pixbuf.h'):
        put(dest, 'usr/include/librsvg-2.0/librsvg/' + h, open(os.path.join(inc, h), 'rb').read())
    vals = {'LIBRSVG_HAVE_PIXBUF': '1', 'LIBRSVG_MAJOR_VERSION': '2', 'LIBRSVG_MINOR_VERSION': '62',
            'LIBRSVG_MICRO_VERSION': '4', 'PACKAGE_VERSION': '2.62.4'}
    for h in ('rsvg-features.h', 'rsvg-version.h'):
        t = open(os.path.join(inc, h + '.in'), encoding='utf-8').read()
        for k, v in vals.items():
            t = t.replace('@%s@' % k, v)
        put(dest, 'usr/include/librsvg-2.0/librsvg/' + h, t.encode())
    put(dest, 'usr/lib/pkgconfig/librsvg-2.0.pc', (
        'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\nName: librsvg\n'
        'Description: library that renders svg files\nVersion: 2.62.4\n'
        'Requires: glib-2.0 gio-2.0 gdk-pixbuf-2.0 cairo\nLibs: -L${libdir} -lrsvg-2\n'
        'Cflags: -I${includedir}/librsvg-2.0\n').encode())
    merge('librsvg')                                  # (the loader's -sys crate finds librsvg-2.0 through pkg-config)
    cargo(['rustc', '-p', 'pixbufloader-svg', '--lib'], 'pixbufloader-svg')
    loader = os.path.join(target, rust.TARGET, 'release', 'libpixbufloader_svg.so')
    put(dest, PIXBUF_LOADERS[1:] + '/loaders/libpixbufloader_svg.so', open(loader, 'rb').read())
    put(dest, PIXBUF_LOADERS[1:] + '/loaders.cache',
        ("# GemX: gdk-pixbuf's modules (tools/pkg.py build_rsvg)\n\n" + SVG_LOADER).encode())


def build_hunspell(src, obj, dest, env, runner):
    """Hunspell 1.7.3 (X11a; the NetBSD edition's way): the release tarball has no configure, and the library needs no
    configuration header -- its sources (Makefile.am's list) compiled as libhunspell-1.7.so.0, hunvisapi.h written
    with its symbols' visibility on; the headers and .pc"""
    import re
    h = os.path.join(src, 'src', 'hunspell')
    am = open(os.path.join(h, 'Makefile.am'), encoding='utf-8').read().replace('\\\n', ' ')
    srcs = [f for f in re.search(r'^libhunspell_1_7_la_SOURCES\s*=(.*)$', am, re.M).group(1).split() if f.endswith('.cxx')]
    gen = os.path.join(obj, 'gen')
    os.makedirs(gen, exist_ok=True)
    vis = open(os.path.join(h, 'hunvisapi.h.in'), encoding='utf-8').read().replace('@HAVE_VISIBILITY@', '1')
    open(os.path.join(gen, 'hunvisapi.h'), 'w', encoding='utf-8', newline='\n').write(vis)
    cxx = env['CXX'].split()
    exe = shutil.which(cxx[0], path=env['PATH'])
    so = os.path.join(obj, 'libhunspell-1.7.so.0')
    runner([exe] + cxx[1:] + env['CXXFLAGS'].split() + ['-std=c++11', '-fvisibility=hidden', '-DBUILDING_LIBHUNSPELL',
           '-I' + gen, '-I' + h, '-shared', '-Wl,-soname,libhunspell-1.7.so.0'] + env['LDFLAGS'].split() +
           [os.path.join(h, f) for f in srcs] + ['-o', so], obj)
    put(dest, 'usr/lib/libhunspell-1.7.so.0', open(so, 'rb').read())
    link(dest, 'usr/lib/libhunspell-1.7.so', 'libhunspell-1.7.so.0')
    for f in ('hunspell.hxx', 'hunspell.h', 'w_char.hxx', 'atypes.hxx'):
        put(dest, 'usr/include/hunspell/' + f, open(os.path.join(h, f), 'rb').read())
    put(dest, 'usr/include/hunspell/hunvisapi.h', vis.encode())
    put(dest, 'usr/lib/pkgconfig/hunspell.pc', b'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\n\n'
        b'Name: hunspell\nDescription: Hunspell spellchecking library\nVersion: 1.7.3\n'
        b'Libs: -L${libdir} -lhunspell-1.7\nCflags: -I${includedir}/hunspell\n')


# LibreOffice's Hunspell dictionaries for GemX's languages (the NetBSD edition's N17a list): (folder, stem, the name installed)
DICTS = [('ar', 'ar', 'ar'), ('ca', 'dictionaries/ca', 'ca'), ('cs_CZ', 'cs_CZ', 'cs_CZ'), ('da_DK', 'da_DK', 'da_DK'),
         ('de', 'de_DE_frami', 'de_DE'), ('de', 'de_AT_frami', 'de_AT'), ('de', 'de_CH_frami', 'de_CH'),
         ('el_GR', 'el_GR', 'el_GR'), ('en', 'en_US', 'en_US'), ('en', 'en_GB', 'en_GB'), ('es', 'es_ES', 'es_ES'),
         ('fr_FR', 'dictionaries/fr', 'fr_FR'), ('hu_HU', 'hu_HU', 'hu_HU'), ('it_IT', 'it_IT', 'it_IT'),
         ('nl_NL', 'nl_NL', 'nl_NL'), ('no', 'nb_NO', 'nb_NO'), ('no', 'nn_NO', 'nn_NO'), ('pl_PL', 'pl_PL', 'pl_PL'),
         ('pt_PT', 'pt_PT', 'pt_PT'), ('pt_BR', 'pt_BR', 'pt_BR'), ('ro', 'ro_RO', 'ro_RO'), ('ru_RU', 'ru_RU', 'ru_RU'),
         ('sv_SE', 'dictionaries/sv_SE', 'sv_SE'), ('tr_TR', 'tr_TR', 'tr_TR'),
         # the languages added on 2026-11-22 (D33) that LibreOffice has a dictionary for
         ('uk_UA', 'uk_UA', 'uk_UA'), ('be_BY', 'be-official', 'be_BY'), ('bg_BG', 'bg_BG', 'bg_BG'),
         ('sr', 'sr', 'sr_RS'), ('hr_HR', 'hr_HR', 'hr_HR'), ('bs_BA', 'bs_BA', 'bs_BA'), ('sl_SI', 'sl_SI', 'sl_SI'),
         ('sk_SK', 'sk_SK', 'sk_SK'), ('sq_AL', 'sq_AL', 'sq_AL'), ('et_EE', 'et_EE', 'et_EE'),
         ('lv_LV', 'lv_LV', 'lv_LV'), ('lt_LT', 'lt', 'lt_LT'), ('is', 'is', 'is_IS'), ('gl', 'gl_ES', 'gl_ES'),
         ('he_IL', 'he_IL', 'he_IL')]


def build_dicts(src, obj, dest, env, runner):
    """LibreOffice 26.8.3's Hunspell dictionaries in /usr/share/hunspell, where Enchant's Hunspell provider looks
    ($XDG_DATA_DIRS/hunspell): NAME.dic and NAME.aff each; each folder's licence and readme files in
    /usr/share/hunspell/LICENSES/FOLDER (the dictionaries' licences are their own: GPL, LGPL, MPL, BSD ...)"""
    import re
    lic_file = re.compile(r'^(README|LICEN|LLICEN|COPYING|AUTHORS)', re.I)
    src = os.path.join(src, 'dictionaries')             # (the tarball's folders, one level down)
    for folder, stem, name in DICTS:
        for ext in ('.dic', '.aff'):
            put(dest, 'usr/share/hunspell/' + name + ext, open(os.path.join(src, folder, *(stem + ext).split('/')), 'rb').read())
    for folder in sorted({f for f, _, _ in DICTS}):
        for sub in ('', 'dictionaries'):
            p = os.path.join(src, folder, sub)
            if os.path.isdir(p):
                for f in sorted(os.listdir(p)):
                    if lic_file.match(f) and os.path.isfile(os.path.join(p, f)):
                        put(dest, 'usr/share/hunspell/LICENSES/%s/%s' % (folder, f), open(os.path.join(p, f), 'rb').read())


def build_tzdata(src, obj, dest, env, runner):
    """IANA's tz database 2026f as Python's tzdata 2026.6 carries it, compiled (TZif): every zone, zone.tab,
    zone1970.tab and iso3166.tab, in /usr/share/zoneinfo; the package's licence (Apache-2.0 for its Python, the
    data public domain) beside them"""
    zi = os.path.join(src, 'tzdata', 'zoneinfo')
    n = 0
    for root, dirs, files in os.walk(zi):
        for f in files:
            if f.endswith('.py') or f.startswith('__'):
                continue
            rel = os.path.relpath(os.path.join(root, f), zi).replace(os.sep, '/')
            put(dest, 'usr/share/zoneinfo/' + rel, open(os.path.join(root, f), 'rb').read())
            n += 1
    lic = os.path.join(src, 'tzdata-2026.6.dist-info', 'licenses', 'LICENSE')
    if os.path.exists(lic):
        put(dest, 'usr/share/zoneinfo/LICENSE', open(lic, 'rb').read())
    print('pkg: tzdata: %d files' % n)


def build_hwdata(src, obj, dest, env, runner):
    """hwdata's tables, as they are (GPL-2.0-or-later; pci.ids and usb.ids also BSD-3-Clause): pci.ids, usb.ids and
    pnp.ids in /usr/share/hwdata -- System Info's names of PCI and USB devices and of displays' makers"""
    for f in ('pci.ids', 'usb.ids', 'pnp.ids'):
        put(dest, 'usr/share/hwdata/' + f, open(os.path.join(src, f), 'rb').read())
    print('pkg: hwdata: pci.ids, usb.ids, pnp.ids')


WPA_CONFIG = '''# GemX's wpa_supplicant (X9a): tools/pkg.py writes this as wpa_supplicant/.config
CONFIG_DRIVER_NL80211=y
CONFIG_LIBNL32=y
CONFIG_DRIVER_WIRED=y
CONFIG_IEEE8021X_EAPOL=y
CONFIG_EAP_MD5=y
CONFIG_EAP_MSCHAPV2=y
CONFIG_EAP_TLS=y
CONFIG_EAP_TLSV1_3=y
CONFIG_EAP_PEAP=y
CONFIG_EAP_TTLS=y
CONFIG_EAP_GTC=y
CONFIG_EAP_PWD=y
CONFIG_TLS=openssl
CONFIG_TLSV11=y
CONFIG_TLSV12=y
CONFIG_PKCS12=y
CONFIG_IPV6=y
CONFIG_CTRL_IFACE=y
CONFIG_WPA_CLI_EDIT=y
CONFIG_SAE=y
CONFIG_OWE=y
CONFIG_OCV=y
CONFIG_IEEE80211R=y
CONFIG_IEEE80211AC=y
CONFIG_IEEE80211AX=y
CONFIG_BACKEND=file
CONFIG_DEBUG_FILE=y
CONFIG_NO_RANDOM_POOL=y
CONFIG_GETRANDOM=y
CONFIG_BGSCAN_SIMPLE=y
CONFIG_AP=y
'''


def build_wpa_supplicant(src, obj, dest, env, runner):
    """wpa_supplicant and wpa_cli: its Makefile with GemX's .config (cports builds it the same way)."""
    make = os.path.join(hostw.BIN, 'make.exe')
    fw = lambda p: p.replace('\\', '/')
    w = os.path.join(src, 'wpa_supplicant')
    open(os.path.join(w, '.config'), 'w', newline='\n').write(WPA_CONFIG)
    nl = fw(os.path.join(S, 'usr', 'include', 'libnl3'))
    # the flags from the environment (cports' make_use_env): on the command line they would override the
    # Makefile's own CFLAGS += -I../src
    e = dict(env)
    e.update({'CFLAGS': '%s -MMD -O2 -Wall -I%s' % (env['CFLAGS'], nl), 'V': '1', 'BINDIR': '/usr/bin'})
    runner([make, '-j4', 'wpa_supplicant', 'wpa_cli'], w, e)
    for p in ('wpa_supplicant', 'wpa_cli'):
        put(dest, 'usr/bin/' + p, open(os.path.join(w, p), 'rb').read())


def build_chrony(src, obj, dest, env, runner):
    """chrony (X28g): its own configure, run in the source by busybox's sh (it compiles and links its tests, runs
    none), with the compiler and flags from the environment; then make and its install."""
    make = os.path.join(hostw.BIN, 'make.exe')
    fw = lambda p: p.replace('\\', '/')
    args = ['--prefix=/usr', '--sbindir=/usr/bin', '--sysconfdir=/etc', '--localstatedir=/var',
            '--chronyrundir=/run/chrony', '--chronyvardir=/var/lib/chrony', '--with-user=_chrony',
            '--host-system=Linux', '--host-release=6.18', '--host-machine=' + arch.ARCH,
            '--disable-nts', '--disable-readline', '--without-nettle', '--without-nss', '--without-tomcrypt',
            '--without-gnutls', '--without-seccomp', '--with-pidfile=/run/chrony/chronyd.pid']
    runner([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', '-c', './configure ' + ' '.join("'%s'" % a for a in args)], src)
    # (its tests fail quietly: without libcap's there is no -u, and INIT's chronyd would end at every start)
    if 'FEAT_PRIVDROP' not in open(os.path.join(src, 'config.h'), encoding='utf-8').read():
        die('chrony: configure found no libcap (FEAT_PRIVDROP): see its config.log')
    runner([make, '-j4', 'chronyd', 'chronyc'], src)
    runner([make, 'install', 'DESTDIR=' + fw(dest)], src)


# ---- X28g: the command-line tools built by their own Makefiles or configure scripts (cports' options) ----
def _make():
    return os.path.join(hostw.BIN, 'make.exe')


def build_iw(src, obj, dest, env, runner):
    """iw: its Makefile, its command table written here -- the Makefile's GNU sed (\\L, cports' gsed) is not the build
    machine's: nl80211.h's NL80211_CMD_ names, each as [NL80211_CMD_X] = "x", the reserved ones left out"""
    import re
    out = []
    for line in open(os.path.join(src, 'nl80211.h'), encoding='utf-8').read().split('\n'):
        if not line.startswith('\tNL80211_CMD_'):
            continue
        m = re.match(r'([^=]*),.*', line[len('\tNL80211_CMD_'):])
        if m and 'reserved' not in m.group(1):
            out.append('\t[NL80211_CMD_%s] = "%s",' % (m.group(1), m.group(1).lower()))
    open(os.path.join(src, 'nl80211-commands.inc'), 'w', newline='\n').write('\n'.join(out) + '\n')
    # (libnl named here: its Makefile asks pkg-config through make's $(shell ... && echo Y), which make on Windows
    # does not answer -- libnl 3's flags and libraries as pkg-config gives them)
    v = ['NO_PKG_CONFIG=1', 'EXTRA_CFLAGS=-DCONFIG_LIBNL30 -I%s/usr/include/libnl3' % S.replace('\\', '/'),
         'LIBS=-lnl-genl-3 -lnl-3', 'PREFIX=/usr', 'SBINDIR=/usr/bin', 'V=1']
    runner([_make(), '-j4'] + v, src)
    runner([_make(), 'install', 'DESTDIR=' + dest.replace('\\', '/')] + v, src)


def build_traceroute(src, obj, dest, env, runner):
    """traceroute: its Makefile, cports' -D_GNU_SOURCE"""
    # (LIBDEPS empty: its Makefile makes -lm a prerequisite, which make looks for in the build machine's /usr/lib)
    v = ['prefix=/usr', 'CC=' + env['CC'], 'CFLAGS=%s -D_GNU_SOURCE' % env['CFLAGS'], 'LDFLAGS=' + env['LDFLAGS'],
         'LIBDEPS=']
    runner([_make()] + v, src)
    runner([_make(), 'install', 'DESTDIR=' + dest.replace('\\', '/')] + v, src)


def build_bc(src, obj, dest, env, runner):
    """bc and dc (Chimera's bc-gh): its configure.sh with cports' options; its strings by gen/strgen.sh, not a program
    built for the build machine (GEN_HOST=0)"""
    # (PC_PATH given: its pkg-config question fails here and ends configure.sh, which runs under set -e)
    # (and CC the compiler alone, its flags in CFLAGS and LDFLAGS: configure.sh runs "$CC" as one word)
    cc = env['CC'].split(' ', 1)
    e = dict(env, PREFIX='/usr', DESTDIR=dest.replace('\\', '/'), GEN_HOST='0', PC_PATH='/usr/lib/pkgconfig',
             CC=cc[0], CFLAGS=cc[1] + ' ' + env['CFLAGS'], LDFLAGS=cc[1] + ' ' + env['LDFLAGS'])
    gen = os.path.join(src, 'gen', 'strgen.sh')     # (its configure ends with make clean, which takes strgen.sh away
    keep = open(gen, 'rb').read()                   # when it is the generator: put back)
    run([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', './configure.sh', '-GM', '-sbc.banner', '-sdc.tty_mode'], src, e,
        os.path.join(OBJ, 'bc.log'))
    open(gen, 'wb').write(keep)
    run([_make(), '-j4', 'GEN_EMU=sh'], src, e, os.path.join(OBJ, 'bc.log'))   # (its strgen.sh by sh: no /bin/sh here)
    run([_make(), 'install', 'GEN_EMU=sh'], src, e, os.path.join(OBJ, 'bc.log'))


def build_pciutils(src, obj, dest, env, runner):
    """lspci and setpci, libpci shared (cports' options); the ID list is hwdata's (/usr/share/hwdata), no kmod,
    no udev's database, no DNS lookups"""
    v = ['HOST=%s-linux' % arch.ARCH, 'ZLIB=yes', 'SHARED=yes', 'DNS=no', 'LIBKMOD=no', 'HWDB=no',
         'SHAREDIR=/usr/share/hwdata', 'MANDIR=/usr/share/man', 'PREFIX=/usr', 'SBINDIR=/usr/bin',
         'CC=' + env['CC'], 'OPT=' + env['CFLAGS'], 'LDFLAGS=' + env['LDFLAGS'], 'AR=llvm-ar', 'RANLIB=llvm-ranlib',
         'STRIP=', 'PKG_CONFIG=' + env['PKG_CONFIG'].replace('\\', '/')]
    runner([_make()] + v, src)
    runner([_make(), 'install', 'install-lib', 'DESTDIR=' + dest.replace('\\', '/')] + v, src)
    for rel in ('usr/bin/update-pciids', 'usr/share/man/man8/update-pciids.8'):   # (it fetches pci.ids into the
        p = os.path.join(dest, *rel.split('/'))                                 # sealed slot: no)
        if os.path.exists(p):
            os.remove(p)
    hw = os.path.join(dest, 'usr', 'share', 'hwdata')          # (hwdata's own, cports: "provided by hwdata-pci")
    if os.path.isdir(hw):
        hostw.rmtree(hw)


def build_mandoc(src, obj, dest, env, runner):
    """mandoc (man, apropos, mandoc): cports' configure.local; its configure compiles its tests, runs none (cports'
    cross.patch)"""
    open(os.path.join(src, 'configure.local'), 'w', newline='\n').write(
        'PREFIX=/usr\nSBINDIR=/usr/bin\nMANDIR=/usr/share/man\nOSNAME="GemX"\n'
        'CFLAGS="%s"\nLDFLAGS="%s"\nCC="%s"\nAR=llvm-ar\nLN="ln -sf"\nHAVE_REWB_BSD=0\nUTF8_LOCALE=C.UTF-8\n'
        'BINM_PAGER=less\nMANPATH_DEFAULT="/usr/local/share/man:/usr/share/man"\nMANPATH_BASE="/usr/share/man"\n'
        % (env['CFLAGS'], env['LDFLAGS'], env['CC']))
    runner([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', './configure'], src)
    runner([_make(), '-j4'], src)
    runner([_make(), 'install', 'DESTDIR=' + dest.replace('\\', '/')], src)


def build_iproute2(src, obj, dest, env, runner):
    """iproute2's ip and ss (lib, ip, misc): its own configure (no libbpf, its colours when the terminal has them)"""
    runner([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', './configure', '--color', 'auto', '--libbpf_force', 'off'],
           src)
    v = ['SUBDIRS=lib ip misc', 'HOSTCC=' + BUILD_CC, 'SBINDIR=/usr/bin', 'V=1']
    runner([_make(), '-j4'] + v, src)
    runner([_make(), 'install', 'DESTDIR=' + dest.replace('\\', '/')] + v, src)
    for rel in ('usr/include', 'usr/share/man/man3'):         # (cports': nothing includes its one header)
        p = os.path.join(dest, *rel.split('/'))
        if os.path.isdir(p):
            hostw.rmtree(p)


CUSTOM = {'bzip2': build_bzip2, 'openssl': lambda *a: build_openssl(*a), 'ca-certificates': build_ca, 'emutos': build_emutos,
          'ffmpeg': build_ffmpeg, 'wpa_supplicant': build_wpa_supplicant, 'sqlite': build_sqlite,
          'icu': build_icu, 'wpe': build_wpe, 'shared-mime-info': build_mime,
          'librsvg': build_rsvg, 'hunspell': build_hunspell, 'dicts': build_dicts,
          'wv': lambda *a: __import__('abiword').build_wv(*a),
          'abiword': lambda *a: __import__('abiword').build_abiword(*a),
          'libetpan': lambda *a: __import__('mail').build_etpan(*a), 'tzdata': build_tzdata, 'hwdata': build_hwdata,
          'libcap': build_libcap, 'llvm': build_llvm, 'libelf': build_libelf, 'chrony': build_chrony,
          'iw': build_iw, 'traceroute': build_traceroute, 'bc': build_bc, 'pciutils': build_pciutils,
          'mandoc': build_mandoc, 'iproute2': build_iproute2}


def die(msg):
    sys.exit('pkg: ' + msg)


def pin(name):
    """The pinned source: folder pkg/NAME, or the recipe's 'pin' = (folder, part of the URL) for a
    source the host tools already pin (OpenSSL)."""
    want = RECIPES.get(name, {}).get('pin', ('pkg/' + name, ''))
    for folder, url, a, h in fetch.pins():
        if folder == want[0] and want[1] in url:
            return fetch.path_of(folder, url)
    die('no pin for %s (pins.txt, folder %s)' % (name, want[0]))


# meson through tools/mesonw.py (one fix for Python 3.13+ on Windows), with the venv's Python
MESON = [os.path.join('D:\\claudelocal', 'tools-venv', 'mesa', 'Scripts', 'python.exe'),
         os.path.join(HERE, 'mesonw.py')]


def mesa_tools(src, env):
    """X26a: Mesa's extra programs -- the cross file's llvm-config (tools/llvmconfig.py for GemX's LLVM, the llvm
    package's) and the build machine's mesa_clc, vtn_bindgen2 and glslangValidator (tools/mesaclc.py).  X26b, NVK's
    Rust: rustc for GemX (the cross file's: meson links with GemX's clang, the C compiler, as cargo_env's) and for
    the build machine (its proc macros: llvm-mingw's clang links, tools/bindgen.py's way), bindgen with libclang's
    folder, and Mesa's crate wraps' files in its packagecache.  Returns the cross lines, the native ones, the
    environment's additions and the cross file's properties (bindgen's clang: GemX's target and sysroot)."""
    import bindgen, glob, mesaclc, re, rust
    fw = lambda p: p.replace('\\', '/')
    for n in ('mesa_clc', 'vtn_bindgen2', 'glslangValidator'):
        if not os.path.exists(os.path.join(mesaclc.PREFIX, 'bin', n + '.exe')):
            die('no %s.exe (py -I tools\\mesaclc.py)' % n)
    comps = os.path.join(DEST, 'llvm.components')
    cross = "llvm-config = ['%s', '-I', '%s', '--sysroot=%s', '--components-file=%s']\n" % (
        fw(sys.executable), fw(os.path.join(HERE, 'llvmconfig.py')), fw(S), fw(comps))
    native = ''.join("%s = '%s'\n" % (n, fw(os.path.join(mesaclc.PREFIX, 'bin', n + '.exe')))
                     for n in ('mesa_clc', 'vtn_bindgen2', 'glslangValidator'))
    if not (os.path.exists(bindgen.EXE) and os.path.exists(bindgen.CBINDGEN)):
        die('no bindgen.exe or cbindgen.exe (py -I tools\\bindgen.py)')
    rust.install()
    rust.cargo_env(os.path.join(hostw.HOST, 'cargo-vendor-none'))     # (its libgcc_s shim, rust-shim)
    rustc = fw(os.path.join(rust.PREFIX, 'bin', 'rustc.exe'))
    q = lambda words: '[' + ', '.join("'%s'" % w for w in words) + ']'
    cross += 'rust = %s\n' % q([rustc, '--target', rust.TARGET, '-C', 'target-feature=-crt-static',
                                '-C', 'link-self-contained=no', '-C', 'relocation-model=pic',
                                '-C', 'link-arg=-L' + fw(os.path.join(hostw.HOST, 'rust-shim'))])
    cross += "bindgen = '%s'\n" % fw(bindgen.EXE)        # (Mesa's find_program('bindgen'): the cross file's)
    link = bindgen.windows_link()
    native += 'c = %s\nrust = %s\nbindgen = \'%s\'\ncbindgen = \'%s\'\n' % (
        q([fw(bindgen.LINKER)]), q([rustc] + link[2:]), fw(bindgen.EXE), fw(bindgen.CBINDGEN))
    # Mesa's crate wraps' sources, as meson looks for them (subprojects/packagecache/SOURCE_FILENAME)
    fetch.fetch('pkg/mesa-crates')
    cache = os.path.join(src, 'subprojects', 'packagecache')
    os.makedirs(cache, exist_ok=True)
    for folder, url, a, h in fetch.pins():
        if folder != 'pkg/mesa-crates':
            continue
        crate = fetch.path_of(folder, url)
        for w in glob.glob(os.path.join(src, 'subprojects', '*.wrap')):
            wrap = open(w, encoding='utf-8').read()
            if h in wrap:
                name = re.search(r'^source_filename\s*=\s*(\S+)', wrap, re.M).group(1)
                shutil.copyfile(crate, os.path.join(cache, name))
    target = [w for w in env['CC'].split() if w.startswith(('--target=', '--sysroot=', '-resource-dir='))]
    props = {'bindgen_clang_arguments': q(target)}
    return cross, native, {'LIBCLANG_PATH': os.path.dirname(bindgen.EXE)}, props


def meson_cross(env, path, props=None, bins=''):
    """A meson cross file for GEMX_ARCH's linux-musl from the same compilers and flags; props: a recipe's
    answers to run-time checks (GLib's), as [properties]; bins: more [binaries] lines (Mesa's llvm-config)."""
    q = lambda words: '[' + ', '.join("'%s'" % w for w in words) + ']'
    cc, cxx = env['CC'].split(), env['CXX'].split()
    text = ('[binaries]\nc = %s\ncpp = %s\nar = \'llvm-ar\'\nstrip = \'llvm-strip\'\nnm = \'llvm-nm\'\n'
            'pkg-config = \'%s\'\n%s%s\n[properties]\nneeds_exe_wrapper = true\n'
            'pkg_config_libdir = %s\nsys_root = \'%s\'\n%s\n'
            '[built-in options]\nc_args = %s\ncpp_args = %s\nc_link_args = %s\ncpp_link_args = %s\n\n'
            '[host_machine]\nsystem = \'linux\'\ncpu_family = \'%s\'\ncpu = \'%s\'\nendian = \'little\'\n'
            % (q(cc), q(cxx), env['PKG_CONFIG'], bins, glib_binaries(), q(env['PKG_CONFIG_LIBDIR'].split(';')),
               env['PKG_CONFIG_SYSROOT_DIR'], ''.join('%s = %s\n' % kv for kv in (props or {}).items()),
               q(env['CFLAGS'].split()), q(env['CXXFLAGS'].split()),
               q(env['LDFLAGS'].split()), q(env['LDFLAGS'].split()), arch.A['meson'], arch.A['meson']))
    open(path, 'w', newline='\n').write(text)
    return path


def build_openssl(src, obj, dest, env, runner):
    """OpenSSL for the system: its Configure (linux-x86_64, cports' options), run with perl.exe."""
    perl = os.path.join(hostw.BIN, 'perl.exe')
    make = os.path.join(hostw.BIN, 'make.exe')
    e = dict(env)
    e['PERL'] = perl.replace('\\', '/')
    # flags as VAR=value: loose words like '-isystem DIR' read as a second target
    # recipes/openssl/gemx.conf: linux-x86_64 with response files (libcrypto.so's link is > 32 KB)
    conf = os.path.join(REPO, 'recipes', 'openssl', 'gemx.conf').replace('\\', '/')
    cfg = [perl, src.replace('\\', '/') + '/Configure', '--config=' + conf, 'gemx-' + arch.ARCH, '--prefix=/usr',
           '--openssldir=/etc/ssl',
           '--libdir=lib', 'shared', 'no-tests', 'no-docs', 'no-zstd', 'no-brotli'] + (
           # (the NIST curves' 128-bit arithmetic: 64-bit machines only, X18)
           [] if not arch.WIDE else ['enable-ec_nistp_64_gcc_128']) + [
           'CC=' + env['CC'], 'AR=llvm-ar', 'RANLIB=llvm-ranlib', 'CFLAGS=' + env['CFLAGS'],
           'LDFLAGS=' + env['LDFLAGS']]
    runner(cfg, obj, e)
    runner([make, '-j4', 'build_libs'], obj, e)
    runner([make, '-j4', 'build_programs'], obj, e)
    runner([make, '-j1', 'install_sw', 'install_ssldirs', 'DESTDIR=' + dest.replace('\\', '/')], obj, e)


def tool_env():
    e = hostw.env()
    fw = lambda p: p.replace('\\', '/')
    # the runtime and linker choice live in CC (libtool drops --rtlib and -fuse-ld from link lines);
    # -Qunused-arguments keeps the link-only flags quiet on compiles, else -Werror checks fail;
    # GemX's loader too (a link line without LDFLAGS got clang's /lib/ld-musl-x86_64.so.1: libxo's xo)
    base = ('--target=%s --sysroot=%s -resource-dir=%s --rtlib=compiler-rt --unwindlib=libunwind '
            '-fuse-ld=lld -Qunused-arguments -Wl,--dynamic-linker=%s %s' % (TARGET, fw(S), fw(sysroot.RESOURCE), LOADER,
                                                                         arch.CPU_FLAGS)).rstrip()
    fortify = os.path.join(S, 'usr', 'include', 'fortify')
    cflags = HARDEN + (' -isystem %s -D_FORTIFY_SOURCE=3' % fw(fortify) if os.path.isdir(fortify) else '')
    e.update({
        'CC': 'clang ' + base, 'CXX': 'clang++ %s -stdlib=libc++ -nostdinc++ -isystem %s' % (
            base, fw(os.path.join(S, 'usr', 'include', 'c++', 'v1'))),
        'CFLAGS': cflags, 'CXXFLAGS': cflags,
        # (32-bit ARM: libtool links a C++ shared library -nostdlib and drops compiler-rt's archive, whose
        # helpers -- __aeabi_idiv, the ARMv6's division -- the library needs: given to the linker itself, X18)
        'LDFLAGS': '-fuse-ld=lld -Wl,-z,relro,-z,now -Wl,--dynamic-linker=' + LOADER + (
            ' -Wl,' + fw(os.path.join(sysroot.RESOURCE, 'lib', arch.TRIPLE_FULL, 'libclang_rt.builtins.a'))
            if arch.ARCH == 'arm' else ''),
        # LD: libtool asks clang for 'ld' and gets llvm-mingw's Windows linker front end (then no
        # shared libraries); ld.lld is the ELF linker
        'LD': 'ld.lld', 'AR': 'llvm-ar', 'RANLIB': 'llvm-ranlib', 'NM': 'llvm-nm', 'STRIP': 'llvm-strip',
        'OBJCOPY': 'llvm-objcopy', 'OBJDUMP': 'llvm-objdump', 'READELF': 'llvm-readelf',
        # forward slashes: shell scripts eat backslashes; each architecture's own (two sessions' builds at once)
        'TMPDIR': fw(os.path.join(GEMX, 'tmp' if arch.ARCH == 'x86_64' else 'tmp-' + arch.ARCH)),
        # programs some packages build to run during the build (ncurses' make_hash ...)
        # (RISC-V: clang on PATH is GemX's LLVM, D52 -- the build machine's through host\llvmw, llvm-mingw's, X27g)
        'BUILD_CC': BUILD_CC, 'CC_FOR_BUILD': BUILD_CC,
        # (NCURSES_STATIC: ncurses' headers would use DLL imports on Windows)
        'BUILD_CPPFLAGS': '-DNCURSES_STATIC -isystem ' + fw(hostw.HINC),
        # (bash's mkbuiltins calls mkdir with a mode: the compat header and library)
        'CPPFLAGS_FOR_BUILD': '-isystem %s -include winhost.h' % fw(hostw.HINC),
        'LDFLAGS_FOR_BUILD': '-L%s %s %s' % (fw(hostw.LIB), fw(os.path.join(hostw.LIB, 'binmode.o')),
                                             fw(os.path.join(hostw.LIB, 'libwinhost.a'))),
        # (e2fsprogs' names for the same: its table generators and subst)
        'BUILD_CFLAGS': '-isystem %s -include winhost.h' % fw(hostw.HINC),
        'BUILD_LDFLAGS': '-L%s %s %s' % (fw(hostw.LIB), fw(os.path.join(hostw.LIB, 'binmode.o')),
                                         fw(os.path.join(hostw.LIB, 'libwinhost.a'))),
        # OpenSSH's configure finds no sh (no .exe) and takes SH only as an absolute path
        'SH': fw(os.path.join(hostw.BIN, 'sh.exe')),
        'NINJA': fw(sysroot.NINJA),                     # meson looks for it on PATH otherwise
        'PKG_CONFIG': fw(os.path.join(hostw.BIN, 'pkg-config.exe')),
        'PKG_CONFIG_LIBDIR': ';'.join(fw(os.path.join(S, 'usr', d, 'pkgconfig')) for d in ('lib', 'share')),
        'PKG_CONFIG_SYSROOT_DIR': fw(S),
        # autoconf can't find busybox's applets without .exe
        'SED': 'sed', 'GREP': 'grep', 'EGREP': 'grep -E', 'FGREP': 'grep -F', 'AWK': 'awk', 'MKDIR_P': 'mkdir -p',
        'ac_cv_path_SED': 'sed', 'ac_cv_path_GREP': 'grep', 'ac_cv_path_EGREP': 'grep -E',
        'ac_cv_path_FGREP': 'grep -F', 'ac_cv_path_EGREP_TRADITIONAL': 'grep -E',
        'gl_cv_posix_shell': 'sh',              # gnulib's probe looks in Unix paths
        # answers configure can't get by running programs in a cross build (musl's behaviour)
        'ac_cv_func_malloc_0_nonnull': 'yes', 'ac_cv_func_realloc_0_nonnull': 'yes',
    })
    os.makedirs(e['TMPDIR'], exist_ok=True)
    # Windows' programs too (win_flex's ~flex_out_main_N files: two architectures' Mesa builds at once clashed in
    # the user's %TEMP%, X27)
    e['TEMP'] = e['TMP'] = e['TMPDIR'].replace('/', '\\')
    return e


def run(cmd, cwd, env, log):
    exe = cmd[0] if os.path.isabs(cmd[0]) else shutil.which(cmd[0], path=env['PATH'])
    with open(log, 'a', encoding='utf-8', errors='replace') as f:
        f.write('\n$ %s\n' % ' '.join(cmd))
        f.flush()
        r = subprocess.run([exe] + cmd[1:], cwd=cwd, env=env, stdout=f, stderr=subprocess.STDOUT)
    if r.returncode:
        print(open(log, encoding='utf-8', errors='replace').read()[-4000:])
        die('failed: %s (log %s)' % (' '.join(cmd[:3]), log))


def unpack(name):
    """The source, with recipes/NAME/*.patch applied (busybox patch -p1)."""
    tarball = pin(name)
    patches = sorted(os.path.join(REPO, 'recipes', name, p) for p in os.listdir(os.path.join(REPO, 'recipes', name))
                     if p.endswith('.patch')) if os.path.isdir(os.path.join(REPO, 'recipes', name)) else []
    h = hashlib.sha256(open(tarball, 'rb').read(1 << 20))
    for p in patches:
        h.update(open(p, 'rb').read())
    top = os.path.join(SRC, name)
    stamp = os.path.join(top, '.gemx-' + h.hexdigest()[:16])
    if os.path.exists(stamp):
        return top
    if os.path.isdir(top):
        hostw.rmtree(top)
    os.makedirs(SRC, exist_ok=True)
    tmp = top + '.unpack'
    if os.path.isdir(tmp):
        hostw.rmtree(tmp)
    if tarball.endswith(('.zip', '.whl')):      # (SDL3's release is a zip in cports; tzdata's a wheel)
        import zipfile
        with zipfile.ZipFile(tarball) as z:
            z.extractall(tmp)
    else:
        with tarfile.open(tarball) as t:
            # names Windows cannot hold (NetSurf's fuzzing samples, "id:000023,src:...") left out
            ok = [mb for mb in t.getmembers() if not any(c in mb.name for c in ':*?"<>|')]
            t.extractall(tmp, members=ok, filter='tar')
    inner = os.listdir(tmp)
    os.rename(os.path.join(tmp, inner[0]) if len(inner) == 1 else tmp, top)
    if os.path.isdir(tmp):
        hostw.rmtree(tmp)
    for p in patches:
        run([os.path.join(hostw.BIN, 'busybox.exe'), 'patch', '-p1', '-i', p], top, tool_env(),
            os.path.join(GEMX, 'tmp', name + '-patch.log'))
    open(stamp, 'w').close()
    return top


def drop_runpath(path):
    """An ELF file's DT_RPATH/DT_RUNPATH entries removed, the rest of .dynamic moved up (what
    patchelf --remove-rpath does): GemX's libraries are all in /System/lib, and meson keeps the
    sysroot's lib folder as an install RUNPATH for libraries it found by their full path.
    True if the file changed."""
    with open(path, 'rb') as f:
        data = bytearray(f.read())
    if data[:4] != b'\x7fELF' or data[4] not in (1, 2):
        return False
    wide = data[4] == 2                     # (ELF32: 32-bit ARM's, X18)
    dyn = '<qQ' if wide else '<iI'
    phoff = struct.unpack_from('<Q' if wide else '<I', data, 32 if wide else 28)[0]
    phentsize, phnum = struct.unpack_from('<HH', data, 54 if wide else 42)
    for i in range(phnum):
        if wide:
            p_type, _, off, _, _, size, _, _ = struct.unpack_from('<IIQQQQQQ', data, phoff + i * phentsize)
        else:
            p_type, off, _, _, size, _, _, _ = struct.unpack_from('<IIIIIIII', data, phoff + i * phentsize)
        if p_type != 2:
            continue
        entries = []
        for k in range(0, size, struct.calcsize(dyn)):
            tag, val = struct.unpack_from(dyn, data, off + k)
            if tag == 0:
                break
            entries.append((tag, val))
        keep = [e for e in entries if e[0] not in (15, 29)]
        if len(keep) == len(entries):
            return False
        body = b''.join(struct.pack(dyn, a, b) for a, b in keep)
        data[off:off + size] = body + bytes(size - len(body))      # zeros: DT_NULL entries
        with open(path, 'wb') as f:
            f.write(data)
        return True
    return False


def merge(name):
    """out\\pkg\\NAME into the sysroot (files) and out\\root (files + spec lines for links)."""
    dest = os.path.join(DEST, name)
    rec = os.path.join(DEST, name + '.json')
    try:
        before = json.load(open(rec, encoding='utf-8'))
    except (OSError, ValueError):
        before = {}
    links, files = [], []
    for root, dirs, names in os.walk(dest):
        rel = os.path.relpath(root, dest)
        for n in dirs + names:
            p = os.path.join(root, n)
            r = os.path.normpath(os.path.join(rel, n))
            if os.path.islink(p):
                target = os.readlink(p).replace('\\', '/')
                links.append('l /%s %s' % (r.replace(os.sep, '/'), target))
                real = os.path.normpath(os.path.join(root, target))
                if os.path.isfile(real):
                    os.makedirs(os.path.dirname(os.path.join(S, r)), exist_ok=True)
                    shutil.copyfile(real, os.path.join(S, r))
                    files.append(r.replace(os.sep, '/'))
            elif os.path.isfile(p):
                for top in (S, ROOT):
                    d = os.path.join(top, r)
                    os.makedirs(os.path.dirname(d), exist_ok=True)
                    shutil.copyfile(p, d)
                files.append(r.replace(os.sep, '/'))
    # the last build's files this one has not (a new version's: FFmpeg 8's libraries beside 9's, X28h) and its links
    gone = set(before.get('files', [])) - set(files)
    for r in sorted(gone):
        for top in (S, ROOT):
            d = os.path.join(top, *r.split('/'))
            if os.path.isfile(d) or os.path.islink(d):
                os.remove(d)
    stale = set(before.get('links', [])) - set(links)
    old = open(SPEC, encoding='utf-8').read().splitlines() if os.path.exists(SPEC) else []
    keep = [l for l in old if not l.startswith('# ' + name + ' ') and l not in links and l not in stale]
    with open(SPEC, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(keep + links) + ('\n' if keep or links else ''))
    json.dump({'links': links, 'files': files}, open(rec, 'w'))
    if gone or stale:
        print('pkg: %s: %d files and %d links of its last build removed' % (name, len(gone), len(stale)))


def built(name):
    return os.path.exists(os.path.join(DEST, name + '.json'))


def build(name, done=None):
    """Build NAME; its dependencies only when they aren't built yet."""
    done = done if done is not None else set()
    if name in done:
        return
    r = RECIPES.get(name) or die('no recipe ' + name)
    for d in r.get('deps', []) + r.get('deps_' + arch.ARCH, []):     # (deps_ARCH: one arch's, X26a)
        if not built(d):
            build(d, done)
    src = unpack(name) if r['style'] != 'cports-files' and name != 'ca-certificates' and not r.get('nosrc') else None
    obj = os.path.join(OBJ, name)
    dest = os.path.join(DEST, name)
    for p in (obj, dest):
        if os.path.isdir(p):
            hostw.rmtree(p)
    os.makedirs(obj)
    os.makedirs(dest)
    log = os.path.join(OBJ, name + '.log')
    if os.path.exists(log):
        os.remove(log)
    env = tool_env()
    if r.get('ldflags'):                    # a recipe's own link flags (cports' linkundefver: S-Lang)
        env['LDFLAGS'] = ' '.join([env['LDFLAGS']] + r['ldflags'])
    fw = lambda p: p.replace('\\', '/')
    make = os.path.join(hostw.BIN, 'make.exe')
    style = r['style']
    if style == 'autoconf':
        # gettext's po/Makefile runs msgfmt: a shell script on the host's path that runs tools/msgfmt.py
        msgfmt = os.path.join(hostw.HOST, 'bin', 'msgfmt')
        open(msgfmt, 'w', newline='\n').write('#!/bin/sh\nexec "%s" -I "%s" "$@"\n' % (
            fw(sys.executable), fw(os.path.join(HERE, 'msgfmt.py'))))
        # intltool (X11b): tools/intltool.py for its three scripts; its Perl Git's, told XML::Parser is there
        # GLib's generators for autoconf's builds (goffice's marshalers, X11b): the scripts GLib's build made
        for tool in ('glib-genmarshal', 'glib-mkenums'):
            open(os.path.join(hostw.HOST, 'bin', tool), 'w', newline='\n').write('#!/bin/sh\nexec "%s" -I "%s" "$@"\n' % (
                fw(sys.executable), fw(os.path.join(HOST_GLIB, tool))))
        for tool, script in (('glib-compile-schemas', 'gschemas.py'), ('glib-compile-resources', 'gresources.py')):
            open(os.path.join(hostw.HOST, 'bin', tool), 'w', newline='\n').write(
                '#!/bin/sh\nexec "%s" -I "%s" "$@"\n' % (fw(sys.executable), fw(os.path.join(HERE, script))))
        for mode in ('update', 'merge', 'extract', 'xgettext', 'msgmerge', 'itstool', 'xmllint'):
            wrapper = ('intltool-' if mode in ('update', 'merge', 'extract') else '') + mode
            open(os.path.join(hostw.HOST, 'bin', wrapper), 'w', newline='\n').write(
                '#!/bin/sh\nexec "%s" -I "%s" %s "$@"\n' % (fw(sys.executable), fw(os.path.join(HERE, 'intltool.py')), mode))
        open(os.path.join(hostw.HOST, 'bin', 'intltool-perl'), 'w', newline='\n').write(
            '#!/bin/sh\n[ "$1" = "-e" ] && [ "$2" = "require XML::Parser" ] && exit 0\n'
            'exec "C:/Program Files/Git/usr/bin/perl.exe" "$@"\n')
        args = ['--host=' + arch.GNU_TRIPLE, '--build=x86_64-w64-mingw32', '--prefix=/usr', '--sysconfdir=/etc',
                '--localstatedir=/var', '--libdir=/usr/lib'] + r.get('configure', []) + r.get('configure_' + arch.ARCH, [])   # (configure_ARCH: one arch's)
        if r.get('pre'):                        # configure's tools from the host (m4_build)
            args += PRE[r['pre']](src, env).get('configure', [])
        if arch.ARCH.startswith('riscv'):       # (X27g: a config.sub older than RISC-V -- libxo's 2013 one -- ncurses' new)
            fresh = os.path.join(unpack('ncurses'), 'config.sub')
            for dp, _d, fs in os.walk(src):
                if 'config.sub' in fs and b'riscv' not in open(os.path.join(dp, 'config.sub'), 'rb').read():
                    shutil.copyfile(fresh, os.path.join(dp, 'config.sub'))
        if r.get('in_tree'):                    # configure writes into the source tree (dhcpcd)
            obj = src
        rel = os.path.relpath(src, obj).replace('\\', '/')
        run([os.path.join(hostw.BIN, 'busybox.exe'), 'sh', '-c', '%s/configure %s' % (rel, ' '.join(
            "'%s'" % a for a in args))], obj, env, log)
        run([make, '-j4'] + r.get('make_args', []), obj, env, log)            # (make_args: Enchant's no-groff)
        run([make, 'install', 'DESTDIR=' + fw(dest)] + r.get('make_args', []) + r.get('install', []), obj, env, log)
    elif style == 'make':
        run([make, '-C', fw(src)] + r.get('make', []), obj, env, log)
        run([make, '-C', fw(src)] + r.get('make', []) + ['DESTDIR=' + fw(dest)] + r.get('install', ['install']),
            obj, env, log)
    elif style == 'cmake':
        rt = '-resource-dir=%s --rtlib=compiler-rt --unwindlib=libunwind -Qunused-arguments' % fw(sysroot.RESOURCE)
        pre = PRE[r['pre']](src, env) if r.get('pre') else {}     # sources put in, flags added (sdl3_gem)
        cf = ' '.join([env['CFLAGS'], rt] + pre.get('cflags', []))
        lf = ' '.join([env['LDFLAGS']] + pre.get('ldflags', []))
        extra = ['-DCMAKE_INSTALL_PREFIX=/usr', '-DCMAKE_TRY_COMPILE_TARGET_TYPE=EXECUTABLE',
                 '-DCMAKE_C_FLAGS=' + cf, '-DCMAKE_CXX_FLAGS=%s %s -stdlib=libc++ -nostdinc++ -isystem %s' % (
                     env['CXXFLAGS'], rt, fw(os.path.join(S, 'usr', 'include', 'c++', 'v1'))),
                 '-DCMAKE_CXX_STANDARD_LIBRARIES=-lc++',
                 '-DCMAKE_EXE_LINKER_FLAGS=' + env['LDFLAGS'], '-DCMAKE_SHARED_LINKER_FLAGS=' + lf,
                 '-DCMAKE_INSTALL_LIBDIR=lib'] + r.get('cmake', []) + r.get('cmake_' + arch.ARCH, []) + pre.get('cmake', [])
        sysroot.cmake_cross(src, obj, extra, destdir=dest,
                            env={k: env[k] for k in ('PKG_CONFIG', 'PKG_CONFIG_LIBDIR', 'PKG_CONFIG_SYSROOT_DIR')})
    elif style == 'cports-files':
        for f, rel in r['files'].items():
            put(dest, rel, cports_file('main/%s/files/%s' % (name, f)))
    elif style == 'custom':
        CUSTOM[name](src, obj, dest, env, lambda cmd, cwd, e=env: run(cmd, cwd, e, log))
    elif style == 'meson':
        hwdb = os.path.join(src, 'src', 'etnaviv', 'hwdb', 'hwdb.h.py')
        if name == 'mesa' and os.path.exists(hwdb):
            # (X27h: etnaviv's hwdb.h.py reads the Vivante headers by pycparser, whose preprocessor is a 'cpp' on PATH:
            # Windows has none -- llvm-mingw's clang, the headers include nothing)
            t = open(hwdb, encoding='utf-8', newline='').read()
            if 'use_cpp=True, cpp_args' in t:
                open(hwdb, 'w', encoding='utf-8', newline='').write(t.replace('use_cpp=True, cpp_args', 'use_cpp=True, '
                    'cpp_path=%r, cpp_args' % fw(os.path.join(hostw.LLVM_MINGW, 'x86_64-w64-mingw32-clang.exe'))))
        if r.get('pre'):                        # sources put in, flags added (gtk3_gem)
            pre = PRE[r['pre']](src, env)
            env = dict(env)
            env['CFLAGS'] = ' '.join([env['CFLAGS']] + pre.get('cflags', []))
            env['LDFLAGS'] = ' '.join([env['LDFLAGS']] + pre.get('ldflags', []))
        tools = mesa_tools(src, env) if r.get('mesa_tools_' + arch.ARCH) else ('', '', {}, {})
        env = dict(env, **tools[2])
        cross = meson_cross(env, os.path.join(obj, 'cross.ini'), dict(r.get('cross_props') or {}, **tools[3]), tools[0])
        native = os.path.join(obj, 'native.ini')    # the build machine's tools too (meson's i18n looks there)
        open(native, 'w', newline='\n').write('[binaries]\n' + glib_binaries() + tools[1])
        build_dir = os.path.join(obj, 'build')
        run(MESON + ['setup', fw(build_dir), fw(src), '--cross-file', fw(cross), '--native-file', fw(native),
                     '--prefix=/usr', '--libdir=lib',
             '--sysconfdir=/etc', '--localstatedir=/var', '--buildtype=release', '--wrap-mode=nodownload']
            + r.get('meson', []) + r.get('meson_' + arch.ARCH, []), obj, env, log)   # (meson_ARCH: one arch's)
        run(MESON + ['compile', '-C', fw(build_dir)], obj, env, log)
        e = dict(env)
        e['DESTDIR'] = fw(dest)
        run(MESON + ['install', '-C', fw(build_dir), '--no-rebuild'], obj, e, log)
    else:
        die('unknown style ' + style)
    if r.get('hook'):
        HOOKS[r['hook']](src, obj, dest, env)
    for a, b in r.get('move', []):          # cports' rename()
        os.makedirs(os.path.dirname(os.path.join(dest, *b.split('/'))), exist_ok=True)
        os.rename(os.path.join(dest, *a.split('/')), os.path.join(dest, *b.split('/')))
    for rel in r.get('remove', []):         # cports' uninstall()
        p = os.path.join(dest, *rel.split('/'))
        if os.path.islink(p) or os.path.isfile(p):
            os.remove(p)
    for rt, _, fs in os.walk(dest):         # libtool's .la files, as cports drops them: their /usr/lib paths
        for f in fs:                        # point a cross link at the build machine (Geany's libpng16.la)
            if f.endswith('.la'):
                os.remove(os.path.join(rt, f))
    n = sum(drop_runpath(os.path.join(rt, f)) for rt, _, fs in os.walk(dest) for f in fs
            if not os.path.islink(os.path.join(rt, f)))
    if n:
        print('pkg: %s: RUNPATH removed from %d files' % (name, n))
    merge(name)
    done.add(name)
    print('pkg: %s built' % name)


if __name__ == '__main__':
    if not sys.argv[1:] or sys.argv[1] == 'list':
        for n in RECIPES:
            print('%-20s %s' % (n, 'built' if os.path.exists(os.path.join(DEST, n + '.json')) else '-'))
        sys.exit(0)
    done = set()
    for n in sys.argv[1:]:
        build(n, done)
