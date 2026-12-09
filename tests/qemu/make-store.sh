#!/usr/bin/env bash
# Build a demo KBL Store for QEMU tests.
# Usage: make-store.sh STORE_DIR
# Creates OS/demo-a (v3 boot + vendor_boot), DATA/demo-a, OS/demo-b (v4 boot).
set -euo pipefail

STORE=${1:?usage: make-store.sh STORE_DIR}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$STORE/OS/demo-a" "$STORE/DATA/demo-a" "$STORE/OS/demo-b" "$STORE/DATA/demo-b" "$STORE/OS/stock" "$STORE/DATA/stock" "$STORE/OS/nodata" "$STORE/KBL"
: > "$STORE/DATA/demo-a/data.img"
: > "$STORE/DATA/demo-b/data.img"
: > "$STORE/DATA/stock/data.img"
printf 'demo-a\n' > "$STORE/KBL/default"

python3 - "$WORK" <<'PY'
import pathlib, struct, sys
w = pathlib.Path(sys.argv[1])
kernel = bytearray((i * 7 + 3) & 0xFF for i in range(8192))
# Minimal arm64 Linux Image header so KBL's handoff validation is exercised:
# text_offset, image_size, flags at 8/16/24 and the "ARM\x64" magic at 0x38.
struct.pack_into("<QQQ", kernel, 8, 0x80000, len(kernel), 0)
struct.pack_into("<I", kernel, 0x38, 0x644D5241)
(w / "kernel.bin").write_bytes(kernel)
(w / "ramdisk.bin").write_bytes(bytes((i * 13 + 1) & 0xFF for i in range(4096)))
# Placeholder DTB: enough for mkbootimg to pack; KBL only records its size here.
(w / "dtb.bin").write_bytes(b"\xd0\x0d\xfe\xed" + bytes(2044))
PY

mkbootimg --header_version 3 \
  --kernel "$WORK/kernel.bin" --ramdisk "$WORK/ramdisk.bin" \
  --cmdline "kbl.test=1 console=ttyAMA0" \
  -o "$STORE/OS/demo-a/boot.img"

mkbootimg --header_version 3 --vendor_boot "$STORE/OS/demo-a/vendor_boot.img" \
  --vendor_ramdisk "$WORK/ramdisk.bin" --dtb "$WORK/dtb.bin" \
  --vendor_cmdline "kbl.vendor=1" --board kbl-qemu

mkbootimg --header_version 4 \
  --kernel "$WORK/kernel.bin" --ramdisk "$WORK/ramdisk.bin" \
  --cmdline "kbl.test=v4" \
  -o "$STORE/OS/demo-b/boot.img"

# A slot without a data image: must be flagged as not bootable.
mkbootimg --header_version 3 \
  --kernel "$WORK/kernel.bin" --ramdisk "$WORK/ramdisk.bin" \
  --cmdline "kbl.test=nodata" \
  -o "$STORE/OS/nodata/boot.img"

# A "stock Android" slot: normal super partition, boot.img backed up.
mkbootimg --header_version 3 \
  --kernel "$WORK/kernel.bin" --ramdisk "$WORK/ramdisk.bin" \
  --cmdline "kbl.super=stock console=ttyAMA0" \
  -o "$STORE/OS/stock/boot.img"
