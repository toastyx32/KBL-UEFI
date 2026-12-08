#!/usr/bin/env bash
# Apply the KBL dark-gray theme to a TWRP source checkout.
# Usage: apply-theme.sh /path/to/android_bootable_recovery
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
TWRP=${1:?usage: apply-theme.sh TWRP_SOURCE}
PATCH="$HERE/twrp-dark-gray.patch"

[[ -f "$PATCH" ]] || { echo "missing $PATCH" >&2; exit 1; }
[[ -d "$TWRP/gui/theme" ]] || { echo "$TWRP does not look like android_bootable_recovery" >&2; exit 1; }

if [[ -d "$TWRP/.git" ]]; then
  git -C "$TWRP" apply --check "$PATCH"
  git -C "$TWRP" apply "$PATCH"
else
  patch -p1 -d "$TWRP" --dry-run < "$PATCH"
  patch -p1 -d "$TWRP" < "$PATCH"
fi

echo "dark-gray theme applied to $TWRP"
