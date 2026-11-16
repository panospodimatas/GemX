# gioquery.py - gio-querymodules for the cross builds (X10a): a module cache made at install is not needed
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gioquery.py FOLDER...
#
# meson's gnome.post_install (glib-networking's TLS module) runs gio-querymodules on the folder it installed
# into.  Cross-built, there is no gio-querymodules to run, and none is needed: GIO reads every module in
# /System/lib/gio/modules when it finds no giomodule.cache there.  This says so and does nothing.
import sys

print('gioquery: no giomodule.cache for %s (GIO reads the folder)' % ' '.join(sys.argv[1:]))
