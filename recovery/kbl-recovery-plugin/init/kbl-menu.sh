#!/system/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
#
# kbl-menu - interactive KBL slot menu for the TWRP terminal.
#
# Run from the TWRP terminal ("KBL Menu" button). The KBL Store must be mounted
# at $KBL_STORE (kbl-recovery-init.sh does this). Stock partition devices are
# available at $STOCK_BYNAME, even after redirection.

set -u

STORE=${KBL_STORE:-/mnt/kbl}
STOCK_BYNAME=${KBL_STOCK_BYNAME:-/run/kbl/stock/by-name}
SLOTLIST=/tmp/kbl-menu-slots
DATA_SIZE=${KBL_DATA_SIZE:-8G}

say() { printf '%s\n' "$*"; }
ask() { printf '%s' "$*"; read -r _answer; }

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

# Android needs /data, so every slot gets a data image.
create_data_image() {
  _name=$1
  _img="$STORE/DATA/$_name/data.img"
  if [ -f "$_img" ]; then
    say "data image already exists"
    return 0
  fi
  mkdir -p "$STORE/DATA/$_name"
  say "creating $_name data image ($DATA_SIZE)..."
  truncate -s "$DATA_SIZE" "$_img" 2>/dev/null || \
    dd if=/dev/zero of="$_img" bs=1 count=0 seek="$DATA_SIZE" 2>/dev/null
  mke2fs -t ext4 -F -q "$_img" >/dev/null 2>&1 || say "warning: mke2fs failed"
  say "created $_img"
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
      6)
        create_data_image "$_name"
        ;;
      0|"") return 0 ;;
      *) say "unknown choice" ;;
    esac
  done
}

main() {
  if [ ! -d "$STORE/OS" ]; then
    say "KBL Store not found at $STORE (mount userdata first)"
    return 1
  fi

  while :; do
    say ""
    say "=============================="
    say " KBL Recovery - Slot Menu"
    say "=============================="
    list_slots
    say ""
    say "   0) Import stock Android"
    say "   q) Exit"
    ask "Select slot: "
    case "$_answer" in
      q|Q|"") return 0 ;;
      0) import_stock ;;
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
