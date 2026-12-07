# Build tools

Every program in `tools/`, the build's own. Each one is Python, run on the Windows build host from the
repository's root with `py -I tools\NAME.py` (`-I`: Python's isolated mode, so nothing from the environment or
the current folder is imported). Each tool's header comment is its documentation; what follows is taken from those
headers, so read the tool itself for the whole story. The Manual's Part II tells you which to run and in what order.

<!-- mkref: tools -->
