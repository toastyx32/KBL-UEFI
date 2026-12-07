# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for the boot image header probe."""

from __future__ import annotations

import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools" / "kblctl"))

from kblctl.bootimg import (  # noqa: E402
    BOOT_MAGIC,
    VENDOR_BOOT_MAGIC,
    probe,
)


def boot_v3() -> bytes:
    hdr = bytearray(4096)
    hdr[0:8] = BOOT_MAGIC
    struct.pack_into("<I", hdr, 8, 0x1000)   # kernel_size
    struct.pack_into("<I", hdr, 12, 0x2000)  # ramdisk_size
    struct.pack_into("<I", hdr, 16, 0)       # os_version
    struct.pack_into("<I", hdr, 20, 1580)    # header_size
    struct.pack_into("<I", hdr, 40, 3)       # header_version
    return bytes(hdr)


def boot_v0() -> bytes:
    hdr = bytearray(1632)
    hdr[0:8] = BOOT_MAGIC
    struct.pack_into("<I", hdr, 8, 0x3000)   # kernel_size
    struct.pack_into("<I", hdr, 12, 0x8000)  # kernel_addr
    struct.pack_into("<I", hdr, 16, 0x4000)  # ramdisk_size
    struct.pack_into("<I", hdr, 36, 2048)    # page_size
    struct.pack_into("<I", hdr, 40, 0)       # header_version
    return bytes(hdr)


def vendor_boot_v3() -> bytes:
    hdr = bytearray(2112)
    hdr[0:8] = VENDOR_BOOT_MAGIC
    struct.pack_into("<I", hdr, 8, 3)        # header_version
    struct.pack_into("<I", hdr, 12, 4096)    # page_size
    struct.pack_into("<I", hdr, 16, 0x8000)  # kernel_addr (not a size)
    struct.pack_into("<I", hdr, 24, 0x5000)  # vendor_ramdisk_size
    return bytes(hdr)


class ProbeTest(unittest.TestCase):
    def test_boot_v3(self) -> None:
        info = probe(boot_v3())
        self.assertEqual(info.kind, "boot")
        self.assertEqual(info.header_version, 3)
        self.assertEqual(info.page_size, 4096)
        self.assertEqual(info.kernel_size, 0x1000)
        self.assertEqual(info.ramdisk_size, 0x2000)

    def test_boot_v0_uses_legacy_offsets(self) -> None:
        info = probe(boot_v0())
        self.assertEqual(info.kind, "boot")
        self.assertEqual(info.header_version, 0)
        self.assertEqual(info.page_size, 2048)
        self.assertEqual(info.kernel_size, 0x3000)
        self.assertEqual(info.ramdisk_size, 0x4000)

    def test_vendor_boot(self) -> None:
        info = probe(vendor_boot_v3())
        self.assertEqual(info.kind, "vendor_boot")
        self.assertEqual(info.header_version, 3)
        self.assertEqual(info.page_size, 4096)
        self.assertIsNone(info.kernel_size)
        self.assertEqual(info.ramdisk_size, 0x5000)

    def test_bad_magic(self) -> None:
        with self.assertRaises(ValueError):
            probe(b"NOTABOOT" + b"\0" * 128)

    def test_truncated(self) -> None:
        with self.assertRaises(ValueError):
            probe(b"ANDROID!")


if __name__ == "__main__":
    unittest.main()
