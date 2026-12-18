#!/usr/bin/env bash
# Build the KBL a52sxq boot image:
#   Mu-Silicium UEFI (with KBL patches) + Limine BOOTAA64.EFI in the FV
#
# Limine's UI code (menu.c, term.c, gterm.c) is unmodified. KBL changes
# to Limine are limited to build glue (see src/limine/patches/):
#   - no-mouse stub replaces common/drivers/mouse.c (no mouse on a phone)
#   - entry: fall back to the SMBIOS-embedded config when no ESP exists
#   - input: F1/F2 volume-key fallback in getchar.c
# The Limine config itself lives in the SMBIOS Type 11 OEM string
# (src/limine/limine.conf), emitted by the Mu-Silicium SmBiosTableDxe patch.
#
# Output:
#   out/boot-a52sxq-limine.img
#   out/twrp-zips/kbl-limine-installer-a52sxq.zip
#
# Host requirements: clang, ld.lld, nasm, python3 (+ pip requirements of
# Mu-Silicium), mono (Mu's stuart/NuGet step requires it; if mono is not
# on PATH, a local copy under ~/.local/mono-root is used when present).
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
BUILD_ROOT=${BUILD_ROOT:-$ROOT/../.build}
MU=$ROOT/external/Mu-Silicium
LIMINE_SRC=$ROOT/external/limine
LIMINE_BUILD=$BUILD_ROOT/limine-build
OUT=${OUT:-$ROOT/out}
MODE=${1:-RELEASE}

# --- mono (Mu-Silicium stuart step) --------------------------------------
if ! command -v mono >/dev/null 2>&1 && [[ -x $HOME/.local/mono-root/usr/bin/mono ]]; then
  export PATH="$HOME/.local/mono-root/usr/bin:$PATH"
  export MONO_CFG_DIR="$HOME/.local/mono-root/etc"
  export LD_LIBRARY_PATH="$HOME/.local/mono-root/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
command -v mono >/dev/null 2>&1 || { echo "mono not found (Mu-Silicium build requires it)" >&2; exit 1; }

# --- 1. Limine (unmodified UI, no mouse) ---------------------------------
echo "==> Limine"
rm -rf "$LIMINE_BUILD"
mkdir -p "$BUILD_ROOT"
cp -a "$LIMINE_SRC" "$LIMINE_BUILD"
cd "$LIMINE_BUILD"
if [[ ! -x configure ]]; then ./bootstrap >/dev/null; fi
git apply "$ROOT/src/limine/patches/0001-entry-smbios-config.patch"
git apply "$ROOT/src/limine/patches/0002-getchar-volume-keys.patch"
cp "$ROOT/src/limine/no-mouse/mouse.c" common/drivers/mouse.c
./configure --enable-uefi-aarch64 >/dev/null
make -j"$(nproc)" limine-uefi-aarch64 >/dev/null
LIMINE_EFI=$LIMINE_BUILD/bin/BOOTAA64.EFI
[[ -f $LIMINE_EFI ]] || { echo "Limine build failed" >&2; exit 1; }

# --- 2. Mu-Silicium patches + Limine file --------------------------------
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
cp "$LIMINE_EFI" Platforms/Samsung/a52sxqPkg/KblLimine.efi

# The SMBIOS config string in the patch must match src/limine/limine.conf.
python3 - "$ROOT/src/limine/limine.conf" \
  "$MU/Silicon/Silicium/SiliciumPkg/Drivers/SmBiosTableDxe/SmBiosTable.c" <<'PY'
import re, sys
conf, cfile = sys.argv[1], sys.argv[2]
payload = '\n'.join(l for l in open(conf).read().splitlines()
                    if l.strip() and not l.lstrip().startswith('#'))
c = open(cfile).read()
m = re.search(r'mKblLimineConfig\[\] =\n((?:.*\n)*?)    STATIC CHAR8', c)
found = ''.join(re.findall(r'"(.*)"', m.group(1))).replace('limine:config:', '', 1).replace('\\n', '\n')
if found != payload:
    sys.exit('SMBIOS Limine config does not match src/limine/limine.conf')
print('    SMBIOS limine config matches limine.conf')
PY

# --- 3. Mu-Silicium build --------------------------------------------------
echo "==> Mu-Silicium ($MODE)"
if [[ ! -d Binaries/a52sxq ]]; then
  git submodule update --init --depth 1
fi
python3 -m pip install --user --break-system-packages -q -r pip-requirements.txt || true
python3 build_uefi.py -d a52sxq -r "$MODE"
[[ -f Mu-a52sxq.img ]] || { echo "Mu-Silicium build produced no image" >&2; exit 1; }

mkdir -p "$OUT/twrp-zips"
cp Mu-a52sxq.img "$OUT/boot-a52sxq-limine.img"

# --- 4. TWRP installer zip (backs up boot first, flashes boot only) -----
echo "==> Installer zip"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/META-INF/com/google/android" "$WORK/LICENSES"
cp "$OUT/boot-a52sxq-limine.img" "$WORK/boot.img"
cp "$LIMINE_SRC/COPYING" "$WORK/LICENSES/LIMINE-COPYING"
cp "$LIMINE_SRC/3RDPARTY.md" "$WORK/LICENSES/LIMINE-3RDPARTY.md"
cp "$MU/LICENSE" "$WORK/LICENSES/MU-SILICIUM-LICENSE"
cat > "$WORK/META-INF/com/google/android/update-binary" <<'EOF'
#!/sbin/sh
ui_print() { echo "ui_print $1" >&1; echo "ui_print" >&1; }
ZIPFILE=$3
ui_print "KBL (Mu-Silicium + Limine) installer - a52sxq"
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
(cd "$WORK" && zip -qr "$OUT/twrp-zips/kbl-limine-installer-a52sxq.zip" .)

echo "Done: $OUT/boot-a52sxq-limine.img"
echo "Done: $OUT/twrp-zips/kbl-limine-installer-a52sxq.zip"
