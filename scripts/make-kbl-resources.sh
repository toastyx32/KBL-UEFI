#!/usr/bin/env bash
# Build the KBL resource ramdisk (cpio.lzma) from the built TWRP recovery image.
# The KBL boot image carries this next to the EDK2 firmware so that the
# bundled recovery kernel/ramdisk travel in boot.img.
#
# Usage: make-kbl-resources.sh [RECOVERY_IMG] [OUTPUT]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
RECOVERY_IMG=${1:-$ROOT/../.build/twrp-build/out/target/product/a52sxq/recovery.img}
OUT=${2:-$ROOT/out/kbl-resources.cpio.lzma}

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
) > "$WORK/resources.cpio"
xz --format=lzma -9 -c "$WORK/resources.cpio" > "$OUT"
# xz leaves the .lzma uncompressed-size field as "unknown"; EDK2's decoder
# needs the real size.
python3 - "$OUT" "$(stat -c %s "$WORK/resources.cpio")" <<'PYPATCH'
import struct, sys
path, size = sys.argv[1], int(sys.argv[2])
data = bytearray(open(path, 'rb').read())
struct.pack_into('<Q', data, 5, size)
open(path, 'wb').write(data)
PYPATCH

ls -lh "$OUT"
