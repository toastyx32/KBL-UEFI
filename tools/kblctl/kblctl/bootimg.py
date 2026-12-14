# SPDX-License-Identifier: GPL-3.0-or-later
"""Android boot image / vendor_boot parsing and packing.

Supports boot header v3/v4 and vendor_boot v3/v4 (v2 boot images are parsed
only for their header fields).

References:
  - system/tools/mkbootimg/include/bootimg/bootimg.h (AOSP)
  - https://source.android.com/docs/core/architecture/bootloader/boot-image-header
  - https://source.android.com/docs/core/architecture/partitions/vendor-boot-partitions
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field

BOOT_MAGIC = b"ANDROID!"
VENDOR_BOOT_MAGIC = b"VNDRBOOT"
BOOT_PAGE_SIZE = 4096
BOOT_ARGS_SIZE = 1536
VENDOR_ARGS_SIZE = 2048
VENDOR_NAME_SIZE = 16
VENDOR_RAMDISK_NAME_SIZE = 32

# header_version is at byte offset 40 in boot_img_hdr v0..v4.
_HDR_VERSION_OFF = 40


@dataclass(frozen=True)
class ImageInfo:
    kind: str  # "boot" or "vendor_boot"
    header_version: int
    kernel_size: int | None
    ramdisk_size: int | None
    page_size: int


@dataclass
class BootImage:
    header_version: int
    page_size: int = BOOT_PAGE_SIZE
    kernel: bytes = b""
    ramdisk: bytes = b""
    cmdline: str = ""
    os_version: int = 0
    signature: bytes = b""

    @property
    def total_size(self) -> int:
        return self.pack().__len__()

    def pack(self) -> bytes:
        if self.header_version not in (3, 4):
            raise ValueError("only boot header v3/v4 can be packed")
        header = bytearray(BOOT_PAGE_SIZE)
        header[0:8] = BOOT_MAGIC
        struct.pack_into("<I", header, 8, len(self.kernel))
        struct.pack_into("<I", header, 12, len(self.ramdisk))
        struct.pack_into("<I", header, 16, self.os_version)
        header_size = 1584 if self.header_version == 4 else 1580
        struct.pack_into("<I", header, 20, header_size)
        struct.pack_into("<I", header, 40, self.header_version)
        cmdline = self.cmdline.encode()[: BOOT_ARGS_SIZE - 1]
        header[44 : 44 + len(cmdline)] = cmdline
        out = bytearray(header)
        out += _pad(self.kernel, BOOT_PAGE_SIZE)
        out += _pad(self.ramdisk, BOOT_PAGE_SIZE)
        if self.header_version == 4:
            struct.pack_into("<I", header, 1580, len(self.signature))
            out[0:BOOT_PAGE_SIZE] = header
            out += _pad(self.signature, BOOT_PAGE_SIZE)
        return bytes(out)


@dataclass
class VendorRamdiskFragment:
    name: str
    ramdisk_type: int
    data: bytes


@dataclass
class VendorBootImage:
    header_version: int
    page_size: int = BOOT_PAGE_SIZE
    kernel_addr: int = 0
    ramdisk_addr: int = 0
    tags_addr: int = 0
    dtb_addr: int = 0
    name: str = ""
    cmdline: str = ""
    vendor_ramdisk: bytes = b""
    dtb: bytes = b""
    bootconfig: bytes = b""
    fragments: list[VendorRamdiskFragment] = field(default_factory=list)

    def _fragments_blob(self) -> tuple[bytes, bytes]:
        if not self.fragments:
            return b"", b""
        table = bytearray()
        blob = bytearray()
        base = len(self.vendor_ramdisk)
        for frag in self.fragments:
            table += struct.pack(
                "<III32s16I",
                len(frag.data),
                base + len(blob),  # offset inside the vendor ramdisk section
                frag.ramdisk_type,
                frag.name.encode()[:VENDOR_RAMDISK_NAME_SIZE].ljust(VENDOR_RAMDISK_NAME_SIZE, b"\0"),
                *([0] * 16),
            )
            blob += frag.data
        return bytes(table), bytes(blob)

    def pack(self) -> bytes:
        if self.header_version not in (3, 4):
            raise ValueError("only vendor_boot v3/v4 can be packed")
        page = self.page_size
        table, frag_blob = self._fragments_blob()
        ramdisk = self.vendor_ramdisk + frag_blob

        header = bytearray(2128 if self.header_version == 4 else 2112)
        header[0:8] = VENDOR_BOOT_MAGIC
        struct.pack_into("<I", header, 8, self.header_version)
        struct.pack_into("<I", header, 12, page)
        struct.pack_into("<I", header, 16, self.kernel_addr)
        struct.pack_into("<I", header, 20, self.ramdisk_addr)
        struct.pack_into("<I", header, 24, len(ramdisk))
        cmdline = self.cmdline.encode()[: VENDOR_ARGS_SIZE - 1]
        header[28 : 28 + len(cmdline)] = cmdline
        struct.pack_into("<I", header, 2076, self.tags_addr)
        name = self.name.encode()[: VENDOR_NAME_SIZE - 1]
        header[2080 : 2080 + len(name)] = name
        struct.pack_into("<I", header, 2096, len(header))
        struct.pack_into("<I", header, 2100, len(self.dtb))
        struct.pack_into("<Q", header, 2104, self.dtb_addr)
        if self.header_version == 4:
            struct.pack_into("<I", header, 2112, len(table))
            struct.pack_into("<I", header, 2116, len(self.fragments))
            struct.pack_into("<I", header, 2120, 108 if self.fragments else 0)
            struct.pack_into("<I", header, 2124, len(self.bootconfig))

        out = bytearray(_pad(bytes(header), page))
        out += _pad(ramdisk, page)
        out += _pad(self.dtb, page)
        if self.header_version == 4:
            out += _pad(table, page)
            out += _pad(self.bootconfig, page)
        return bytes(out)


def _pad(data: bytes, page: int) -> bytes:
    if len(data) % page == 0:
        return data
    return data + b"\0" * (page - len(data) % page)


def _u32(data: bytes, off: int) -> int:
    return struct.unpack_from("<I", data, off)[0]


def _u64(data: bytes, off: int) -> int:
    return struct.unpack_from("<Q", data, off)[0]


def _cstr(data: bytes, off: int, size: int) -> str:
    raw = data[off : off + size]
    return raw.split(b"\0", 1)[0].decode(errors="replace")


def probe(data: bytes) -> ImageInfo:
    """Parse the header of an Android boot or vendor_boot image."""
    if len(data) < 44:
        raise ValueError("image is too small to contain a boot header")

    if data[:8] == BOOT_MAGIC:
        version = _u32(data, _HDR_VERSION_OFF)
        if version >= 3:
            return ImageInfo("boot", version, _u32(data, 8), _u32(data, 12), BOOT_PAGE_SIZE)
        page_size = _u32(data, 36)
        if page_size == 0:
            raise ValueError("boot header has page_size 0")
        return ImageInfo("boot", version, _u32(data, 8), _u32(data, 16), page_size)

    if data[:8] == VENDOR_BOOT_MAGIC:
        return ImageInfo("vendor_boot", _u32(data, 8), None, _u32(data, 24), _u32(data, 12))

    raise ValueError("not an Android boot or vendor_boot image")


def parse_boot(data: bytes) -> BootImage:
    """Parse a boot image (v3/v4 payloads; v0-v2 header fields only)."""
    info = probe(data)
    if info.kind != "boot":
        raise ValueError("not a boot image")
    image = BootImage(header_version=info.header_version, page_size=info.page_size)
    image.cmdline = _cstr(data, 44, BOOT_ARGS_SIZE)
    if info.header_version < 3:
        # v0-v2: header | kernel | ramdisk | second | ...
        page = info.page_size
        offset = page
        image.kernel = data[offset : offset + (info.kernel_size or 0)]
        offset += _pad_len(info.kernel_size or 0, page)
        image.ramdisk = data[offset : offset + (info.ramdisk_size or 0)]
        return image

    page = BOOT_PAGE_SIZE
    offset = page
    image.kernel = data[offset : offset + (info.kernel_size or 0)]
    offset += _pad_len(info.kernel_size or 0, page)
    image.ramdisk = data[offset : offset + (info.ramdisk_size or 0)]
    offset += _pad_len(info.ramdisk_size or 0, page)
    image.os_version = _u32(data, 16)
    if info.header_version == 4:
        image.signature = data[offset : offset + _u32(data, 1580)]
    return image


def parse_vendor_boot(data: bytes) -> VendorBootImage:
    """Parse a vendor_boot image (v3/v4)."""
    info = probe(data)
    if info.kind != "vendor_boot":
        raise ValueError("not a vendor_boot image")
    if info.header_version not in (3, 4):
        raise ValueError(f"unsupported vendor_boot header v{info.header_version}")

    page = info.page_size
    image = VendorBootImage(header_version=info.header_version, page_size=page)
    image.kernel_addr = _u32(data, 16)
    image.ramdisk_addr = _u32(data, 20)
    image.cmdline = _cstr(data, 28, VENDOR_ARGS_SIZE)
    image.tags_addr = _u32(data, 2076)
    image.name = _cstr(data, 2080, VENDOR_NAME_SIZE)

    header_size = 2128 if info.header_version == 4 else 2112
    ramdisk_offset = _pad_len(header_size, page)
    offset = ramdisk_offset

    ramdisk_size = _u32(data, 24)
    ramdisk_section = data[offset : offset + ramdisk_size]
    offset += _pad_len(ramdisk_size, page)

    dtb_size = _u32(data, 2100)
    image.dtb = data[offset : offset + dtb_size]
    offset += _pad_len(dtb_size, page)

    table_size = 0
    entries = 0
    entry_size = 0
    bootconfig_size = 0
    base_len = len(ramdisk_section)
    if info.header_version == 4:
        table_size = _u32(data, 2112)
        entries = _u32(data, 2116)
        entry_size = _u32(data, 2120)
        bootconfig_size = _u32(data, 2124)
        for index in range(entries):
            entry = data[offset + index * entry_size : offset + (index + 1) * entry_size]
            frag_size, frag_offset, frag_type = struct.unpack_from("<III", entry, 0)
            name = entry[12:44].split(b"\0", 1)[0].decode(errors="replace")
            image.fragments.append(
                VendorRamdiskFragment(
                    name=name,
                    ramdisk_type=frag_type,
                    data=ramdisk_section[frag_offset : frag_offset + frag_size],
                )
            )
            # The header size covers base ramdisk + fragments; the base part
            # ends where the first fragment starts.
            base_len = min(base_len, frag_offset)

    image.vendor_ramdisk = ramdisk_section[:base_len]
    if info.header_version == 4:
        offset += _pad_len(table_size, page)
        image.bootconfig = data[offset : offset + bootconfig_size]

    return image


def _pad_len(size: int, page: int) -> int:
    return (size + page - 1) // page * page
