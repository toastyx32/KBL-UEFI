#!/usr/bin/env bash
# Realistic QEMU test: a GPT disk with the a52sxq partition layout and an ext4
# KBL Store on userdata. KBL must find the store on the 'userdata' partition
# (through Ext4Dxe) and enumerate its slots.
#
# Usage: gpt-test.sh [x64|aarch64]
#   x64      QEMU x86_64 + OVMF, KVM (fast, host-native)
#   aarch64  QEMU aarch64 + AAVMF, TCG (the real architecture)
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
ARCH=${1:-x64}
WORK=${WORK:-$ROOT/out/gpt-test-$ARCH}
DISK=$WORK/disk.img
STORE=$WORK/store

case "$ARCH" in
  x64)
    QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-x86_64}
    APP=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/X64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
    EXT4=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/X64/Ext4Dxe.efi
    OVMF_CODE=${OVMF_CODE:-/usr/share/OVMF/x64/OVMF_CODE.4m.fd}
    OVMF_VARS=${OVMF_VARS:-/usr/share/OVMF/x64/OVMF_VARS.4m.fd}
    ;;
  aarch64)
    QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-aarch64}
    APP=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/AARCH64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
    EXT4=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/AARCH64/Ext4Dxe.efi
    AAVMF_CODE=${AAVMF_CODE:-/usr/share/AAVMF/AAVMF_CODE.fd}
    AAVMF_VARS=${AAVMF_VARS:-/usr/share/AAVMF/AAVMF_VARS.fd}
    ;;
  *)
    echo "usage: $0 [x64|aarch64]" >&2
    exit 2
    ;;
esac

[[ -x "$QEMU_BIN" ]] || { echo "missing $QEMU_BIN" >&2; exit 1; }
[[ -f "$APP" ]] || { echo "missing $APP (build KblApp first)" >&2; exit 1; }
[[ -f "$EXT4" ]] || { echo "missing $EXT4 (build Ext4Dxe first)" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT"
"$ROOT/tests/qemu/make-gpt-disk.sh" "$DISK" "$STORE" > "$WORK/disk.log"
cp "$APP" "$WORK/esp/EFI/BOOT/$( [[ $ARCH == x64 ]] && echo BOOTX64.EFI || echo BOOTAA64.EFI )"
cp "$EXT4" "$WORK/esp/EFI/BOOT/Ext4Dxe.efi"
cp "$ROOT/Build/EfiFs/DEBUG_CLANGDWARF/$([[ $ARCH == x64 ]] && echo X64 || echo AARCH64)/f2fs.efi" "$WORK/esp/EFI/BOOT/F2fsDxe.efi"

if [[ $ARCH == x64 ]]; then
  cp "$OVMF_VARS" "$WORK/OVMF_VARS.fd"
  "$QEMU_BIN" \
    -enable-kvm -machine q35 -cpu host -m 2G -smp 1 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$WORK/OVMF_VARS.fd" \
    -drive file="fat:rw:$WORK/esp",format=raw \
    -drive file="$DISK",format=raw \
    -display none -serial "file:$WORK/serial.log" \
    -qmp "unix:$WORK/qmp.sock,server=on,wait=off" &
  QEMU_PID=$!
else
  cp "$AAVMF_VARS" "$WORK/AAVMF_VARS.fd"
  "$QEMU_BIN" \
    -machine virt -cpu max -m 2G -smp 1 \
    -device virtio-gpu-pci -device virtio-keyboard-pci \
    -drive if=pflash,format=raw,readonly=on,file="$AAVMF_CODE" \
    -drive if=pflash,format=raw,file="$WORK/AAVMF_VARS.fd" \
    -drive file="fat:rw:$WORK/esp",format=raw \
    -drive file="$DISK",format=raw \
    -display none -serial "file:$WORK/serial.log" \
    -qmp "unix:$WORK/qmp.sock,server=on,wait=off" &
  QEMU_PID=$!
fi
trap 'kill "$QEMU_PID" 2>/dev/null || true' EXIT

python3 "$ROOT/tests/qemu/gpt_test.py" \
  --qmp "$WORK/qmp.sock" \
  --serial "$WORK/serial.log" \
  --timeout "${TIMEOUT:-300}"

wait "$QEMU_PID" 2>/dev/null || true
