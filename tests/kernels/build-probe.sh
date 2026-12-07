#!/usr/bin/env bash
# Build the freestanding handoff probe kernel into a flat arm64 Image.
# Usage: build-probe.sh OUTPUT_BIN
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
OUT=${1:-$ROOT/out/probe.bin}
WORK=$ROOT/out/probe
mkdir -p "$WORK" "$(dirname "$OUT")"

clang --target=aarch64-linux-gnu -c "$ROOT/tests/kernels/probe.S" -o "$WORK/probe.o"
ld.lld --image-base=0 -Ttext=0 -e _start -o "$WORK/probe.elf" "$WORK/probe.o"
llvm-objcopy -O binary "$WORK/probe.elf" "$OUT"

# Sanity check the arm64 Image magic at offset 0x38.
python3 - "$OUT" <<'PY'
import struct, sys
data = open(sys.argv[1], "rb").read()
magic = struct.unpack_from("<I", data, 0x38)[0]
if magic != 0x644D5241:
    raise SystemExit(f"bad arm64 Image magic: {magic:#x}")
print(f"probe: {len(data)} bytes, arm64 Image magic OK")
PY
