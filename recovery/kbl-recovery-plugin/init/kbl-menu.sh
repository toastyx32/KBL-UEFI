#!/system/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# kbl-menu - interactive KBL menu for the TWRP terminal.
#
# Manages the KBL Store on the userdata partition: set up the filesystem,
# create/delete OS slots, create/resize data images, import stock Android.
#
# Run from the TWRP terminal ("KBL Menu" button). Stock partition devices are
# available at $STOCK_BYNAME, even after redirection.

set -u

STORE=${KBL_STORE:-/mnt/kbl}
STOCK_BYNAME=${KBL_STOCK_BYNAME:-/run/kbl/stock/by-name}
SLOTLIST=/tmp/kbl-menu-slots
DATA_SIZE=${KBL_DATA_SIZE:-8G}
KBL_TMP=${KBL_TMP:-/sdcard/KBL_tmp}

say() { printf '%s\n' "$*"; }
ask() { printf '%s' "$*"; read -r _answer; }

raw_userdata() {
  if [ -e "$STOCK_BYNAME/userdata" ]; then
    echo "$STOCK_BYNAME/userdata"
  elif [ -e /dev/block/by-name/userdata ]; then
    echo /dev/block/by-name/userdata
  elif [ -e /dev/block/bootdevice/by-name/userdata ]; then
    echo /dev/block/bootdevice/by-name/userdata
  else
    return 1
  fi
}

hdr_version() { od -An -tu4 -j40 -N4 "$1" 2>/dev/null | tr -d ' '; }
cmdline_of() { dd if="$1" bs=1 skip=44 count=1536 2>/dev/null | tr -d '\000'; }

is_stock() {
  case "$(cmdline_of "$1")" in
    *kbl.super=stock*) return 0 ;;
  esac
  return 1
}

tag_stock() {
  _img=$1
  _v=$(hdr_version "$_img")
  case "$_v" in
    3|4) ;;
    *) say "unsupported boot header v$_v"; return 1 ;;
  esac
  if is_stock "$_img"; then
    say "already tagged as stock super"
    return 0
  fi
  _cmd=$(cmdline_of "$_img")
  dd if=/dev/zero of="$_img" bs=1 seek=44 count=1536 conv=notrunc 2>/dev/null
  printf '%s kbl.super=stock' "$_cmd" | dd of="$_img" bs=1 seek=44 conv=notrunc 2>/dev/null
  say "tagged: $_cmd kbl.super=stock"
}

store_mounted() { [ -d "$STORE/OS" ]; }

setup_store() {
  _dev=$(raw_userdata) || { say "userdata partition not found"; return 1; }
  mkdir -p "$STORE"
  umount "$STORE" 2>/dev/null

  _stash=""
  if [ -f "$KBL_TMP/boot.img" ]; then
    _stash=/tmp/kbl-stock-boot.img
    cp "$KBL_TMP/boot.img" "$_stash" && say "saved the boot backup to $_stash (survives the wipe)"
  fi

  if mount -o rw "$_dev" "$STORE" 2>/dev/null; then
    # Keep the existing filesystem (f2fs on a52sxq): no risky reformat.
    say "mounted the existing filesystem on $_dev (no format)"
    say "KBL needs userdata for OS/ and DATA/; Android's old content is removed."
    ask "Wipe the filesystem contents? Type WIPE: "
    if [ "$_answer" = "WIPE" ]; then
      rm -rf "$STORE"/* "$STORE"/.[!.]* "$STORE"/..?* 2>/dev/null
      say "contents wiped"
    else
      say "kept existing contents; creating OS/ DATA/ KBL/ alongside"
    fi
  else
    say "no mountable filesystem on $_dev"
    ask "Format it? [e]xt4 / [f]2fs / [n]o: "
    case "$_answer" in
      e|E) mke2fs -t ext4 -L KBLSTORE -F "$_dev" || { say "mkfs failed"; return 1; } ;;
      f|F) mkfs.f2fs -l KBLSTORE -f "$_dev" || { say "mkfs failed"; return 1; } ;;
      *) say "cancelled"; return 0 ;;
    esac
    mount -o rw "$_dev" "$STORE" || { say "mount failed"; return 1; }
  fi

  mkdir -p "$STORE/OS" "$STORE/DATA" "$STORE/KBL"
  say "KBL Store ready on $_dev"

  if [ -n "$_stash" ]; then
    import_boot_from_tmp "$_stash"
  fi
}

list_slots() {
  _i=0
  : > "$SLOTLIST"
  say "  Slots in $STORE:"
  for _d in "$STORE"/OS/*/; do
    [ -d "$_d" ] || continue
    _name=$(basename "$_d")
    _i=$((_i + 1))
    echo "$_name" >> "$SLOTLIST"
    if [ -f "$_d/boot.img" ]; then
      _boot="v$(hdr_version "$_d/boot.img")"
      is_stock "$_d/boot.img" && _boot="$_boot/STOCK-SUPER"
    else
      _boot="missing"
    fi
    if [ -f "$STORE/DATA/$_name/data.img" ]; then
      _data=$(du -h "$STORE/DATA/$_name/data.img" 2>/dev/null | cut -f1)
    else
      _data="none"
    fi
    printf '   %2d) %-24s boot:%-16s data:%s\n' "$_i" "$_name" "$_boot" "$_data"
  done
  SLOT_COUNT=$_i
}

