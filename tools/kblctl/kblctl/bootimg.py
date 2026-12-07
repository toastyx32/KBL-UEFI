# SPDX-License-Identifier: GPL-3.0-or-later
"""Android boot image / vendor_boot header probing.

Only the self-describing header fields are parsed here; full unpack/repack
(with page alignment, ramdisk concatenation and sparse handling) comes later.

References:
  - system/tools/mkbootimg/include/bootimg/bootimg.h (AOSP)
  - https://source.android.com/docs/core/architecture/bootloader/boot-image-header
  - https://source.android.com/docs/core/architecture/partitions/vendor-boot-partitions
"""

from __future__ import annotations

import struct
from dataclasses import dataclass

BOOT_MAGIC = b"ANDROID!"
VENDOR_BOOT_MAGIC = b"VNDRBOOT"

# header_version is at byte offset 40 in boot_img_hdr v0..v4.
_HDR_VERSION_OFF = 40


@dataclass(frozen=True)
class ImageInfo:
    kind: str  # "boot" or "vendor_boot"
    header_version: int
    kernel_size: int | None
    ramdisk_size: int | None
    page_size: int


def _u32(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def probe(data: bytes) -> ImageInfo:
    """Parse the header of an Android boot or vendor_boot image.

    Raises ValueError if the data is not a recognised image or is truncated.
    """
    if len(data) < 44:
        raise ValueError("image is too small to contain a boot header")

    if data[:8] == BOOT_MAGIC:
        version = _u32(data, _HDR_VERSION_OFF)
        if version >= 3:
            # v3/v4: page size is fixed at 4096, kernel and ramdisk sizes follow magic.
            kernel_size = _u32(data, 8)
            ramdisk_size = _u32(data, 12)
            page_size = 4096
        else:
            # v0..v2: ramdisk_size is at 16 (kernel_addr sits at 12), page_size at 36.
            kernel_size = _u32(data, 8)
            ramdisk_size = _u32(data, 16)
            page_size = _u32(data, 36)
            if page_size == 0:
                raise ValueError("boot header has page_size 0")
        return ImageInfo("boot", version, kernel_size, ramdisk_size, page_size)

    if data[:8] == VENDOR_BOOT_MAGIC:
        version = _u32(data, 8)
        page_size = _u32(data, 12)
        ramdisk_size = _u32(data, 24)  # vendor_ramdisk_size; vendor_boot has no kernel
        return ImageInfo("vendor_boot", version, None, ramdisk_size, page_size)

    raise ValueError("not an Android boot or vendor_boot image")
