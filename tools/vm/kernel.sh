#!/bin/sh
# kernel.sh - build a Gem-X kernel in the build VM (D1, X0); run by tools/kernel.py
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   sh tools/vm/kernel.sh MACHINE CMDLINE
#
# The pinned source (/work/dl/linux-*.tar.xz, put there by kernel.py) unpacked once into
# /work/src, patches/linux/*.patch applied to a fresh copy whenever they change; the config is
# allnoconfig + kernel/gemx.config + kernel/MACHINE.config + the built-in command line; every
# symbol the fragments set must keep its value; built with LLVM=1 into /work/out/kernel/MACHINE.
set -eu
MACHINE=$1
CMDLINE=$2
REPO=/work/gemx
TARBALL=$(ls /work/dl/linux-*.tar.xz | head -1)
VER=$(basename "$TARBALL" .tar.xz)
SRC=/work/src/$VER
OUT=/work/out/kernel/$MACHINE
JOBS=$(nproc)
# Chimera's make, sed, find and tar are BSD tools; Kbuild wants the GNU ones under those names
# (as chimera-buildkernel does; they come with base-kernel-devel)
mkdir -p /work/out/bin
for t in make sed find tar; do ln -sf "$(command -v g$t)" /work/out/bin/$t; done
export PATH=/work/out/bin:$PATH

# the source, with our patches (a stamp of the patches' checksums decides when to redo it)
STAMP=$(cat "$REPO"/patches/linux/*.patch 2>/dev/null | sha256sum | cut -c1-16)
if [ ! -f "$SRC/.gemx-$STAMP" ]; then
    echo "kernel: unpacking $VER"
    rm -rf "$SRC" && mkdir -p /work/src
    tar -xf "$TARBALL" -C /work/src
    for p in "$REPO"/patches/linux/*.patch; do
        [ -e "$p" ] || continue
        echo "kernel: patch $(basename "$p")"
        patch -d "$SRC" -p1 -s < "$p"
    done
    touch "$SRC/.gemx-$STAMP"
fi

# the configuration
mkdir -p "$OUT"
printf 'CONFIG_CMDLINE="%s"\n' "$CMDLINE" > "$OUT/cmdline.config"
FRAGS="$REPO/kernel/gemx.config $REPO/kernel/$MACHINE.config $OUT/cmdline.config"
cd "$SRC"
export LLVM=1
scripts/kconfig/merge_config.sh -n -O "$OUT" $FRAGS > "$OUT/merge.log" 2>&1 || {
    tail -20 "$OUT/merge.log"; exit 1; }

# every symbol a fragment sets must have kept its value
bad=0
for f in $FRAGS; do
    grep -E '^CONFIG_[A-Za-z0-9_]+=' "$f" | while IFS= read -r line; do
        sym=${line%%=*}
        val=${line#*=}
        if [ "$val" = n ]; then
            if grep -q "^$sym=[ym]" "$OUT/.config"; then echo "kernel: $sym should be off but is $(grep "^$sym=" "$OUT/.config")"; echo x; fi
        elif ! grep -qxF "$line" "$OUT/.config"; then
            now=$(grep "^$sym=" "$OUT/.config" || echo "(not set)")
            echo "kernel: $line wanted, got $now"; echo x
        fi
    done
done > "$OUT/check.log"
if grep -qx x "$OUT/check.log"; then
    grep -v '^x$' "$OUT/check.log"
    echo "kernel: configuration check FAILED"
    exit 1
fi
echo "kernel: configuration checked ($(grep -c '=y' "$OUT/.config") built in, $(grep -c '=m' "$OUT/.config") modules)"

# the build
start=$(date +%s)
make -s O="$OUT" -j"$JOBS" bzImage modules
echo "kernel: built in $(( $(date +%s) - start )) s"
ls -l "$OUT/arch/x86/boot/bzImage"
