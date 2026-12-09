#!/usr/bin/env bash
# Host test for kbl-menu's stock import path (no device needed).
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/store/OS/demo-a" "$WORK/store/DATA/demo-a" "$WORK/stock" "$WORK/img"
head -c 4096 /dev/zero > "$WORK/img/kernel"
head -c 1024 /dev/zero > "$WORK/img/ramdisk"
mkbootimg --header_version 3 --kernel "$WORK/img/kernel" --ramdisk "$WORK/img/ramdisk" \
  --cmdline "console=ttyAMA0" -o "$WORK/store/OS/demo-a/boot.img"
cp "$WORK/store/OS/demo-a/boot.img" "$WORK/stock/boot"

# menu: import stock (0), then quit (q)
printf '0\nq\n' | KBL_STORE="$WORK/store" KBL_STOCK_BYNAME="$WORK/stock" KBL_DATA_SIZE=16M sh "$HERE/kbl-menu.sh" > "$WORK/menu.log" 2>&1 || true

cat "$WORK/menu.log" | tail -12

[ -f "$WORK/store/OS/stock/boot.img" ] || { echo "FAIL: stock boot.img not imported" >&2; exit 1; }
[ -s "$WORK/store/DATA/stock/data.img" ] || { echo "FAIL: stock data.img not created" >&2; exit 1; }
if command -v dumpe2fs >/dev/null; then
  dumpe2fs -h "$WORK/store/DATA/stock/data.img" 2>/dev/null | grep -q 'Filesystem volume name' || { echo "FAIL: data.img is not ext4" >&2; exit 1; }
fi
cmdline=$(dd if="$WORK/store/OS/stock/boot.img" bs=1 skip=44 count=1536 2>/dev/null | tr -d '\000')
echo "imported cmdline: $cmdline"
case "$cmdline" in
  *kbl.super=stock*) ;;
  *) echo "FAIL: cmdline not tagged" >&2; exit 1 ;;
esac
# The stock source must not be modified.
src_cmdline=$(dd if="$WORK/stock/boot" bs=1 skip=44 count=1536 2>/dev/null | tr -d '\000')
[ "$src_cmdline" = "console=ttyAMA0" ] || { echo "FAIL: stock source modified" >&2; exit 1; }
echo "kbl-menu stock import: OK"
