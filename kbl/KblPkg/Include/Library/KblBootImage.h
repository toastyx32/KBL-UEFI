/** @file
  Android boot image (v3/v4) and vendor_boot (v3/v4) parsing.

  Layout reference:
    https://source.android.com/docs/core/architecture/bootloader/boot-image-header
    https://source.android.com/docs/core/architecture/partitions/vendor-boot-partitions
    system/tools/mkbootimg/include/bootimg/bootimg.h (AOSP)

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_BOOT_IMAGE_H_
#define KBL_BOOT_IMAGE_H_

#include <Uefi.h>

#define KBL_BOOT_MAGIC          "ANDROID!"
#define KBL_VENDOR_BOOT_MAGIC   "VNDRBOOT"
#define KBL_BOOT_MAGIC_LEN      8
#define KBL_BOOT_PAGE_SIZE      4096
#define KBL_BOOT_ARGS_SIZE      1536
#define KBL_VENDOR_ARGS_SIZE    2048
#define KBL_VENDOR_NAME_SIZE    16
#define KBL_VENDOR_RAMDISK_NAME_SIZE 32
#define KBL_MAX_VENDOR_FRAGMENTS    16

// boot_img_hdr_v3 is 1580 bytes; v4 adds signature_size (1584).
#define KBL_BOOT_HEADER_V3_SIZE  1580
#define KBL_BOOT_HEADER_V4_SIZE  1584

// vendor_boot_img_hdr_v3 is 2112 bytes; v4 adds 16 bytes.
#define KBL_VENDOR_HEADER_V3_SIZE 2112
#define KBL_VENDOR_HEADER_V4_SIZE 2128

typedef struct {
  UINT32    Size;
  UINT32    Offset;
  UINT32    Type;
  CHAR8     Name[KBL_VENDOR_RAMDISK_NAME_SIZE + 1];
} KBL_VENDOR_RAMDISK_FRAGMENT;

typedef struct {
  // Header fields
  UINT32    HeaderVersion;
  UINT32    PageSize;
  UINT32    KernelSize;
  UINT32    RamdiskSize;
  UINT32    OsVersion;
  UINT32    HeaderSize;
  UINT32    SignatureSize;
  CHAR8     Cmdline[KBL_BOOT_ARGS_SIZE + 1];

  // Payload views into the caller's buffer (NULL until fully parsed)
  CONST UINT8 *Kernel;
  CONST UINT8 *Ramdisk;
  CONST UINT8 *Signature;
  UINTN     TotalSize;
} KBL_BOOT_IMAGE;

typedef struct {
  UINT32    HeaderVersion;
  UINT32    PageSize;
  UINT32    VendorRamdiskSize;
  UINT32    DtbSize;
  UINT64    DtbAddr;
  UINT32    VendorRamdiskTableSize;
  UINT32    VendorRamdiskEntryNum;
  UINT32    VendorRamdiskEntrySize;
  UINT32    BootconfigSize;
  CHAR8     Cmdline[KBL_VENDOR_ARGS_SIZE + 1];
  CHAR8     Name[KBL_VENDOR_NAME_SIZE + 1];

  KBL_VENDOR_RAMDISK_FRAGMENT Fragments[KBL_MAX_VENDOR_FRAGMENTS];
  UINT32    FragmentCount;

  // Payload views into the caller's buffer (NULL until fully parsed)
  CONST UINT8 *VendorRamdisk;
  CONST UINT8 *Dtb;
  CONST UINT8 *Bootconfig;
  UINTN     TotalSize;
} KBL_VENDOR_BOOT_IMAGE;

/**
  Parse the boot image header only (kernel/ramdisk sizes, version, cmdline).
  Requires at least one page of data.

  @retval EFI_UNSUPPORTED  header version is not 3 or 4 (HeaderVersion is set).
**/
EFI_STATUS
KblBootImageParseHeader (
  IN  CONST VOID     *Data,
  IN  UINTN          DataSize,
  OUT KBL_BOOT_IMAGE *Image
  );

/**
  Parse a complete boot image and fill in the payload pointers.

  @retval EFI_BUFFER_TOO_SMALL  DataSize is smaller than the image described
                               by the header.
**/
EFI_STATUS
KblBootImageParse (
  IN  CONST VOID     *Data,
  IN  UINTN          DataSize,
  OUT KBL_BOOT_IMAGE *Image
  );

/**
  Parse a complete vendor_boot image (v3/v4).
**/
EFI_STATUS
KblVendorBootParse (
  IN  CONST VOID              *Data,
  IN  UINTN                   DataSize,
  OUT KBL_VENDOR_BOOT_IMAGE   *Image
  );

#endif // KBL_BOOT_IMAGE_H_
