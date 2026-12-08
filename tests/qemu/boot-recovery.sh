#!/usr/bin/env bash
# Boot the built KBL Recovery (TWRP) ramdisk in QEMU through the KBL handoff.
#
# The device's prebuilt Samsung kernel is not expected to run on QEMU virt, so
# the TWRP ramdisk is paired with a QEMU-capable kernel (Alpine's Image by
# default). This tests the recovery userspace/UI, not the a52sxq hardware.
#
# Usage: boot-recovery.sh [RECOVERY_IMG]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
RECOVERY_IMG=${1:-${RECOVERY_IMG:-$ROOT/../.build/twrp-build/out/target/product/a52sxq/recovery.img}}
KERNEL=${KERNEL:-$ROOT/../.build/alpine/Image}
WORK=${WORK:-$ROOT/out/recovery-qemu}
STORE=$WORK/store
QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-aarch64}
AAVMF_CODE=${AAVMF_CODE:-/usr/share/AAVMF/AAVMF_CODE.fd}
AAVMF_VARS=${AAVMF_VARS:-/usr/share/AAVMF/AAVMF_VARS.fd}
APP=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/AARCH64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi

[[ -f "$RECOVERY_IMG" ]] || { echo "missing recovery image: $RECOVERY_IMG" >&2; exit 1; }
[[ -f "$KERNEL" ]] || { echo "missing QEMU-capable kernel: $KERNEL" >&2; exit 1; }
[[ -f "$APP" ]] || { echo "missing KBL app; build KblApp first" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT" "$STORE/OS/recovery"
cp "$APP" "$WORK/esp/EFI/BOOT/BOOTAA64.EFI"
cp "$AAVMF_VARS" "$WORK/AAVMF_VARS.fd"

unpack_bootimg --boot_img "$RECOVERY_IMG" --out "$WORK/unpacked" --format mkbootimg >/dev/null
mkbootimg --header_version 3 \
  --kernel "$KERNEL" --ramdisk "$WORK/unpacked/ramdisk" \
  --cmdline "console=ttyAMA0 earlycon=pl011,0x09000000 androidboot.hardware=qcom" \
  -o "$STORE/OS/recovery/boot.img"

"$ROOT/tests/qemu/make-qemu-dtb.sh" "$STORE/OS/recovery/dtb.img"

"$QEMU_BIN" \
  -machine virt -cpu max -m 2G -smp 1 \
  -device virtio-gpu-pci -device virtio-keyboard-pci \
  -drive if=pflash,format=raw,readonly=on,file="$AAVMF_CODE" \
  -drive if=pflash,format=raw,file="$WORK/AAVMF_VARS.fd" \
  -drive file="fat:rw:$WORK/esp",format=raw \
  -drive file="fat:rw:$STORE",format=raw \
  -display none -serial "file:$WORK/serial.log" \
  -qmp "unix:$WORK/qmp.sock,server=on,wait=off" &
QEMU_PID=$!
trap 'kill "$QEMU_PID" 2>/dev/null || true' EXIT

python3 "$ROOT/tests/qemu/recovery-boot.py" \
  --qmp "$WORK/qmp.sock" \
  --serial "$WORK/serial.log" \
  --out "$WORK/screenshots" \
  --timeout "${TIMEOUT:-180}"

wait "$QEMU_PID" 2>/dev/null || true
echo "serial log: $WORK/serial.log"
