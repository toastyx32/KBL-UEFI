#!/usr/bin/env bash
# Dump the QEMU virt DTB and disable the pl061/pl031 primecell nodes that the
# dumped DTB advertises but this QEMU configuration does not back (they abort on
# probe in recent Linux kernels). Test-only helper.
#
# Usage: make-qemu-dtb.sh OUTPUT_DTB
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
OUT=${1:?usage: make-qemu-dtb.sh OUTPUT_DTB}
QEMU_BIN=${QEMU:-$HOME/.local/qemu-kbl/bin/qemu-system-aarch64}
DTC=${DTC:-$ROOT/../.build/qemu-build/qemu-9.2.0/subprojects/dtc/dtc}

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

"$QEMU_BIN" -M virt,dumpdtb="$TMP/virt.dtb" -cpu max -m 2G -smp 1 \
  -display none >/dev/null 2>&1 || true
[[ -s "$TMP/virt.dtb" ]] || { echo "failed to dump the QEMU virt DTB" >&2; exit 1; }

if [[ -x "$DTC" ]]; then
  "$DTC" -I dtb -O dts "$TMP/virt.dtb" -o "$TMP/virt.dts" 2>/dev/null
  python3 - "$TMP/virt.dts" <<'PY'
import sys
from pathlib import Path
p = Path(sys.argv[1])
s = p.read_text()
for node in ("pl061@9030000", "pl031@9010000"):
    key = node + " {"
    i = s.find(key)
    if i >= 0 and 'status = "disabled";' not in s[i:i + 400]:
        s = s[:i + len(key)] + '\n\t\tstatus = "disabled";' + s[i + len(key):]
p.write_text(s)
PY
  "$DTC" -I dts -O dtb "$TMP/virt.dts" -o "$OUT" 2>/dev/null
else
  echo "dtc not found; using the unpatched DTB (kernel may abort on primecell probe)" >&2
  cp "$TMP/virt.dtb" "$OUT"
fi

echo "wrote $OUT"
