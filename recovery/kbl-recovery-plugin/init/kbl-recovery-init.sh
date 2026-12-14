#!/system/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# kbl-recovery-init.sh - run early in TWRP init, before the recovery binary.
#
# Redirects the Android block-device aliases of the selected KBL slot so that
# install scripts writing to /dev/block/.../by-name/super or .../boot cannot
# touch the stock partitions. The KBL Store's OS/<slot> and DATA/<slot> images
# are attached to loop devices and bind-mounted over the underlying device
# nodes (not over the by-name symlinks).
#
# Environment:
#   KBL_STORE      KBL Store mount point              (default /mnt/kbl)
#   KBL_SLOT       slot id to activate                (required; else no-op)
#   KBL_DEV_ROOT   device tree root                   (default /dev)
#   KBL_RUN_ROOT   scratch dir for the mapping file   (default /run/kbl)
#   KBL_NO_LOOP=1  use the image files directly (host tests)
#
# The LD_PRELOAD fallback (libkblflash.so) is configured with the generated
# /run/kbl/kblflash.conf.

set -eu

KBL_STORE=${KBL_STORE:-/mnt/kbl}
KBL_SLOT=${KBL_SLOT:-}
KBL_DEV_ROOT=${KBL_DEV_ROOT:-/dev}
KBL_RUN_ROOT=${KBL_RUN_ROOT:-/run/kbl}
KBL_NO_LOOP=${KBL_NO_LOOP:-0}

log() { echo "[kbl-recovery] $*"; }

# The KBL Store lives on the raw userdata partition. Mount it read-write at
# KBL_STORE before any redirection (TWRP will later mount the slot data image
# as /data).
if [ ! -d "$KBL_STORE/OS" ] && [ -e "$KBL_DEV_ROOT/block/by-name/userdata" ]; then
  mkdir -p "$KBL_STORE"
  if mount -o rw "$KBL_DEV_ROOT/block/by-name/userdata" "$KBL_STORE" 2>/dev/null; then
    if [ -d "$KBL_STORE/OS" ] || [ -d "$KBL_STORE/DATA" ]; then
      log "mounted KBL Store from userdata"
    else
      # Not a KBL store: unmount so TWRP handles /data normally.
      umount "$KBL_STORE" 2>/dev/null
      log "userdata is not a KBL Store - left it for TWRP"
    fi
  else
    log "could not mount the KBL Store (encrypted or unformatted?)"
  fi
fi

if [ -z "$KBL_SLOT" ]; then
  log "KBL_SLOT unset - no redirection"
  exit 0
fi

SLOT_OS="$KBL_STORE/OS/$KBL_SLOT"
SLOT_DATA="$KBL_STORE/DATA/$KBL_SLOT"
if [ ! -d "$SLOT_OS" ]; then
  log "no OS/$KBL_SLOT in the store - no redirection"
  exit 0
fi

rm -rf "$KBL_RUN_ROOT"
mkdir -p "$KBL_RUN_ROOT"
CONF="$KBL_RUN_ROOT/kblflash.conf"
DIRS_FILE="$KBL_RUN_ROOT/by-name-dirs"
MOUNTED_FILE="$KBL_RUN_ROOT/mounted"
: > "$CONF"
: > "$DIRS_FILE"
: > "$MOUNTED_FILE"

add_dir() {
  [ -d "$1" ] || return 0
  _real=$(readlink -f "$1" 2>/dev/null || echo "$1")
  grep -qxF "$_real" "$DIRS_FILE" 2>/dev/null || echo "$_real" >> "$DIRS_FILE"
}

add_dir "$KBL_DEV_ROOT/block/by-name"
add_dir "$KBL_DEV_ROOT/block/bootdevice/by-name"
for _d in "$KBL_DEV_ROOT"/block/platform/*/by-name "$KBL_DEV_ROOT"/block/platform/*/*/by-name; do
  add_dir "$_d"
done

if [ ! -s "$DIRS_FILE" ]; then
  log "no by-name directories under $KBL_DEV_ROOT - no redirection"
  exit 0
fi

# Keep the original (stock) device reachable for the recovery menu, even after
# the bind mount. A device node with the same major:minor is created in
# $KBL_RUN_ROOT/stock/by-name; for non-block test files a hard link is used.
keep_stock() {
  _ks_node=$1
  _ks_part=$2
  _ks_stockdir="$KBL_RUN_ROOT/stock/by-name"
  mkdir -p "$_ks_stockdir"
  [ -e "$_ks_stockdir/$_ks_part" ] && return 0
  if [ -b "$_ks_node" ]; then
    _ks_name=$(basename "$_ks_node")
    _ks_mm=$(cat "/sys/class/block/$_ks_name/dev" 2>/dev/null || true)
    if [ -n "$_ks_mm" ]; then
      mknod "$_ks_stockdir/$_ks_part" b "${_ks_mm%%:*}" "${_ks_mm##*:}" && return 0
    fi
  fi
  ln "$_ks_node" "$_ks_stockdir/$_ks_part" 2>/dev/null || ln -s "$_ks_node" "$_ks_stockdir/$_ks_part"
}

# Attach a slot image and bind it over every alias of that partition.
# $1 = partition name, $2 = image path
map_image() {
  _part=$1
  _img=$2
  [ -f "$_img" ] || return 0

  if [ "$KBL_NO_LOOP" = "1" ]; then
    _node=$_img
  else
    _node=$(losetup -f --show "$_img") || {
      log "losetup $_img failed - skipping $_part"
      return 0
    }
  fi

  log "map $_part -> $_node"
  echo "by-name/$_part=$_node" >> "$CONF"

  while IFS= read -r _dir; do
    [ -e "$_dir/$_part" ] || continue
    _target=$(readlink -f "$_dir/$_part")
    keep_stock "$_target" "$_part"
    if grep -qxF "$_target" "$MOUNTED_FILE" 2>/dev/null; then
      continue
    fi
    if mount --bind "$_node" "$_target"; then
      echo "$_target" >> "$MOUNTED_FILE"
    else
      log "bind $_node -> $_target failed"
    fi
  done < "$DIRS_FILE"
}

for _p in super boot init_boot vendor_boot dtbo vbmeta vbmeta_system; do
  map_image "$_p" "$SLOT_OS/$_p.img"
done
for _p in userdata metadata cache; do
  map_image "$_p" "$SLOT_DATA/$_p.img"
done

export KBLFLASH_CONFIG="$CONF"
log "redirection ready: $CONF"
