#!/usr/bin/env bash
# Boot KBL in QEMU aarch64 and hand off to a kernel.
#
# Default: the freestanding probe kernel (tests/kernels/probe.S), verifying
# EL1, MMU off, DAIF masked and x0 = DTB.
#
# Real kernel example:
#   KERNEL=Image INITRAMFS=initramfs-virt MARKER="Linux version" \
#     CMDLINE="console=ttyAMA0 earlycon=pl011,0x09000000" tests/qemu/handoff.sh
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
WORK=${WORK:-$ROOT/out/handoff}
STORE=$WORK/store
QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-aarch64}
APP=$ROOT/Build/Kbl/DEBUG_CLANGDWARF/AARCH64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
AAVMF_CODE=${AAVMF_CODE:-/usr/share/AAVMF/AAVMF_CODE.fd}
AAVMF_VARS=${AAVMF_VARS:-/usr/share/AAVMF/AAVMF_VARS.fd}
KERNEL=${KERNEL:-}
INITRAMFS=${INITRAMFS:-}
DTB=${DTB:-}
MARKER=${MARKER:-KBL_PROBE_OK}
CMDLINE=${CMDLINE:-console=ttyAMA0}

[[ -x "$QEMU_BIN" ]] || { echo "missing $QEMU_BIN" >&2; exit 1; }
[[ -f "$APP" ]] || { echo "missing $APP (build KblApp first)" >&2; exit 1; }

rm -rf "$WORK"
mkdir -p "$WORK/esp/EFI/BOOT" "$STORE/OS/target" "$STORE/DATA/target"
: > "$STORE/DATA/target/data.img"
cp "$APP" "$WORK/esp/EFI/BOOT/BOOTAA64.EFI"
cp "$AAVMF_VARS" "$WORK/AAVMF_VARS.fd"

if [[ -n "${BOOTIMG:-}" ]]; then
  cp "$BOOTIMG" "$STORE/OS/target/boot.img"
else
  if [[ -n "$KERNEL" ]]; then
    cp "$KERNEL" "$WORK/kernel.bin"
  else
    "$ROOT/tests/kernels/build-probe.sh" "$WORK/kernel.bin"
  fi

  if [[ -n "$INITRAMFS" ]]; then
    cp "$INITRAMFS" "$WORK/ramdisk.bin"
  else
    head -c 4096 /dev/zero > "$WORK/ramdisk.bin"
  fi

  mkbootimg --header_version 3 \
    --kernel "$WORK/kernel.bin" --ramdisk "$WORK/ramdisk.bin" \
    --cmdline "$CMDLINE" \
    -o "$STORE/OS/target/boot.img"
fi

if [[ -n "$DTB" ]]; then
  cp "$DTB" "$STORE/OS/target/dtb.img"
else
  # QEMU can dump the exact virt DTB, which KBL then prepares and passes on.
  "$QEMU_BIN" -M virt,dumpdtb="$WORK/qemu-virt.dtb" -cpu max -m 2G -smp 1 \
    -display none >/dev/null 2>&1 || true
  [[ -s "$WORK/qemu-virt.dtb" ]] || { echo "failed to dump the QEMU virt DTB" >&2; exit 1; }
  cp "$WORK/qemu-virt.dtb" "$STORE/OS/target/dtb.img"
fi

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

python3 "$ROOT/tests/qemu/handoff.py" \
  --qmp "$WORK/qmp.sock" \
  --serial "$WORK/serial.log" \
  --marker "$MARKER" \
  --timeout "${TIMEOUT:-180}"

wait "$QEMU_PID" 2>/dev/null || true
echo "serial log: $WORK/serial.log"
