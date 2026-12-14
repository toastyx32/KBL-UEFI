# SPDX-License-Identifier: GPL-3.0-or-later
"""kblctl command line interface."""

from __future__ import annotations

import argparse
import json
import sys
import zipfile
from pathlib import Path

from . import __version__
from .bootimg import (
    BOOT_PAGE_SIZE,
    BootImage,
    VendorBootImage,
    VendorRamdiskFragment,
    parse_boot,
    parse_vendor_boot,
    probe,
)


def _write(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    print(f"wrote {path} ({len(data)} bytes)")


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
    if info.kind == "vendor_boot":
        vendor = parse_vendor_boot(data)
        print(f"dtb_size:       {len(vendor.dtb)}")
        print(f"bootconfig:     {len(vendor.bootconfig)}")
        print(f"fragments:      {len(vendor.fragments)}")
        for frag in vendor.fragments:
            print(f"  - {frag.name} type {frag.ramdisk_type} {len(frag.data)} B")
    cmdline = (parse_boot(data) if info.kind == "boot" else parse_vendor_boot(data)).cmdline
    print(f"cmdline:        {cmdline}")
    return 0


def _boot_unpack(args: argparse.Namespace) -> int:
    data = Path(args.image).read_bytes()
    out = Path(args.out)
    try:
        info = probe(data)
    except ValueError as exc:
        print(f"kblctl: {args.image}: {exc}", file=sys.stderr)
        return 1

    if info.kind == "vendor_boot":
        image = parse_vendor_boot(data)
        _write(out / "vendor_ramdisk", image.vendor_ramdisk)
        _write(out / "dtb", image.dtb)
        if image.bootconfig:
            _write(out / "bootconfig", image.bootconfig)
        for index, frag in enumerate(image.fragments):
            _write(out / f"fragment-{index}-{frag.name}.ramdisk", frag.data)
        meta = {
            "kind": "vendor_boot",
            "header_version": image.header_version,
            "page_size": image.page_size,
            "cmdline": image.cmdline,
            "name": image.name,
            "kernel_addr": image.kernel_addr,
            "ramdisk_addr": image.ramdisk_addr,
            "tags_addr": image.tags_addr,
            "dtb_addr": image.dtb_addr,
        }
    else:
        image = parse_boot(data)
        _write(out / "kernel", image.kernel)
        _write(out / "ramdisk", image.ramdisk)
        if image.signature:
            _write(out / "signature", image.signature)
        meta = {
            "kind": "boot",
            "header_version": image.header_version,
            "page_size": image.page_size,
            "cmdline": image.cmdline,
            "os_version": image.os_version,
        }

    (out / "header.json").write_text(json.dumps(meta, indent=2) + "\n")
    print(f"wrote {out / 'header.json'}")
    return 0


def _boot_pack(args: argparse.Namespace) -> int:
    out = Path(args.out)

    if args.vendor_boot:
        image = VendorBootImage(
            header_version=args.header_version,
            page_size=args.page_size,
            cmdline=args.cmdline or "",
            name=args.name or "",
            vendor_ramdisk=Path(args.vendor_ramdisk).read_bytes() if args.vendor_ramdisk else b"",
            dtb=Path(args.dtb).read_bytes() if args.dtb else b"",
            bootconfig=Path(args.bootconfig).read_bytes() if args.bootconfig else b"",
            kernel_addr=args.kernel_addr,
            ramdisk_addr=args.ramdisk_addr,
            tags_addr=args.tags_addr,
            dtb_addr=args.dtb_addr,
        )
        for spec in args.fragment or []:
            name, path = spec.split("=", 1)
            image.fragments.append(
                VendorRamdiskFragment(name=name, ramdisk_type=args.fragment_type, data=Path(path).read_bytes())
            )
    else:
        image = BootImage(
            header_version=args.header_version,
            page_size=args.page_size,
            kernel=Path(args.kernel).read_bytes() if args.kernel else b"",
            ramdisk=Path(args.ramdisk).read_bytes() if args.ramdisk else b"",
            cmdline=args.cmdline or "",
            os_version=args.os_version,
            signature=Path(args.signature).read_bytes() if args.signature else b"",
        )
    try:
        data = image.pack()
    except ValueError as exc:
        print(f"kblctl: {exc}", file=sys.stderr)
        return 1
    _write(out, data)
    return 0


def _kbl_pack_boot(args: argparse.Namespace) -> int:
    """Assemble the KBL boot.img kernel payload (BootShim + EDK2 FD)."""
    if not args.fd:
        print(
            "kblctl: --fd is required: the a52sxq EDK2 firmware build is not "
            "available yet (docs/PLAN.md M0/M2)",
            file=sys.stderr,
        )
        return 2
    payload = Path(args.shim).read_bytes() + Path(args.fd).read_bytes()
    work = Path(args.work or "out/kbl-pack")
    work.mkdir(parents=True, exist_ok=True)
    kernel = work / "kbl-kernel.bin"
    kernel.write_bytes(payload)

    image = BootImage(
        header_version=args.header_version,
        kernel=payload,
        ramdisk=Path(args.resources).read_bytes() if args.resources else b"",
        cmdline=args.cmdline or "",
    )
    data = bytearray(image.pack())
    if args.samsung_trailer:
        # Samsung's bootloader expects this marker after the ramdisk.
        data += b"SEANDROIDENFORCE"
    if args.pad_to_max and args.max_size:
        if len(data) > args.max_size:
            print(
                f"kblctl: boot.img is {len(data)} B, larger than the limit {args.max_size} B",
                file=sys.stderr,
            )
            return 1
        data += b"\0" * (args.max_size - len(data))
    if args.max_size and len(data) > args.max_size:
        print(
            f"kblctl: boot.img is {len(data)} B, larger than the limit {args.max_size} B",
            file=sys.stderr,
        )
        return 1
    _write(Path(args.out), bytes(data))
    return 0


_INSTALLER_SCRIPT = r"""#!/sbin/sh
# KBL-UEFI installer - runs inside TWRP (KBL Recovery recommended).
# Writes the KBL boot image to the REAL boot partition and backs up the
# stock one into the KBL Store. The store must already be set up.

OUTFD=$2
ZIPFILE=$3

ui_print() { echo "ui_print $1" >&$OUTFD; }

STOCK=${KBL_STOCK_BYNAME:-/run/kbl/stock/by-name}
if [ ! -e "$STOCK/boot" ]; then
  STOCK=/dev/block/bootdevice/by-name
fi
BOOT_TMP=${KBL_BOOT_TMP:-/sdcard/KBL_tmp}

ui_print "KBL-UEFI installer @KBL_VERSION@"
ui_print "device check: @KBL_DEVICE@"

if [ ! -e "$STOCK/boot" ]; then
  ui_print "ERROR: boot partition not found"
  exit 1
fi

BOOTIMG=$(mktemp -d)/boot.img
unzip -o "$ZIPFILE" kbl/boot.img -d "$(dirname "$BOOTIMG")" >/dev/null || {
  ui_print "ERROR: kbl/boot.img missing from the zip"
  exit 1
}

# Keep the pre-KBL boot image. It is imported into the stock OS slot when
# userdata is turned into the KBL Store.
if [ -d /sdcard ] && [ -w /sdcard ]; then
  mkdir -p "$BOOT_TMP"
  if [ ! -f "$BOOT_TMP/boot.img" ]; then
    ui_print "backing up boot.img to $BOOT_TMP/boot.img"
    dd if="$STOCK/boot" of="$BOOT_TMP/boot.img" bs=1M || exit 1
    sync
  else
    ui_print "keeping existing backup $BOOT_TMP/boot.img"
  fi
else
  ui_print "ERROR: /sdcard is not writable - refusing to flash without a boot backup"
  exit 1
fi

BOOT_SIZE=$(blockdev --getsize64 "$STOCK/boot")
IMG_SIZE=$(stat -c %s "$BOOTIMG")
ui_print "boot partition: $BOOT_SIZE bytes, image: $IMG_SIZE bytes"
if [ "$IMG_SIZE" -gt "$BOOT_SIZE" ]; then
  ui_print "ERROR: KBL boot image does not fit on this device"
  exit 1
fi

ui_print "writing KBL to the boot partition"
dd if="$BOOTIMG" of="$STOCK/boot" bs=1M conv=fsync || exit 1
sync
ui_print "done. Reboot to KBL. The stock boot image is in $BOOT_TMP."
"""

_UPDATER_SCRIPT = """# KBL-UEFI installer
# The real work happens in update-binary (a shell script).
"""


def _kbl_installer(args: argparse.Namespace) -> int:
    """Create a TWRP-flashable KBL installer zip."""
    boot = Path(args.boot_img)
    if not boot.is_file():
        print(f"kblctl: missing boot image {boot}", file=sys.stderr)
        return 1
    data = boot.read_bytes()
    info = probe(data)
    if info.kind != "boot":
        print("kblctl: installer boot image must be a boot image", file=sys.stderr)
        return 1

    script = (
        _INSTALLER_SCRIPT.replace("@KBL_VERSION@", args.version)
        .replace("@KBL_DEVICE@", args.device)
    )
    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as archive:
        entry = zipfile.ZipInfo("META-INF/com/google/android/update-binary")
        entry.external_attr = 0o100755 << 16
        archive.writestr(entry, script)
        archive.writestr("META-INF/com/google/android/updater-script", _UPDATER_SCRIPT)
        archive.writestr("kbl/boot.img", data)
        archive.writestr("kbl/VERSION", args.version + "\n")
    print(f"wrote {out} ({out.stat().st_size} bytes, boot.img {len(data)} B)")
    return 0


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

    boot = sub.add_parser("boot", help="inspect and pack Android boot images")
    boot_sub = boot.add_subparsers(dest="boot_command", required=True)

    info = boot_sub.add_parser("info", help="print boot/vendor_boot header fields")
    info.add_argument("image")
    info.set_defaults(func=_boot_info)

    unpack = boot_sub.add_parser("unpack", help="extract kernel/ramdisk/dtb")
    unpack.add_argument("image")
    unpack.add_argument("-o", "--out", default="out/unpacked")
    unpack.set_defaults(func=_boot_unpack)

    pack = boot_sub.add_parser("pack", help="create a boot or vendor_boot image")
    pack.add_argument("-o", "--out", required=True)
    pack.add_argument("--header-version", type=int, default=3, choices=(3, 4))
    pack.add_argument("--page-size", type=int, default=BOOT_PAGE_SIZE)
    pack.add_argument("--kernel")
    pack.add_argument("--ramdisk")
    pack.add_argument("--signature")
    pack.add_argument("--cmdline", default="")
    pack.add_argument("--os-version", type=int, default=0)
    pack.add_argument("--vendor-boot", action="store_true")
    pack.add_argument("--vendor-ramdisk")
    pack.add_argument("--dtb")
    pack.add_argument("--bootconfig")
    pack.add_argument("--name", default="")
    pack.add_argument("--fragment", action="append", metavar="NAME=RAMDISK")
    pack.add_argument("--fragment-type", type=int, default=1)
    pack.add_argument("--kernel-addr", type=int, default=0)
    pack.add_argument("--ramdisk-addr", type=int, default=0)
    pack.add_argument("--tags-addr", type=int, default=0)
    pack.add_argument("--dtb-addr", type=int, default=0)
    pack.set_defaults(func=_boot_pack)

    kbl = sub.add_parser("kbl", help="KBL boot image and installer")
    kbl_sub = kbl.add_subparsers(dest="kbl_command", required=True)

    pack_boot = kbl_sub.add_parser("pack-boot", help="assemble the KBL boot.img")
    pack_boot.add_argument("--shim", required=True, help="BootShim.bin")
    pack_boot.add_argument("--fd", help="EDK2 firmware volume (a52sxq platform)")
    pack_boot.add_argument("--resources", help="KBL resource ramdisk")
    pack_boot.add_argument("--cmdline", default="")
    pack_boot.add_argument("--header-version", type=int, default=3, choices=(3, 4))
    pack_boot.add_argument("--max-size", type=int, help="fail if the image is larger")
    pack_boot.add_argument("--samsung-trailer", action="store_true", help="append SEANDROIDENFORCE")
    pack_boot.add_argument("--pad-to-max", action="store_true", help="pad the image to --max-size")
    pack_boot.add_argument("--work")
    pack_boot.add_argument("-o", "--out", required=True)
    pack_boot.set_defaults(func=_kbl_pack_boot)

    installer = kbl_sub.add_parser("installer", help="create a TWRP-flashable installer zip")
    installer.add_argument("--boot-img", required=True)
    installer.add_argument("--device", default="a52sxq")
    installer.add_argument("--version", default=__version__)
    installer.add_argument("-o", "--out", default="out/kbl-installer.zip")
    installer.set_defaults(func=_kbl_installer)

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
