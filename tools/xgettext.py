#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
xgettext.py - xgettext for meson's cross file (tools/pkg.py's [binaries]): tools/intltool.py's xgettext mode -- found,
it lets a build that asks for it (libsoup's, at-spi2-core's: "if xgettext.found() subdir('po')") build its
translations (2026-11-22); a build never runs it for a catalogue, only the .po files' upkeep does
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import intltool  # noqa: E402

if __name__ == '__main__':
    sys.exit(intltool.main(['xgettext'] + sys.argv[1:]))
