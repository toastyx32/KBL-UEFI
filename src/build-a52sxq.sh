#!/usr/bin/env bash
# Build the KBL a52sxq boot image:
#   Mu-Silicium UEFI (with KBL patches) + Visor boot manager
#
# Visor is built from external/Visor-BootManager with the KBL patches in
# src/visor/patches/ (portrait metrics, vertical entry list, hardware-key
# navigation, embedded config). Mu-Silicium gets the patches in
# src/patches/mu-silicium/ (Visor in the firmware volume + direct launch).
#
# Output:
#   out/boot-a52sxq-visor.img
#   out/twrp-zips/kbl-visor-installer-a52sxq.zip
#
# Host requirements: clang, ld.lld, nasm, python3, aarch64-linux-gnu-gcc,
# gnu-efi (cloned and cross-built here if missing), and mono for Mu's
# stuart/NuGet step (a local copy under ~/.local/mono-root is used when
# mono is not on PATH).
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${BUILD_ROOT:-$ROOT/../.build}
MU=$ROOT/external/Mu-Silicium
VISOR_SRC=$ROOT/external/Visor-BootManager
VISOR_BUILD=$BUILD_ROOT/visor-build
OUT=${OUT:-$ROOT/out}
MODE=${1:-RELEASE}
GNUEFI_BRANCH=${GNUEFI_BRANCH:-4.0.4}

# --- mono (Mu-Silicium stuart step) --------------------------------------
if ! command -v mono >/dev/null 2>&1 && [[ -x $HOME/.local/mono-root/usr/bin/mono ]]; then
  export PATH="$HOME/.local/mono-root/usr/bin:$PATH"
  export MONO_CFG_DIR="$HOME/.local/mono-root/etc"
  export LD_LIBRARY_PATH="$HOME/.local/mono-root/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
command -v mono >/dev/null 2>&1 || { echo "mono not found (Mu-Silicium build requires it)" >&2; exit 1; }

# --- 1. Visor ------------------------------------------------------------
echo "==> Visor"
rm -rf "$VISOR_BUILD"
mkdir -p "$BUILD_ROOT"
cp -a "$VISOR_SRC" "$VISOR_BUILD"
cd "$VISOR_BUILD"

if [[ ! -d gnu-efi-src ]]; then
  git clone --depth 1 --branch "$GNUEFI_BRANCH" -q \
    https://github.com/ncroxon/gnu-efi gnu-efi-src
fi
make -C gnu-efi-src ARCH=aarch64 CROSS_COMPILE=aarch64-linux-gnu- \
  lib gnuefi -j"$(nproc)" >/dev/null
mkdir -p gnu-efi/aarch64/gnuefi
cp gnu-efi-src/aarch64/gnuefi/crt0-efi-aarch64.o \
   gnu-efi-src/aarch64/gnuefi/libgnuefi.a \
   gnu-efi-src/aarch64/lib/libefi.a \
   gnu-efi-src/gnuefi/elf_aarch64_efi.lds \
   gnu-efi/aarch64/gnuefi/