slot_name() { sed -n "${1}p" "$SLOTLIST" 2>/dev/null; }

valid_slot_name() {
  case "$1" in
    ''|*/*|.*) return 1 ;;
  esac
  case "$1" in
    *[!a-zA-Z0-9._-]*) return 1 ;;
  esac
  return 0
}

create_data_image() {
  _name=$1
  _size=${2:-$DATA_SIZE}
  _img="$STORE/DATA/$_name/data.img"
  if [ -f "$_img" ]; then
    say "data image already exists ($(du -h "$_img" | cut -f1))"
    return 0
  fi
  mkdir -p "$STORE/DATA/$_name"
  say "creating $_name data image ($_size)..."
  truncate -s "$_size" "$_img" 2>/dev/null || \
    dd if=/dev/zero of="$_img" bs=1 count=0 seek="$_size" 2>/dev/null
  mke2fs -t ext4 -F -q "$_img" >/dev/null 2>&1 || say "warning: mke2fs failed"
  say "created $_img"
}

# Import the boot image saved by the KBL installer (/sdcard/KBL_tmp) into
# the stock OS slot. $1 overrides the source (used after a wipe).
import_boot_from_tmp() {
  _src=${1:-$KBL_TMP/boot.img}
  if [ ! -f "$_src" ]; then
    say "no boot image at $_src"
    return 1
  fi
  mkdir -p "$STORE/OS/stock"
  if [ -f "$STORE/OS/stock/boot.img" ]; then
    say "stock slot already has a boot image - keeping it"
    return 0
  fi
  say "importing stock boot from $_src"
  cp "$_src" "$STORE/OS/stock/boot.img" || return 1
  tag_stock "$STORE/OS/stock/boot.img" || return 1
  create_data_image stock
  say "stock Android slot ready (real super partition)"
}

resize_data_image() {
  _name=$1
  _img="$STORE/DATA/$_name/data.img"
  [ -f "$_img" ] || { say "no data image"; return 1; }
  say "current size: $(du -h "$_img" | cut -f1)"
  ask "New size (e.g. 16G, must be larger): "
  [ -n "$_answer" ] || return 0
  truncate -s "$_answer" "$_img" || return 1
  e2fsck -f -y "$_img" >/dev/null 2>&1
  resize2fs "$_img" || { say "resize2fs failed"; return 1; }
  say "resized to $(du -h "$_img" | cut -f1)"
}

create_slot() {
  ask "Slot name (a-z, 0-9, . _ -): "
  valid_slot_name "$_answer" || { say "invalid name"; return 0; }
  _name=$_answer
  [ -d "$STORE/OS/$_name" ] && { say "slot exists"; return 0; }
  mkdir -p "$STORE/OS/$_name"
  ask "Data image size [${DATA_SIZE}]: "
  create_data_image "$_name" "${_answer:-$DATA_SIZE}"
  say "slot $_name created (add boot.img/super.img via flashing)"
}

delete_slot() {
  _name=$1
  say "This deletes OS/$_name and DATA/$_name."
  ask "Type DELETE to continue: "
  [ "$_answer" = "DELETE" ] || { say "cancelled"; return 0; }
  mkdir -p "$STORE/KBL/trash"
  mv "$STORE/OS/$_name" "$STORE/KBL/trash/OS-$_name-$(date +%s)" 2>/dev/null
  mv "$STORE/DATA/$_name" "$STORE/KBL/trash/DATA-$_name-$(date +%s)" 2>/dev/null
  say "slot $_name deleted (moved to KBL/trash)"
}

space_report() {
  say "Store: $STORE"
  df -h "$STORE" 2>/dev/null
  say ""
  du -sh "$STORE/OS" "$STORE/DATA" 2>/dev/null
}

import_stock() {
  if [ ! -e "$STOCK_BYNAME/boot" ]; then
    say "stock boot device not available at $STOCK_BYNAME/boot"
    return 1
  fi
  mkdir -p "$STORE/OS/stock"
  say "copying stock boot.img (this can take a while)..."
  dd if="$STOCK_BYNAME/boot" of="$STORE/OS/stock/boot.img" bs=1M 2>/dev/null || return 1
  tag_stock "$STORE/OS/stock/boot.img" || return 1
  create_data_image stock
  say "stock Android slot ready: boots the stock kernel/ramdisk with the real super partition"
}

slot_actions() {
  _name=$1
  while :; do
    say ""
    say "Slot: $_name"
    say "  1) Set as default"
    say "  2) Activate for the next recovery boot (flashing target)"
    say "  3) Wipe this slot's data image"
    say "  4) Show boot.img cmdline"
    say "  5) Tag boot.img as stock-super"
    say "  6) Create data image (Android needs /data)"
    say "  7) Resize data image"
    say "  8) Delete slot"
    say "  0) Back"
    ask "Choice: "
    case "$_answer" in
      1)
        mkdir -p "$STORE/KBL"
        printf '%s\n' "$_name" > "$STORE/KBL/default"
        say "default slot = $_name"
        ;;
      2)
        mkdir -p "$STORE/KBL"
        printf '%s\n' "$_name" > "$STORE/KBL/active"
        say "active slot = $_name (reboot recovery to apply the redirection)"
        ;;
      3)
        ask "Really wipe $STORE/DATA/$_name/data.img? [y/N] "
        case "$_answer" in
          y|Y)
            rm -f "$STORE/DATA/$_name/data.img" "$STORE/DATA/$_name/metadata.img"
            say "data image removed"
            ;;
          *) say "cancelled" ;;
        esac
        ;;
      4)
        if [ -f "$STORE/OS/$_name/boot.img" ]; then
          say "cmdline: $(cmdline_of "$STORE/OS/$_name/boot.img")"
        else
          say "no boot.img"
        fi
        ;;
      5)
        [ -f "$STORE/OS/$_name/boot.img" ] && tag_stock "$STORE/OS/$_name/boot.img"
        ;;
      6) create_data_image "$_name" ;;
      7) resize_data_image "$_name" ;;
      8) delete_slot "$_name"; return 0 ;;
      0|"") return 0 ;;
      *) say "unknown choice" ;;
    esac
  done
}

main() {
  if ! store_mounted; then
    say "KBL Store not mounted at $STORE"
    say "  1) Set up the KBL Store (ERASES userdata)"
    say "  q) Exit"
    ask "Choice: "
    case "$_answer" in
      1) setup_store ;;
      *) return 0 ;;
    esac
    store_mounted || return 0
  fi
  mkdir -p "$STORE/KBL"

  while :; do
    say ""
    say "=============================="
    say " KBL Recovery - Slot Menu"
    say "=============================="
    list_slots
    say ""
    say "   n) New slot"
    say "   0) Import stock Android"
    say "   s) Space report"
    say "   t) Import stock boot from $KBL_TMP"
    say "   q) Exit"
    ask "Select slot: "
    case "$_answer" in
      q|Q|"") return 0 ;;
      n|N) create_slot ;;
      0) import_stock ;;
      s|S) space_report ;;
      t|T) import_boot_from_tmp ;;
      *)
        _name=$(slot_name "$_answer")
        if [ -n "$_name" ]; then
          slot_actions "$_name"
        else
          say "invalid selection"
        fi
        ;;
    esac
  done
}

main "$@"
