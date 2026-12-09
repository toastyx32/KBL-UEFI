#!/usr/bin/env bash
# Integrate the KBL recovery plugin into a TWRP build tree.
#
# Usage: integrate.sh TWRP_ROOT DEVICE_DIR
#   TWRP_ROOT   root of the synced TWRP workspace (contains bootable/recovery)
#   DEVICE_DIR  device tree, e.g. device/samsung/a52sxq
#
# Idempotent: safe to run again after a repo sync.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
TWRP_ROOT=${1:?usage: integrate.sh TWRP_ROOT DEVICE_DIR}
DEVICE_DIR=${2:?usage: integrate.sh TWRP_ROOT DEVICE_DIR}
RECOVERY_SRC="$TWRP_ROOT/bootable/recovery"

[[ -d "$RECOVERY_SRC/gui/theme" ]] || { echo "$RECOVERY_SRC does not look like android_bootable_recovery" >&2; exit 1; }
[[ -d "$DEVICE_DIR" ]] || { echo "missing device tree $DEVICE_DIR" >&2; exit 1; }

echo "== dark-gray theme =="
if git -C "$RECOVERY_SRC" apply --check "$HERE/theme/twrp-dark-gray.patch" 2>/dev/null; then
  git -C "$RECOVERY_SRC" apply "$HERE/theme/twrp-dark-gray.patch"
  echo "applied"
else
  echo "already applied or does not apply - skipping"
fi

echo "== libkblflash =="
mkdir -p "$DEVICE_DIR/kbl"
cp "$HERE/kblflash/kblflash.c" "$DEVICE_DIR/kbl/kblflash.c"
cat > "$DEVICE_DIR/kbl/Android.bp" <<'EOF'
// SPDX-License-Identifier: GPL-2.0-or-later
cc_library_shared {
    name: "libkblflash",
    srcs: ["kblflash.c"],
    shared_libs: ["libdl"],
    cflags: ["-Wall", "-Wextra"],
}
EOF

echo "== recovery ramdisk hook =="
mkdir -p "$DEVICE_DIR/recovery/root/system/bin"
cp "$HERE/init/kbl-recovery-init.sh" "$DEVICE_DIR/recovery/root/system/bin/kbl-recovery-init.sh"
cp "$HERE/init/kbl-menu.sh" "$DEVICE_DIR/recovery/root/system/bin/kbl-menu"
chmod +x "$DEVICE_DIR/recovery/root/system/bin/kbl-recovery-init.sh"
chmod +x "$DEVICE_DIR/recovery/root/system/bin/kbl-menu"

echo "== TWRP KBL menu hook =="
if git -C "$RECOVERY_SRC" apply --check "$HERE/init/twrp-kbl-menu.patch" 2>/dev/null; then
  git -C "$RECOVERY_SRC" apply "$HERE/init/twrp-kbl-menu.patch"
  echo "applied"
else
  echo "already applied or does not apply - skipping"
fi

RC="$DEVICE_DIR/recovery/root/init.recovery.qcom.rc"
if ! grep -q 'kbl-recovery-init' "$RC" 2>/dev/null; then
  cat >> "$RC" <<'EOF'

# KBL: redirect stock block devices to the selected KBL slot before recovery.
on early-init
    exec - root -- /system/bin/kbl-recovery-init.sh
    setenv LD_PRELOAD /system/lib64/libkblflash.so
    setenv KBLFLASH_CONFIG /run/kbl/kblflash.conf
EOF
  echo "hook appended to $RC"
else
  echo "hook already present in $RC"
fi

if ! grep -q 'TARGET_RECOVERY_DEVICE_MODULES += libkblflash' "$DEVICE_DIR/device.mk" 2>/dev/null; then
  cat >> "$DEVICE_DIR/device.mk" <<'EOF'

# KBL recovery helpers
PRODUCT_PACKAGES += libkblflash
TARGET_RECOVERY_DEVICE_MODULES += libkblflash
RECOVERY_LIBRARY_SOURCE_FILES += $(TARGET_OUT_SHARED_LIBRARIES)/libkblflash.so
EOF
  echo "libkblflash added to PRODUCT_PACKAGES and the recovery ramdisk"
fi

echo "done"
