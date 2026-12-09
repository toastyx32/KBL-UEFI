#!/usr/bin/env bash
# Host test for the by-name bind-mount redirection.
# Needs root (mount namespace): run with sudo or in a root container.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SCRIPT="$HERE/../init/kbl-recovery-init.sh"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/dev/block/by-name" "$WORK/kbl/OS/slot-a" "$WORK/kbl/DATA/slot-a"
printf 'STOCK-SUPER' > "$WORK/dev/block/by-name/super"
printf 'STOCK-BOOT' > "$WORK/dev/block/by-name/boot"
printf 'STOCK-RECOVERY' > "$WORK/dev/block/by-name/recovery"
printf 'KBL-SUPER' > "$WORK/kbl/OS/slot-a/super.img"
printf 'KBL-BOOT' > "$WORK/kbl/OS/slot-a/boot.img"

# Private mount namespace so the bind mounts cannot escape this test.
unshare -m bash -c '
  set -eu
  WORK=$1
  KBL_STORE="$WORK/kbl" KBL_SLOT=slot-a KBL_DEV_ROOT="$WORK/dev" \
    KBL_RUN_ROOT="$WORK/run" KBL_NO_LOOP=1 \
    sh "$2"

  echo "super    -> $(cat "$WORK/dev/block/by-name/super")"
  echo "boot     -> $(cat "$WORK/dev/block/by-name/boot")"
  echo "recovery -> $(cat "$WORK/dev/block/by-name/recovery")"
  echo "stock    -> $(cat "$WORK/run/stock/by-name/super")"

  [ "$(cat "$WORK/dev/block/by-name/super")" = KBL-SUPER ]
  [ "$(cat "$WORK/dev/block/by-name/boot")" = KBL-BOOT ]
  [ "$(cat "$WORK/dev/block/by-name/recovery")" = STOCK-RECOVERY ]
  [ "$(cat "$WORK/run/stock/by-name/super")" = STOCK-SUPER ]
  echo "bind-mount redirection: OK"
' _ "$WORK" "$SCRIPT"
