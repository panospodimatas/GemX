# Gates

A gate is a test of the whole system: it boots a GemX disk in QEMU and checks one part of it from outside, over
SSH, QEMU's monitor and the screen. The gates are `tests/qemu/NAME.py`; `tools/gates.py` knows which gates a
change needs, from the paths it touches, and runs them. The Manual's chapter on testing and gates explains how to
write and run one.

- `py -I tools\gates.py` lists the gates the change since `origin/main` needs; `--run` runs them.
- `py -I tools\gates.py --push --run` adds the quick set: run it before every push.
- `py -I tools\gates.py --full --run` runs them all: before an ISO, and weekly.

The table: each gate's purpose (from its header), the disk it boots (`tools\mkdisk.py`'s kind; `base0` unless
said), the sets `tools/gates.py` puts it in, and the paths whose change calls for it.

<!-- mkref: gates -->
