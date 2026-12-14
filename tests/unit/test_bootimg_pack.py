# SPDX-License-Identifier: GPL-3.0-or-later
"""Round-trip tests for boot image / vendor_boot packing."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "kblctl"))

from kblctl.bootimg import (  # noqa: E402
    BootImage,
    VendorBootImage,
    VendorRamdiskFragment,
    parse_boot,
    parse_vendor_boot,
    probe,
)


class BootPackTest(unittest.TestCase):
    def test_boot_v3_roundtrip(self) -> None:
        image = BootImage(header_version=3, kernel=b"K" * 5000, ramdisk=b"R" * 3000, cmdline="a=b c=d")
        data = image.pack()
        self.assertEqual(len(data) % 4096, 0)
        info = probe(data)
        self.assertEqual((info.kind, info.header_version, info.kernel_size, info.ramdisk_size), ("boot", 3, 5000, 3000))
        parsed = parse_boot(data)
        self.assertEqual(parsed.kernel, b"K" * 5000)
        self.assertEqual(parsed.ramdisk, b"R" * 3000)
        self.assertEqual(parsed.cmdline, "a=b c=d")

    def test_boot_v4_signature(self) -> None:
        image = BootImage(header_version=4, kernel=b"K" * 100, ramdisk=b"R" * 100, signature=b"S" * 3000)
        parsed = parse_boot(image.pack())
        self.assertEqual(parsed.header_version, 4)
        self.assertEqual(parsed.signature, b"S" * 3000)

    def test_vendor_boot_v4_fragments(self) -> None:
        image = VendorBootImage(
            header_version=4,
            vendor_ramdisk=b"V" * 1000,
            dtb=b"D" * 2048,
            cmdline="console=ttyAMA0",
            name="kbl-qemu",
            bootconfig=b"androidboot.foo=bar\n",
            fragments=[
                VendorRamdiskFragment("platform", 1, b"P" * 512),
                VendorRamdiskFragment("recovery", 2, b"Q" * 256),
            ],
        )
        data = image.pack()
        parsed = parse_vendor_boot(data)
        self.assertEqual(parsed.vendor_ramdisk, b"V" * 1000)
        self.assertEqual(parsed.dtb, b"D" * 2048)
        self.assertEqual(parsed.cmdline, "console=ttyAMA0")
        self.assertEqual(parsed.name, "kbl-qemu")
        self.assertEqual(parsed.bootconfig, b"androidboot.foo=bar\n")
        self.assertEqual([f.name for f in parsed.fragments], ["platform", "recovery"])
        self.assertEqual(parsed.fragments[0].data, b"P" * 512)
        self.assertEqual(parsed.fragments[1].data, b"Q" * 256)

    def test_vendor_boot_v3_roundtrip(self) -> None:
        image = VendorBootImage(header_version=3, vendor_ramdisk=b"V" * 300, dtb=b"D" * 100)
        parsed = parse_vendor_boot(image.pack())
        self.assertEqual(parsed.vendor_ramdisk, b"V" * 300)
        self.assertEqual(parsed.dtb, b"D" * 100)


if __name__ == "__main__":
    unittest.main()
