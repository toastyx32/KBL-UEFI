#!/usr/bin/env bash
# Pack the complete KBL boot.img:
#   kernel  = BootShim + EDK2 firmware volume (a52sxq)
#   ramdisk = KBL resources (bundled TWRP kernel + ramdisk)
#
# Usage: pack-kbl-boot.sh [OUTPUT]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD=${BUILD:-$ROOT/../.build}
FD=${FD:-$BUILD/edk2-msm/workspace/Build/a52sxq/RELEASE_CLANG38/FV/SM7325_UEFI.fd}
SHIM=${SHIM:-$BUILD/edk2-msm/tools/BootShim/BootShim.bin}
RESOURCES=${RESOURCES:-$ROOT/out/kbl-resources.cpio.lzma}
OUT=${1:-$ROOT/out/boot-a52sxq-kbl.img}
MAX_SIZE=${MAX_SIZE:-100663296}   # 96 MiB boot partition

for f in "$FD" "$SHIM" "$RESOURCES"; do
  [[ -f "$f" ]] || { echo "missing $f" >&2; exit 1; }
done

mkdir -p "$(dirname "$OUT")"
PYTHONPATH="$ROOT/tools/kblctl" python3 -m kblctl.cli kbl pack-boot \
  --shim "$SHIM" \
  --fd "$FD" \
  --resources "$RESOURCES" \
  --max-size "$MAX_SIZE" \
  --samsung-trailer --pad-to-max \
  -o "$OUT"

echo "KBL boot image: $OUT"
ls -lh "$OUT"
