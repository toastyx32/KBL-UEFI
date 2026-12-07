/** @file
  Android boot image (v3/v4) and vendor_boot (v3/v4) parsing.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/KblBootImage.h>

STATIC
UINT32
KblReadLe32 (
  IN CONST UINT8  *Ptr
  )
{
  UINT32  Value;

  CopyMem (&Value, Ptr, sizeof (Value));
  return Value;
}

STATIC
UINT64
KblReadLe64 (
  IN CONST UINT8  *Ptr
  )
{
  UINT64  Value;

  CopyMem (&Value, Ptr, sizeof (Value));
  return Value;
}

STATIC
VOID
KblCopyAscii (
  OUT CHAR8       *Dest,
  IN  UINTN       DestSize,
  IN  CONST UINT8 *Src,
  IN  UINTN       SrcSize
  )
{
  UINTN  Index;

  if (DestSize == 0) {
    return;
  }

  for (Index = 0; Index < SrcSize && Index + 1 < DestSize; Index++) {
    Dest[Index] = (CHAR8)Src[Index];
  }
  Dest[Index] = '\0';
}

EFI_STATUS
KblBootImageParseHeader (
  IN  CONST VOID     *Data,
  IN  UINTN          DataSize,
  OUT KBL_BOOT_IMAGE *Image
  )
{
  CONST UINT8  *Buf;
  UINT32       Version;

  if (Data == NULL || Image == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (DataSize < 44) {
    return EFI_INVALID_PARAMETER;
  }

  Buf = (CONST UINT8 *)Data;
  if (CompareMem (Buf, KBL_BOOT_MAGIC, KBL_BOOT_MAGIC_LEN) != 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  ZeroMem (Image, sizeof (*Image));
  Version = KblReadLe32 (Buf + 40);
  Image->HeaderVersion = Version;
  if (Version < 3 || Version > 4) {
    return EFI_UNSUPPORTED;
  }
  if (DataSize < (Version == 4 ? KBL_BOOT_HEADER_V4_SIZE : KBL_BOOT_HEADER_V3_SIZE)) {
    return EFI_INVALID_PARAMETER;
  }

  Image->KernelSize  = KblReadLe32 (Buf + 8);
  Image->RamdiskSize = KblReadLe32 (Buf + 12);
  Image->OsVersion   = KblReadLe32 (Buf + 16);
  Image->HeaderSize  = KblReadLe32 (Buf + 20);
  Image->PageSize    = KBL_BOOT_PAGE_SIZE;
  KblCopyAscii (Image->Cmdline, sizeof (Image->Cmdline), Buf + 44, KBL_BOOT_ARGS_SIZE);
  if (Version == 4) {
    Image->SignatureSize = KblReadLe32 (Buf + 1580);
  }

  return EFI_SUCCESS;
}

EFI_STATUS
KblBootImageParse (
  IN  CONST VOID     *Data,
  IN  UINTN          DataSize,
  OUT KBL_BOOT_IMAGE *Image
  )
{
  EFI_STATUS  Status;
  CONST UINT8 *Buf;
  UINTN       Offset;

  Status = KblBootImageParseHeader (Data, DataSize, Image);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Buf    = (CONST UINT8 *)Data;
  Offset = KBL_BOOT_PAGE_SIZE;

  if (Image->KernelSize > DataSize - Offset) {
    return EFI_BUFFER_TOO_SMALL;
  }
  Image->Kernel = Buf + Offset;
  Offset += ALIGN_VALUE (Image->KernelSize, KBL_BOOT_PAGE_SIZE);

  if (Image->RamdiskSize > DataSize - Offset) {
    return EFI_BUFFER_TOO_SMALL;
  }
  Image->Ramdisk = Buf + Offset;
  Offset += ALIGN_VALUE (Image->RamdiskSize, KBL_BOOT_PAGE_SIZE);

  if (Image->HeaderVersion == 4 && Image->SignatureSize != 0) {
    if (Image->SignatureSize > DataSize - Offset) {
      return EFI_BUFFER_TOO_SMALL;
    }
    Image->Signature = Buf + Offset;
    Offset += ALIGN_VALUE (Image->SignatureSize, KBL_BOOT_PAGE_SIZE);
  }

  Image->TotalSize = Offset;
  return EFI_SUCCESS;
}

EFI_STATUS
KblVendorBootParse (
  IN  CONST VOID              *Data,
  IN  UINTN                   DataSize,
  OUT KBL_VENDOR_BOOT_IMAGE   *Image
  )
{
  CONST UINT8 *Buf;
  UINT32      Version;
  UINT32      HeaderBytes;
  UINTN       Offset;
  UINT32      Index;

  if (Data == NULL || Image == NULL || DataSize < 12) {
    return EFI_INVALID_PARAMETER;
  }

  Buf = (CONST UINT8 *)Data;
  if (CompareMem (Buf, KBL_VENDOR_BOOT_MAGIC, KBL_BOOT_MAGIC_LEN) != 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  ZeroMem (Image, sizeof (*Image));
  Version = KblReadLe32 (Buf + 8);
  Image->HeaderVersion = Version;
  if (Version < 3 || Version > 4) {
    return EFI_UNSUPPORTED;
  }
  if (DataSize < (Version == 4 ? KBL_VENDOR_HEADER_V4_SIZE : KBL_VENDOR_HEADER_V3_SIZE)) {
    return EFI_INVALID_PARAMETER;
  }

  Image->PageSize            = KblReadLe32 (Buf + 12);
  Image->VendorRamdiskSize   = KblReadLe32 (Buf + 24);
  Image->DtbSize             = KblReadLe32 (Buf + 2100);
  Image->DtbAddr             = KblReadLe64 (Buf + 2104);
  KblCopyAscii (Image->Cmdline, sizeof (Image->Cmdline), Buf + 28, KBL_VENDOR_ARGS_SIZE);
  KblCopyAscii (Image->Name, sizeof (Image->Name), Buf + 2080, KBL_VENDOR_NAME_SIZE);

  if (Image->PageSize == 0 || (Image->PageSize & (Image->PageSize - 1)) != 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  HeaderBytes = (UINT32)ALIGN_VALUE (
                         Version == 4 ? KBL_VENDOR_HEADER_V4_SIZE : KBL_VENDOR_HEADER_V3_SIZE,
                         Image->PageSize
                         );
  Offset = HeaderBytes;

  if (Image->VendorRamdiskSize > DataSize - Offset) {
    return EFI_BUFFER_TOO_SMALL;
  }
  Image->VendorRamdisk = Buf + Offset;
  Offset += ALIGN_VALUE (Image->VendorRamdiskSize, Image->PageSize);

  if (Image->DtbSize > DataSize - Offset) {
    return EFI_BUFFER_TOO_SMALL;
  }
  Image->Dtb = Buf + Offset;
  Offset += ALIGN_VALUE (Image->DtbSize, Image->PageSize);

  if (Version == 4) {
    Image->VendorRamdiskTableSize = KblReadLe32 (Buf + 2112);
    Image->VendorRamdiskEntryNum  = KblReadLe32 (Buf + 2116);
    Image->VendorRamdiskEntrySize = KblReadLe32 (Buf + 2120);
    Image->BootconfigSize        = KblReadLe32 (Buf + 2124);

    if (Image->VendorRamdiskTableSize > DataSize - Offset) {
      return EFI_BUFFER_TOO_SMALL;
    }

    if (Image->VendorRamdiskEntrySize >= 44) {
      for (Index = 0;
           Index < Image->VendorRamdiskEntryNum && Index < KBL_MAX_VENDOR_FRAGMENTS;
           Index++)
      {
        CONST UINT8 *Entry = Buf + Offset + Index * Image->VendorRamdiskEntrySize;

        if ((UINTN)(Entry - Buf) + Image->VendorRamdiskEntrySize > DataSize) {
          break;
        }
        Image->Fragments[Index].Size   = KblReadLe32 (Entry + 0);
        Image->Fragments[Index].Offset = KblReadLe32 (Entry + 4);
        Image->Fragments[Index].Type   = KblReadLe32 (Entry + 8);
        KblCopyAscii (
          Image->Fragments[Index].Name,
          sizeof (Image->Fragments[Index].Name),
          Entry + 12,
          KBL_VENDOR_RAMDISK_NAME_SIZE
          );
        Image->FragmentCount++;
      }
    }
    Offset += ALIGN_VALUE (Image->VendorRamdiskTableSize, Image->PageSize);

    if (Image->BootconfigSize > DataSize - Offset) {
      return EFI_BUFFER_TOO_SMALL;
    }
    if (Image->BootconfigSize != 0) {
      Image->Bootconfig = Buf + Offset;
    }
    Offset += ALIGN_VALUE (Image->BootconfigSize, Image->PageSize);
  }

  Image->TotalSize = Offset;
  return EFI_SUCCESS;
}
