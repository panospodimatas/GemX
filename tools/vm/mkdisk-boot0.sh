#!/bin/sh
# mkdisk-boot0.sh - X0's test disk, made in the build VM; run by tools/mkdisk.py boot0
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   sh tools/vm/mkdisk-boot0.sh KERNEL OUTPUT
#
# GPT with two partitions, the layout's first two (X1 adds the rest):
#   EFI      FAT, \EFI\BOOT\BOOTX64.EFI = the kernel (its EFI stub, command line built in)
#   Gem-X-A  EROFS (lz4hc), read-only: /sbin/init = tests/boot/boot0init.c, static with musl
set -eu
KERNEL=$1
OUTPUT=$2
REPO=/work/gemx
W=/work/out/disk/boot0
rm -rf "$W" && mkdir -p "$W/root/sbin" "$W/root/proc" "$W/root/sys" "$W/root/tmp" "$W/root/dev"

# process 1: static, PIE, the hardening flags every Gem-X program gets (Chimera's clang
# already defines _FORTIFY_SOURCE=3 with fortify-headers)
clang -static-pie -O2 -Wall -Werror -fstack-protector-strong -fstack-clash-protection \
    -ftrivial-auto-var-init=zero -Wl,-z,relro,-z,now \
    -o "$W/root/sbin/init" "$REPO/tests/boot/boot0init.c" -lpthread
file "$W/root/sbin/init" 2>/dev/null || true

# the slot
mkfs.erofs -zlz4hc -T0 --all-root --quiet "$W/root.erofs" "$W/root"

# the ESP
ESP_MB=64
mkfs.vfat -n EFI -C "$W/esp.img" $((ESP_MB * 1024)) >/dev/null
mmd -i "$W/esp.img" ::EFI ::EFI/BOOT
mcopy -i "$W/esp.img" "$KERNEL" ::EFI/BOOT/BOOTX64.EFI

# the disk: 1 MiB alignment, the slot's partition 64 MiB (room for X1's verity tree)
ROOT_MB=64
TOTAL_MB=$((1 + ESP_MB + ROOT_MB + 1))
rm -f "$W/disk.img"
truncate -s ${TOTAL_MB}M "$W/disk.img"
sfdisk -q "$W/disk.img" <<EOF
label: gpt
start=1MiB, size=${ESP_MB}MiB, type=U, name="EFI"
size=${ROOT_MB}MiB, type=L, name="Gem-X-A"
EOF
dd if="$W/esp.img" of="$W/disk.img" bs=1M seek=1 conv=notrunc status=none
dd if="$W/root.erofs" of="$W/disk.img" bs=1M seek=$((1 + ESP_MB)) conv=notrunc status=none
mkdir -p "$(dirname "$OUTPUT")"
mv "$W/disk.img" "$OUTPUT"
sfdisk -l "$OUTPUT" | tail -3
ls -l "$OUTPUT" "$W/root.erofs" "$W/root/sbin/init"
