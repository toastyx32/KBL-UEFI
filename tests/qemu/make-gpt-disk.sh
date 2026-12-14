#!/usr/bin/env bash
# Build a GPT disk image that mimics the a52sxq partition layout and put a
# populated KBL Store (ext4, LABEL=KBLSTORE) on its userdata partition.
#
# Real sizes are used for the Android partitions we care about (boot,
# recovery, vendor_boot, dtbo, vbmeta); super and userdata are scaled down so
# the test disk stays small (every KBL value is read from the image at runtime,
# nothing is hardcoded).
#
# Usage: make-gpt-disk.sh DISK_IMG STORE_DIR [SCALE]
#   SCALE=1 default (about 6 GiB), SCALE=4 for a ~20 GiB disk.
set -euo pipefail

DISK=${1:?usage: make-gpt-disk.sh DISK_IMG STORE_DIR [SCALE]}
STORE=${2:?usage: make-gpt-disk.sh DISK_IMG STORE_DIR [SCALE]}
SCALE=${3:-1}
FSTYPE=${FSTYPE:-ext4}

WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

# name:size_MiB, in GPT order. Android partitions keep their real sizes.
SUPER_MIB=$((1024 * SCALE))
USERDATA_MIB=$((3072 * SCALE))
PARTS=(
  "xbl:4" "abl:2" "hyp:8" "tz:16" "devcfg:1" "ddr:1"
  "boot:96" "recovery:78" "vendor_boot:96" "dtbo:24" "vbmeta:1" "vbmeta_system:1"
  "super:$SUPER_MIB" "metadata:16" "userdata:$USERDATA_MIB"
)

rm -f "$DISK"
TOTAL=8
for spec in "${PARTS[@]}"; do
  TOTAL=$((TOTAL + ${spec##*:}))
done
TOTAL=$((TOTAL + 8))   # tail room + backup GPT
truncate -s "${TOTAL}M" "$DISK"
parted -s "$DISK" mklabel gpt

START=1
INDEX=0
for spec in "${PARTS[@]}"; do
  NAME=${spec%%:*}
  SIZE=${spec##*:}
  END=$((START + SIZE))
  parted -s "$DISK" unit MiB mkpart primary "$START" "$END" >/dev/null
  INDEX=$((INDEX + 1))
  parted -s "$DISK" name "$INDEX" "$NAME"
  if [ "$NAME" = "userdata" ]; then
    USERDATA_START=$START
    USERDATA_SIZE=$SIZE
  fi
  START=$END
done

# Populate the store directory with a realistic slot layout.
mkdir -p "$STORE/OS/demo-a" "$STORE/DATA/demo-a" "$STORE/OS/stock" "$STORE/DATA/stock" \
         "$STORE/OS/nodata" "$STORE/KBL"
: > "$STORE/DATA/demo-a/data.img"
: > "$STORE/DATA/stock/data.img"
printf 'demo-a\n' > "$STORE/KBL/default"

head -c 8192 /dev/zero > "$WORK/kernel"
python3 - "$WORK/kernel" <<'PY'
import struct, sys
with open(sys.argv[1], "r+b") as f:
    data = bytearray(f.read())
    struct.pack_into("<QQQ", data, 8, 0x80000, len(data), 0)
    struct.pack_into("<I", data, 0x38, 0x644D5241)
    f.seek(0)
    f.write(data)
PY
head -c 4096 /dev/zero > "$WORK/ramdisk"
mkbootimg --header_version 3 --kernel "$WORK/kernel" --ramdisk "$WORK/ramdisk" \
  --cmdline "kbl.test=a" -o "$STORE/OS/demo-a/boot.img"
mkbootimg --header_version 3 --kernel "$WORK/kernel" --ramdisk "$WORK/ramdisk" \
  --cmdline "kbl.test=nodata" -o "$STORE/OS/nodata/boot.img"
mkbootimg --header_version 3 --kernel "$WORK/kernel" --ramdisk "$WORK/ramdisk" \
  --cmdline "kbl.super=stock" -o "$STORE/OS/stock/boot.img"

OFFSET=$((USERDATA_START * 1024 * 1024))
BYTES=$((USERDATA_SIZE * 1024 * 1024))
if [ "$FSTYPE" = "f2fs" ]; then
  command -v mkfs.f2fs >/dev/null || { echo "mkfs.f2fs missing (f2fs-tools)" >&2; exit 1; }
  command -v sload.f2fs >/dev/null || { echo "sload.f2fs missing (f2fs-tools)" >&2; exit 1; }
  truncate -s "$BYTES" "$WORK/userdata.img"
  mkfs.f2fs -l KBLSTORE -f "$WORK/userdata.img" >/dev/null
  sload.f2fs -f "$STORE" "$WORK/userdata.img" >/dev/null
  dd if="$WORK/userdata.img" of="$DISK" bs=1M seek="$USERDATA_START" \
     conv=notrunc conv=sparse status=none
else
  mke2fs -t ext4 -b 4096 -L KBLSTORE -q -F -d "$STORE" -E offset="$OFFSET" "$DISK" $((BYTES / 4096))
fi

echo "GPT disk: $DISK ($(du -h --apparent-size "$DISK" | cut -f1), userdata at ${USERDATA_START} MiB, ${USERDATA_SIZE} MiB, $FSTYPE)"
parted -s "$DISK" unit MiB print | sed -n '/Number/,$p'
