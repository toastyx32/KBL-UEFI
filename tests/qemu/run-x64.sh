#!/usr/bin/env bash
# Boot the KBL UEFI app in QEMU x86_64 + OVMF with KVM.
# This is the fast logic/UI test target; it is not the real architecture.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
QEMU=${QEMU:-qemu-system-x86_64}
OVMF_CODE=${OVMF_CODE:-/usr/share/OVMF/x64/OVMF_CODE.4m.fd}
OVMF_VARS=${OVMF_VARS:-/usr/share/OVMF/x64/OVMF_VARS.4m.fd}
APP=${1:-$ROOT/out/KblApp.efi}

[[ -x "$QEMU" || -x "$(command -v "$QEMU" 2>/dev/null || true)" ]] || { echo "qemu-system-x86_64 not found (build QEMU into ~/.local/qemu or put it on PATH)" >&2; exit 1; }
[[ -f "$OVMF_CODE" ]] || { echo "missing OVMF_CODE: $OVMF_CODE" >&2; exit 1; }
[[ -f "$OVMF_VARS" ]] || { echo "missing OVMF_VARS: $OVMF_VARS" >&2; exit 1; }
[[ -f "$APP" ]] || { echo "missing UEFI app: $APP (build KblApp first)" >&2; exit 1; }

WORK=${WORK:-$ROOT/out/qemu-x64}
STORE=${2:-$WORK/store}
rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT"
mkdir -p "$STORE/OS/demo-a" "$STORE/DATA/demo-a" "$STORE/OS/demo-b"
cp "$APP" "$WORK/esp/EFI/BOOT/BOOTX64.EFI"
cp "$OVMF_VARS" "$WORK/OVMF_VARS.fd"

exec "$QEMU" \
  -enable-kvm -machine q35 -cpu host -m 2G -smp 1 \
  -drive if=pflash,format=raw,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,file="$WORK/OVMF_VARS.fd" \
  -drive file="fat:rw:$WORK/esp",format=raw \
  -drive file="fat:rw:$STORE",format=raw \
  -nographic
