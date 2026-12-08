#!/usr/bin/env bash
# Host test for libkblflash: an "install script" writes to a by-name block
# device path; the write must land in the KBL slot image, never in the stock
# device file.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

CC=${CC:-cc}
$CC -shared -fPIC -O2 -Wall -Wextra -o "$WORK/libkblflash.so" "$HERE/../kblflash.c" -ldl
$CC -O2 -Wall -Wextra -o "$WORK/fake_writer" "$HERE/fake_writer.c"

mkdir -p "$WORK/stock/by-name" "$WORK/kbl"
printf 'STOCK-CONTENT' > "$WORK/stock/by-name/super"
printf 'KBL-CONTENT' > "$WORK/kbl/super.img"
mkdir -p "$WORK/alias"
ln -s "$WORK/stock/by-name" "$WORK/alias/by-name"

cat > "$WORK/kblflash.conf" <<EOF
# protected partition -> KBL slot image
by-name/super=$WORK/kbl/super.img
EOF

run() {
  LD_PRELOAD="$WORK/libkblflash.so" KBLFLASH_CONFIG="$WORK/kblflash.conf" "$@"
}

pass=0
fail=0
check() {
  if "$@"; then
    pass=$((pass + 1))
  else
    fail=$((fail + 1))
    echo "FAIL: $*" >&2
  fi
}

echo '== direct by-name path =='
run "$WORK/fake_writer" "$WORK/stock/by-name/super" 'FLASHED-PAYLOAD' | tee "$WORK/out1"
check grep -q 'FLASHED-PAYLOAD' "$WORK/kbl/super.img"
check grep -q 'STOCK-CONTENT' "$WORK/stock/by-name/super"
check grep -q '^size=11$' "$WORK/out1"   # BLKGETSIZE64 faked from the image

echo
echo '== aliased by-name directory (suffix match) =='
printf 'KBL-CONTENT' > "$WORK/kbl/super.img"
run "$WORK/fake_writer" "$WORK/alias/by-name/super" 'ALIAS-PAYLOAD' >/dev/null
check grep -q 'ALIAS-PAYLOAD' "$WORK/kbl/super.img"
check grep -q 'STOCK-CONTENT' "$WORK/stock/by-name/super"

echo
echo '== fail closed when the KBL image is missing =='
cat > "$WORK/bad.conf" <<EOF
by-name/super=$WORK/kbl/does-not-exist.img
EOF
if LD_PRELOAD="$WORK/libkblflash.so" KBLFLASH_CONFIG="$WORK/bad.conf" \
     "$WORK/fake_writer" "$WORK/stock/by-name/super" 'MUST-NOT-LAND' >/dev/null 2>&1; then
  fail=$((fail + 1))
  echo 'FAIL: write succeeded despite missing KBL image' >&2
else
  pass=$((pass + 1))
fi
check grep -q 'STOCK-CONTENT' "$WORK/stock/by-name/super"

echo
echo "kblflash host test: $pass passed, $fail failed"
[[ $fail -eq 0 ]]
