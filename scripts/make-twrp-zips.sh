#!/usr/bin/env bash
# Build TWRP-flashable zips for the a52sxq recovery/boot artifacts.
#
# Output (out/twrp-zips/):
#   twrp-recovery-installer-a52sxq.zip   flash our TWRP to the recovery partition
#   stock-recovery-restore-a52sxq.zip    restore the stock recovery
#   stock-boot-restore-a52sxq.zip        restore the stock boot image
#
# The KBL boot installer is generated separately:
#   kblctl kbl installer --boot-img out/boot-a52sxq-kbl.img -o out/twrp-zips/kbl-boot-installer-a52sxq.zip
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
OUT=${OUT:-$ROOT/out/twrp-zips}
ODIN=$ROOT/out/odin

mkdir -p "$OUT"

make_zip() {
  local name=$1 image=$2 partition=$3 label=$4
  local work
  work=$(mktemp -d)
  trap 'rm -rf "$work"' RETURN

  cp "$image" "$work/$(basename "$image")"

  cat > "$work/update-binary" <<EOF
#!/sbin/sh
# $label
OUTFD=\$2
ZIPFILE=\$3
ui_print() { echo "ui_print \$1" >&\$OUTFD; }

STOCK=\${KBL_STOCK_BYNAME:-/run/kbl/stock/by-name}
TARGET="$partition"
if [ -e "\$STOCK/$partition" ]; then
  TARGET="\$STOCK/$partition"
elif [ ! -e "/dev/block/by-name/$partition" ]; then
  TARGET="/dev/block/bootdevice/by-name/$partition"
fi
[ -e "\$TARGET" ] || { ui_print "target $partition not found"; exit 1; }

TMP=\$(mktemp -d)
unzip -o "\$ZIPFILE" "$(basename "$image")" -d "\$TMP" >/dev/null || { ui_print "image missing from zip"; exit 1; }
ui_print "$label"
ui_print "target: \$TARGET"
dd if="\$TMP/$(basename "$image")" of="\$TARGET" bs=1M conv=fsync || exit 1
sync
ui_print "done"
EOF
  chmod +x "$work/update-binary"
  printf '# %s\n# The shell update-binary does the work.\n' "$label" > "$work/updater-script"

  ( cd "$work" && zip -q -X -r "$OUT/$name.zip" update-binary updater-script "$(basename "$image")" )
  rm -rf "$work"
  echo "wrote $OUT/$name.zip"
}

make_zip twrp-recovery-installer-a52sxq  "$ODIN/twrp/recovery.img"  recovery "KBL TWRP recovery installer"
make_zip stock-recovery-restore-a52sxq   "$ODIN/stock/recovery.img" recovery "Stock recovery restore"
make_zip stock-boot-restore-a52sxq       "$ODIN/boot-stock/boot.img" boot "Stock boot image restore"
