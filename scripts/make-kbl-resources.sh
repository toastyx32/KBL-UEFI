#!/usr/bin/env bash
# Build the KBL resource ramdisk (cpio.lz4) from the built TWRP recovery image.
# The KBL boot image carries this next to the EDK2 firmware so that the
# bundled recovery kernel/ramdisk travel in boot.img.
#
# Usage: make-kbl-resources.sh [RECOVERY_IMG] [OUTPUT]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RECOVERY_IMG=${1:-$ROOT/../.build/twrp-build/out/target/product/a52sxq/recovery.img}
OUT=${2:-$ROOT/out/kbl-resources.cpio.lz4}

[[ -f "$RECOVERY_IMG" ]] || { echo "missing recovery image: $RECOVERY_IMG" >&2; exit 1; }

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

unpack_bootimg --boot_img "$RECOVERY_IMG" --out "$WORK/unpacked" --format mkbootimg >/dev/null

mkdir -p "$WORK/res/recovery"
cp "$WORK/unpacked/kernel" "$WORK/res/recovery/kernel"
cp "$WORK/unpacked/ramdisk" "$WORK/res/recovery/ramdisk"
cat > "$WORK/res/MANIFEST" <<EOF
kbl-resources v0
recovery/kernel
recovery/ramdisk
source: $(basename "$RECOVERY_IMG")
EOF

mkdir -p "$(dirname "$OUT")"
(
  cd "$WORK/res"
  find . -type f | sort | cpio -o -H newc --quiet
) | lz4 -l -9 > "$OUT"

ls -lh "$OUT"
