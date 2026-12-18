#!/usr/bin/env python3
"""Replace the ramdisk of an Android boot v1 image (Mu-Silicium's output).

Mu-Silicium builds `Mu-a52sxq.img` as boot header v1 with a 5-byte dummy
ramdisk. The KBL resource blob (see kbl-recovery-pack.py) goes in that
ramdisk slot; ABL loads it and records its address in the DTB /chosen node.

Usage: kbl-embed-ramdisk.py BOOT_IMG RAMDISK -o OUT
"""

import argparse
import struct
from pathlib import Path


def u32(data, off):
    return struct.unpack_from("<I", data, off)[0]


def pad(value, align):
    return (value + align - 1) // align * align


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("boot", type=Path)
    ap.add_argument("ramdisk", type=Path)
    ap.add_argument("-o", "--out", type=Path, required=True)
    ap.add_argument("--ramdisk-addr", type=lambda v: int(v, 0),
                    help="override the header ramdisk load address")
    args = ap.parse_args()

    data = args.boot.read_bytes()
    if data[:8] != b"ANDROID!":
        raise SystemExit("not an Android boot image")
    version = u32(data, 40)
    if version != 1:
        raise SystemExit(f"expected boot header v1, got v{version}")

    page = u32(data, 36)
    kernel_size = u32(data, 8)
    old_ramdisk_size = u32(data, 16)
    second_size = u32(data, 24)

    kernel = data[page:page + kernel_size]
    second_off = page + pad(kernel_size, page) + pad(old_ramdisk_size, page)
    second = data[second_off:second_off + second_size]

    ramdisk = args.ramdisk.read_bytes()
    header = bytearray(data[:page])
    struct.pack_into("<I", header, 16, len(ramdisk))
    if args.ramdisk_addr is not None:
        struct.pack_into("<I", header, 20, args.ramdisk_addr)

    out = bytearray(header)
    out += kernel + b"\0" * (pad(kernel_size, page) - kernel_size)
    out += ramdisk + b"\0" * (pad(len(ramdisk), page) - len(ramdisk))
    if second_size:
        out += second + b"\0" * (pad(second_size, page) - second_size)

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(out)
    print(f"wrote {args.out} ({len(out)} bytes, ramdisk {len(ramdisk)} bytes)")


if __name__ == "__main__":
    main()
