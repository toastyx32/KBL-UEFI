# SPDX-License-Identifier: GPL-3.0-or-later
"""kblctl command line interface (scaffold)."""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from . import __version__
from .bootimg import probe


def _boot_info(args: argparse.Namespace) -> int:
    data = Path(args.image).read_bytes()
    try:
        info = probe(data)
    except ValueError as exc:
        print(f"kblctl: {args.image}: {exc}", file=sys.stderr)
        return 1
    print(f"kind:           {info.kind}")
    print(f"header_version: {info.header_version}")
    print(f"page_size:      {info.page_size}")
    print(f"kernel_size:    {info.kernel_size}")
    print(f"ramdisk_size:   {info.ramdisk_size}")
    return 0


def _boot_unpack(args: argparse.Namespace) -> int:
    print("kblctl: boot unpack is not implemented yet (see docs/PLAN.md M2)", file=sys.stderr)
    return 2


def _store_inspect(args: argparse.Namespace) -> int:
    root = Path(args.store)
    if not root.is_dir():
        print(
            f"kblctl: {root}: only directory inspection is implemented for now "
            "(mount ext4 images at M2)",
            file=sys.stderr,
        )
        return 2
    for top in ("OS", "DATA"):
        base = root / top
        print(f"{top}/")
        if not base.is_dir():
            print("  (missing)")
            continue
        for slot in sorted(p for p in base.iterdir() if p.is_dir()):
            size = sum(f.stat().st_size for f in slot.rglob("*") if f.is_file())
            print(f"  {slot.name:32s} {size / (1024**3):8.2f} GiB")
    return 0


def _not_implemented(args: argparse.Namespace) -> int:
    print(f"kblctl: '{args.command}' is not implemented yet (see docs/PLAN.md)", file=sys.stderr)
    return 2


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="kblctl", description="KBL-UEFI host tooling")
    parser.add_argument("--version", action="version", version=f"kblctl {__version__}")
    sub = parser.add_subparsers(dest="command", required=True)

    boot = sub.add_parser("boot", help="inspect Android boot images")
    boot_sub = boot.add_subparsers(dest="boot_command", required=True)
    info = boot_sub.add_parser("info", help="print boot/vendor_boot header fields")
    info.add_argument("image")
    info.set_defaults(func=_boot_info)
    unpack = boot_sub.add_parser("unpack", help="extract kernel/ramdisk/dtb")
    unpack.add_argument("image")
    unpack.add_argument("-o", "--out", default="out/unpacked")
    unpack.set_defaults(func=_boot_unpack)

    store = sub.add_parser("store", help="inspect the KBL Store")
    store_sub = store.add_subparsers(dest="store_command", required=True)
    inspect = store_sub.add_parser("inspect", help="list OS/ and DATA/ slots")
    inspect.add_argument("store")
    inspect.set_defaults(func=_store_inspect)

    slot = sub.add_parser("slot", help="manage KBL slots")
    slot_sub = slot.add_subparsers(dest="slot_command", required=True)
    for name in ("create", "delete", "set-default", "list"):
        p = slot_sub.add_parser(name)
        p.set_defaults(func=_not_implemented)

    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
