#!/usr/bin/env bash
# Boot the KBL UEFI app in QEMU aarch64 + AAVMF (TCG on this x86_64 host).
# This is the real architecture test; KVM is not available for AArch64 here.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
QEMU=${QEMU:-qemu-system-aarch64}
AAVMF_CODE=${AAVMF_CODE:-/usr/share/AAVMF/AAVMF_CODE.fd}
AAVMF_VARS=${AAVMF_VARS:-/usr/share/AAVMF/AAVMF_VARS.fd}
APP=${1:-$ROOT/out/KblApp.efi}

command -v "$QEMU" >/dev/null 2>&1 || { echo "qemu-system-aarch64 not found (build QEMU into ~/.local/qemu or put it on PATH)" >&2; exit 1; }
[[ -f "$AAVMF_CODE" ]] || { echo "missing AAVMF_CODE: $AAVMF_CODE (install qemu-efi-aarch64 or build ArmVirtQemu)" >&2; exit 1; }
[[ -f "$AAVMF_VARS" ]] || { echo "missing AAVMF_VARS: $AAVMF_VARS" >&2; exit 1; }
[[ -f "$APP" ]] || { echo "missing UEFI app: $APP (build KblApp first)" >&2; exit 1; }

WORK=${WORK:-$ROOT/out/qemu-a64}
STORE=${2:-$WORK/store}
rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT"
"$ROOT/tests/qemu/make-store.sh" "$STORE"
cp "$APP" "$WORK/esp/EFI/BOOT/BOOTAA64.EFI"
cp "$AAVMF_VARS" "$WORK/AAVMF_VARS.fd"

# TCG only: this host is x86_64 and KVM cannot accelerate an AArch64 guest.
exec "$QEMU" \
  -machine virt -cpu max -m 2G -smp 1 \
  -device virtio-gpu-pci \
  -drive if=pflash,format=raw,readonly=on,file="$AAVMF_CODE" \
  -drive if=pflash,format=raw,file="$WORK/AAVMF_VARS.fd" \
  -drive file="fat:rw:$WORK/esp",format=raw \
  -drive file="fat:rw:$STORE",format=raw \
  -nographic
