# mesonw.py - meson for the cross builds on Windows, with one fix (X4)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   <the venv's python> tools\mesonw.py ARGS...      as meson ARGS...
#
# Since Python 3.13 a path such as /usr/share is not absolute on Windows (it has no drive), and
# meson's is_parent_path asserts that both its paths are alike: GLib's declare_dependency with
# 'schemasdir=/usr/share/...' stops the configuration with "Unhandled python exception".  Paths
# of two kinds are not inside one another: answered so, everything else is meson's own.
# (mesonmain first: importing it puts meson's own pathlib in place, which its saved state needs.)
import os, sys

from mesonbuild import mesonmain
from mesonbuild.utils import universal

_is_parent_path = universal.is_parent_path


def is_parent_path(parent, trial):
    if os.path.isabs(parent) != os.path.isabs(trial):
        return False
    return _is_parent_path(parent, trial)


universal.is_parent_path = is_parent_path
import mesonbuild.interpreter.interpreter as _interp  # noqa: E402  (it imported the name itself)
if hasattr(_interp, 'is_parent_path'):
    _interp.is_parent_path = is_parent_path

sys.exit(mesonmain.main())
