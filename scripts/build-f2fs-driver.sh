#!/usr/bin/env bash
# Build the EfiFs F2fs UEFI driver (read-only f2fs) used by KBL.
#
# EfiFs is a standalone EDK2 package that wraps GRUB's read-only filesystem
# drivers in the UEFI driver model. This script pins the versions, applies the
# two build fixes we need (GRUB's EfiFs patch + clang version check) and builds
# F2fs.inf with the same EDK2 tree as KBL.
#
# Usage: build-f2fs-driver.sh [AARCH64|X64]
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${BUILD_ROOT:-$ROOT/../.build}
ARCH=${1:-AARCH64}
EFIFS_COMMIT=e64895a7ef3ea326ecd39eddd20973e1c8744e1d
GRUB_COMMIT=f10ad08fa2a02dce95774c1b5caee38254b30531

mkdir -p "$BUILD_ROOT"
if [ ! -d "$BUILD_ROOT/EfiFs/.git" ]; then
  git clone https://github.com/pbatard/EfiFs "$BUILD_ROOT/EfiFs"
fi
git -C "$BUILD_ROOT/EfiFs" fetch --depth 1 origin "$EFIFS_COMMIT" 2>/dev/null || true
git -C "$BUILD_ROOT/EfiFs" checkout -q "$EFIFS_COMMIT"

if [ ! -e "$BUILD_ROOT/EfiFs/grub/.git" ]; then
  git -C "$BUILD_ROOT/EfiFs" submodule update --init --depth 1 grub
fi
git -C "$BUILD_ROOT/EfiFs/grub" checkout -q "$GRUB_COMMIT" 2>/dev/null || true

if ! git -C "$BUILD_ROOT/EfiFs/grub" diff --quiet -- . 2>/dev/null; then
  echo "grub tree already patched"
elif git -C "$BUILD_ROOT/EfiFs/grub" apply --check "$BUILD_ROOT/EfiFs/0001-GRUB-fixes.patch"; then
  git -C "$BUILD_ROOT/EfiFs/grub" apply "$BUILD_ROOT/EfiFs/0001-GRUB-fixes.patch"
fi

# EfiFs checks for gcc >= 4.7; clang reports itself as gcc 4.2.
if ! grep -q '__clang__' "$BUILD_ROOT/EfiFs/src/driver.h"; then
  sed -i 's/#if !defined(__GNUC__) || (__GNUC__ < 4) || (__GNUC__ == 4 \&\& __GNUC_MINOR__ < 7)/#if !defined(__clang__) \&\& (!defined(__GNUC__) || (__GNUC__ < 4) || (__GNUC__ == 4 \&\& __GNUC_MINOR__ < 7))/' \
    "$BUILD_ROOT/EfiFs/src/driver.h"
fi

(
  cd "$BUILD_ROOT/EfiFs"
  ./set_grub_cpu.sh "$ARCH" >/dev/null
)
ln -sfn EfiFs "$BUILD_ROOT/EfiFsPkg"

cd "$ROOT"
export WORKSPACE=$ROOT
export PACKAGES_PATH="$ROOT/edk2:$BUILD_ROOT"
# shellcheck disable=SC1091
source edk2/edksetup.sh >/dev/null
build -a "$ARCH" -t CLANGDWARF -b DEBUG -p EfiFsPkg/EfiFsPkg.dsc -m EfiFsPkg/EfiFsPkg/F2fs.inf "$@"

OUT="$ROOT/Build/EfiFs/DEBUG_CLANGDWARF/$ARCH/f2fs.efi"
mkdir -p "$ROOT/out"
cp "$OUT" "$ROOT/out/F2fsDxe-$ARCH.efi"
echo "built $ROOT/out/F2fsDxe-$ARCH.efi"