for PATCH in "$ROOT"/src/visor/patches/*.patch; do
  git apply "$PATCH"
done

# Menu-only build: graphical menu, fade, entry discovery; no pointer
# (the phone has no mouse), no audio/blur/editor/snapshots/... .
make ARCH=aarch64 PROFILE=custom FEATURES=gui,fade,discover -j"$(nproc)" >/dev/null
VISOR_EFI=$VISOR_BUILD/visor_aa64.efi
[[ -f $VISOR_EFI ]] || { echo "Visor build failed" >&2; exit 1; }

# --- 2. Mu-Silicium patches + Visor file ---------------------------------
echo "==> Mu-Silicium patches"
cd "$MU"
for PATCH in "$ROOT"/src/patches/mu-silicium/*.patch; do
  if git apply --check "$PATCH" 2>/dev/null; then
    git apply "$PATCH"
    echo "    applied $(basename "$PATCH")"
  elif git apply -R --check "$PATCH" 2>/dev/null; then
    echo "    (already applied: $(basename "$PATCH"))"
  else
    echo "Mu-Silicium tree has unexpected local changes; resolve them first" >&2
    git status --short >&2
    exit 1
  fi
done
cp "$VISOR_EFI" Platforms/Samsung/a52sxqPkg/KblVisor.efi

# --- 3. Mu-Silicium build ------------------------------------------------
echo "==> Mu-Silicium ($MODE)"
if [[ ! -d Binaries/a52sxq ]]; then
  git submodule update --init --depth 1
fi
python3 -m pip install --user --break-system-packages -q -r pip-requirements.txt || true
python3 build_uefi.py -d a52sxq -r "$MODE"
[[ -f Mu-a52sxq.img ]] || { echo "Mu-Silicium build produced no image" >&2; exit 1; }

mkdir -p "$OUT/twrp-zips"
cp Mu-a52sxq.img "$OUT/boot-a52sxq-visor.img"
BOOT_IMG=$OUT/boot-a52sxq-visor.img

# --- 3b. Bundle the TWRP recovery in the boot ramdisk -------------------
# The kernel is loaded by ABL; its address lands in the DTB /chosen node,
# which BootShim stashes for the boot manager. Only the recovery partition
# is read (never written) to build this image.
RECOVERY_IMG=${RECOVERY_IMG:-$BUILD_ROOT/twrp-build/out/target/product/a52sxq/recovery.img}
if [[ -f $RECOVERY_IMG ]]; then
  echo "==> Bundled recovery"
  RESOURCES=$BUILD_ROOT/kbl-recovery.bin
  # Use ABL's runtime DT and cmdline when available (pulled from the
  # device): the most faithful input for the handoff experiment.
  DT_ARGS=()
  [[ -f $BUILD_ROOT/abl-runtime.dtb ]] && DT_ARGS+=(--base-dtb "$BUILD_ROOT/abl-runtime.dtb")
  if [[ -f $BUILD_ROOT/abl-cmdline.txt ]]; then
    DT_ARGS+=(--cmdline-file "$BUILD_ROOT/abl-cmdline.txt"
              --extra-cmdline "earlycon=efifb keep_bootcon loglevel=7 initcall_debug deferred_probe_timeout=10")
  fi
  python3 "$ROOT/src/tools/kbl-recovery-pack.py" "$RECOVERY_IMG" "$RESOURCES" \
    --manifest "$BUILD_ROOT/kbl-recovery.txt" "${DT_ARGS[@]}" \
    --direct-boot "$OUT/boot-a52sxq-twrp-direct.img"
  # The ramdisk address is left as Mu's default: KBL does not use ABL's
  # placement, it reads the boot partition back from UEFI (see Visor's
  # kbl_recovery entry).
  python3 "$ROOT/src/tools/kbl-embed-ramdisk.py" "$OUT/boot-a52sxq-visor.img" \
    "$RESOURCES" -o "$OUT/boot-a52sxq-recovery.img"
  BOOT_IMG=$OUT/boot-a52sxq-recovery.img
else
  echo "WARN: $RECOVERY_IMG not found - building without the bundled recovery"
fi

# --- 4. TWRP installer zip (backs up boot first, flashes boot only) -----
echo "==> Installer zip"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/META-INF/com/google/android" "$WORK/LICENSES"
cp "$BOOT_IMG" "$WORK/boot.img"
cp "$VISOR_SRC/LICENSE" "$WORK/LICENSES/VISOR-LICENSE"
cp "$MU/LICENSE" "$WORK/LICENSES/MU-SILICIUM-LICENSE"
cat > "$WORK/META-INF/com/google/android/update-binary" <<'EOF'
#!/sbin/sh
ui_print() { echo "ui_print $1" >&1; echo "ui_print" >&1; }
ZIPFILE=$3
ui_print "KBL (Mu-Silicium + Visor) installer - a52sxq"
mkdir -p /sdcard/KBL_tmp
if [ ! -f /sdcard/KBL_tmp/boot.img ]; then
  dd if=/dev/block/by-name/boot of=/sdcard/KBL_tmp/boot.img bs=1M
  ui_print "Backed up current boot to /sdcard/KBL_tmp/boot.img"
fi
unzip -p "$ZIPFILE" boot.img | dd of=/dev/block/by-name/boot bs=1M
ui_print "Flashed KBL boot image to boot. Reboot to test."
EOF
chmod +x "$WORK/META-INF/com/google/android/update-binary"
echo '0' > "$WORK/META-INF/com/google/android/updater-script"
(cd "$WORK" && zip -qr "$OUT/twrp-zips/kbl-visor-installer-a52sxq.zip" .)

echo "Done: $BOOT_IMG"
echo "Done: $OUT/twrp-zips/kbl-visor-installer-a52sxq.zip"

# --- 5. Plain TWRP installer (isolates the recovery from KBL) ----------
if [[ -f $OUT/boot-a52sxq-twrp-direct.img ]]; then
  echo "==> TWRP direct installer zip"
  WORK=$(mktemp -d)
  mkdir -p "$WORK/META-INF/com/google/android"
  cp "$OUT/boot-a52sxq-twrp-direct.img" "$WORK/boot.img"
  cat > "$WORK/META-INF/com/google/android/update-binary" <<'EOF'
#!/sbin/sh
ui_print() { echo "ui_print $1" >&1; echo "ui_print" >&1; }
ZIPFILE=$3
ui_print "TWRP direct-boot installer (no KBL) - a52sxq"
mkdir -p /sdcard/TWRP_tmp
if [ ! -f /sdcard/TWRP_tmp/boot.img ]; then
  dd if=/dev/block/by-name/boot of=/sdcard/TWRP_tmp/boot.img bs=1M
  ui_print "Backed up current boot to /sdcard/TWRP_tmp/boot.img"
fi
unzip -p "$ZIPFILE" boot.img | dd of=/dev/block/by-name/boot bs=1M
ui_print "Flashed plain TWRP boot image to boot. Reboot to test."
EOF
  chmod +x "$WORK/META-INF/com/google/android/update-binary"
  echo '0' > "$WORK/META-INF/com/google/android/updater-script"
  (cd "$WORK" && zip -qr "$OUT/twrp-zips/twrp-direct-installer-a52sxq.zip" .)
  rm -rf "$WORK"
  echo "Done: $OUT/twrp-zips/twrp-direct-installer-a52sxq.zip"
fi
