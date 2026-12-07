#!/usr/bin/env bash
# Capture KBL menu screenshots from QEMU over QMP.
# Usage: screenshot.sh [aarch64|x64]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
ARCH=${1:-aarch64}
WORK=${WORK:-$ROOT/out/screenshot-$ARCH}
STORE=$WORK/store
OUT=$ROOT/docs/screenshots/$ARCH
QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-$([[ $ARCH == x64 ]] && echo x86_64 || echo aarch64)}

APP=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/$([[ $ARCH == x64 ]] && echo X64 || echo AARCH64)/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
[[ -f "$APP" ]] || { echo "missing $APP (build KblApp first)" >&2; exit 1; }
[[ -x "$QEMU_BIN" ]] || { echo "missing $QEMU_BIN" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT"
"$ROOT/tests/qemu/make-store.sh" "$STORE"

if [[ $ARCH == x64 ]]; then
  OVMF_CODE=${OVMF_CODE:-/usr/share/OVMF/x64/OVMF_CODE.4m.fd}
  OVMF_VARS=${OVMF_VARS:-/usr/share/OVMF/x64/OVMF_VARS.4m.fd}
  cp "$APP" "$WORK/esp/EFI/BOOT/BOOTX64.EFI"
  cp "$OVMF_VARS" "$WORK/OVMF_VARS.fd"
  "$QEMU_BIN" \
    -enable-kvm -machine q35 -cpu host -m 2G -smp 1 \
    -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
    -drive if=pflash,format=raw,file="$WORK/OVMF_VARS.fd" \
    -drive file="fat:rw:$WORK/esp",format=raw \
    -drive file="fat:rw:$STORE",format=raw \
    -device qemu-xhci -device usb-kbd \
    -display none -serial "file:$WORK/serial.log" \
    -qmp "unix:$WORK/qmp.sock,server=on,wait=off" \
    &
else
  AAVMF_CODE=${AAVMF_CODE:-/usr/share/AAVMF/AAVMF_CODE.fd}
  AAVMF_VARS=${AAVMF_VARS:-/usr/share/AAVMF/AAVMF_VARS.fd}
  cp "$APP" "$WORK/esp/EFI/BOOT/BOOTAA64.EFI"
  cp "$AAVMF_VARS" "$WORK/AAVMF_VARS.fd"
  "$QEMU_BIN" \
    -machine virt -cpu max -m 2G -smp 1 \
    -device virtio-gpu-pci -device virtio-keyboard-pci \
    -drive if=pflash,format=raw,readonly=on,file="$AAVMF_CODE" \
    -drive if=pflash,format=raw,file="$WORK/AAVMF_VARS.fd" \
    -drive file="fat:rw:$WORK/esp",format=raw \
    -drive file="fat:rw:$STORE",format=raw \
    -display none -serial "file:$WORK/serial.log" \
    -qmp "unix:$WORK/qmp.sock,server=on,wait=off" \
    &
fi

QEMU_PID=$!
trap 'kill "$QEMU_PID" 2>/dev/null || true' EXIT

python3 "$ROOT/tests/qemu/screenshot.py" \
  --qmp "$WORK/qmp.sock" \
  --serial "$WORK/serial.log" \
  --out "$OUT" \
  --timeout "${TIMEOUT:-180}"

wait "$QEMU_PID" 2>/dev/null || true
echo "screenshots in $OUT"
