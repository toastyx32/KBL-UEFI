/** @file
  KBL Recovery resources (bundled TWRP kernel + ramdisk).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/FdtLib.h>
#include <Library/KblLinuxLoader.h>
#include <Library/KblResources.h>

// MdeModulePkg's LZMA decompressor is a NULL library class with no public
// header; these are its entry points.
RETURN_STATUS
EFIAPI
LzmaUefiDecompressGetInfo (
  IN  CONST VOID  *Source,
  IN  UINT32      SourceSize,
  OUT UINT32      *DestinationSize,
  OUT UINT32      *ScratchSize
  );

RETURN_STATUS
EFIAPI
LzmaUefiDecompress (
  IN CONST VOID  *Source,
  IN UINTN       SourceSize,
  IN OUT VOID    *Destination,
  IN OUT VOID    *Scratch
  );

#define CPIO_NEWC_MAGIC  "070701"
#define CPIO_HEADER_SIZE 110

STATIC
UINT32
KblCpioHex (
  IN CONST UINT8  *Ptr
  )
{
  UINT32  Value;
  UINTN   Index;

  Value = 0;
  for (Index = 0; Index < 8; Index++) {
    UINT8  Digit;
    UINT8  Char;

    Char = Ptr[Index];
    if (Char >= '0' && Char <= '9') {
      Digit = Char - '0';
    } else if (Char >= 'a' && Char <= 'f') {
      Digit = Char - 'a' + 10;
    } else if (Char >= 'A' && Char <= 'F') {
      Digit = Char - 'A' + 10;
    } else {
      return 0;
    }
    Value = (Value << 4) | Digit;
  }
  return Value;
}

STATIC
UINTN
KblCpioAlign (
  IN UINTN  Value
  )
{
  return (Value + 3) & ~(UINTN)3;
}

STATIC
EFI_STATUS
KblCpioFind (
  IN  CONST UINT8  *Archive,
  IN  UINTN        ArchiveSize,
  IN  CONST CHAR8  *Name,
  OUT CONST UINT8  **Data,
  OUT UINTN        *Size
  )
{
  UINTN  Offset;

  Offset = 0;
  *Data  = NULL;
  *Size  = 0;

  while (Offset + CPIO_HEADER_SIZE <= ArchiveSize) {
    CONST UINT8  *Header;
    UINT32       FileSize;
    UINT32       NameSize;
    UINT32       RawNameSize;
    CONST CHAR8  *EntryName;
    UINTN        DataOffset;
    UINTN        Index;

    Header = Archive + Offset;
    if (CompareMem (Header, CPIO_NEWC_MAGIC, 6) != 0) {
      return EFI_VOLUME_CORRUPTED;
    }
    FileSize    = KblCpioHex (Header + 6 + 8 * 6);
    NameSize    = KblCpioHex (Header + 6 + 8 * 11);
    RawNameSize = NameSize;
    EntryName   = (CONST CHAR8 *)(Header + CPIO_HEADER_SIZE);
    if (NameSize == 0 || Offset + CPIO_HEADER_SIZE + NameSize > ArchiveSize) {
      return EFI_VOLUME_CORRUPTED;
    }
    // cpio -o from "find ." produces "./name".
    if (NameSize >= 3 && EntryName[0] == '.' && EntryName[1] == '/') {
      EntryName += 2;
      NameSize  -= 2;
    }

    DataOffset = Offset + KblCpioAlign (CPIO_HEADER_SIZE + RawNameSize);
    if (DataOffset + FileSize > ArchiveSize) {
      return EFI_VOLUME_CORRUPTED;
    }

    // Compare without the trailing NUL.
    if (AsciiStrLen (Name) + 1 == NameSize) {
      for (Index = 0; Index < NameSize - 1; Index++) {
        if (EntryName[Index] != Name[Index]) {
          break;
        }
      }
      if (Index == NameSize - 1) {
        *Data = Archive + DataOffset;
        *Size = FileSize;
        return EFI_SUCCESS;
      }
    }

    if (AsciiStrCmp (EntryName, "TRAILER!!!") == 0) {
      break;
    }
    Offset = DataOffset + KblCpioAlign (FileSize);
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
KblGetRamdiskFromDtb (
  OUT CONST UINT8  **Data,
  OUT UINTN        *Size
  )
{
  EFI_STATUS    Status;
  CONST VOID    *Fdt;
  UINTN         FdtSize;
  INT32         Node;
  CONST UINT8   *Prop;
  INT32         Length;
  UINT64        Start;
  UINT64        End;

  Status = KblLinuxGetFirmwareDtb (&Fdt, &FdtSize);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Node = FdtPathOffset (Fdt, "/chosen");
  if (Node < 0) {
    return EFI_NOT_FOUND;
  }

  Prop = FdtGetProp (Fdt, Node, "linux,initrd-start", &Length);
  if (Prop == NULL || (Length != 4 && Length != 8)) {
    return EFI_NOT_FOUND;
  }
  Start = (Length == 8) ? SwapBytes64 (*(CONST UINT64 *)Prop) : SwapBytes32 (*(CONST UINT32 *)Prop);

  Prop = FdtGetProp (Fdt, Node, "linux,initrd-end", &Length);
  if (Prop == NULL || (Length != 4 && Length != 8)) {
    return EFI_NOT_FOUND;
  }
  End = (Length == 8) ? SwapBytes64 (*(CONST UINT64 *)Prop) : SwapBytes32 (*(CONST UINT32 *)Prop);

  if (End <= Start) {
    return EFI_NOT_FOUND;
  }

  *Data = (CONST UINT8 *)(UINTN)Start;
  *Size = (UINTN)(End - Start);
  return EFI_SUCCESS;
}

EFI_STATUS
KblResourcesLoad (
  IN  KBL_STORE              *Store,
  OUT KBL_RECOVERY_RESOURCES *Resources
  )
{
  EFI_STATUS  Status;
  UINT8       *Compressed;
  UINTN       CompressedSize;
  BOOLEAN     FromStore;
  UINT32      DestinationSize;
  UINT32      ScratchSize;
  UINT8       *Destination;
  UINT8       *Scratch;
  CONST UINT8 *Kernel;
  UINTN       KernelSize;
  CONST UINT8 *Ramdisk;
  UINTN       RamdiskSize;

  if (Store == NULL || Resources == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  ZeroMem (Resources, sizeof (*Resources));

  Compressed     = NULL;
  CompressedSize = 0;
  FromStore      = FALSE;

  Status = KblStoreReadFile (
             Store,
             KBL_RESOURCE_FILE,
             (UINTN)KBL_RESOURCE_MAX_SIZE,
             (VOID **)&Compressed,
             &CompressedSize
             );
  if (!EFI_ERROR (Status)) {
    FromStore = TRUE;
  } else {
    Status = KblGetRamdiskFromDtb ((CONST UINT8 **)&Compressed, &CompressedSize);
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  Status = LzmaUefiDecompressGetInfo (Compressed, (UINT32)CompressedSize, &DestinationSize, &ScratchSize);
  if (RETURN_ERROR (Status)) {
    if (FromStore) {
      FreePool (Compressed);
    }
    return EFI_UNSUPPORTED;
  }

  Destination = AllocatePool (DestinationSize);
  Scratch     = AllocatePool (ScratchSize == 0 ? 1 : ScratchSize);
  if (Destination == NULL || Scratch == NULL) {
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }

  Status = LzmaUefiDecompress (Compressed, CompressedSize, Destination, Scratch);
  if (RETURN_ERROR (Status)) {
    Status = EFI_CRC_ERROR;
    goto Done;
  }

  Status = KblCpioFind (Destination, DestinationSize, "recovery/kernel", &Kernel, &KernelSize);
  if (EFI_ERROR (Status)) {
    goto Done;
  }
  Status = KblCpioFind (Destination, DestinationSize, "recovery/ramdisk", &Ramdisk, &RamdiskSize);
  if (EFI_ERROR (Status)) {
    goto Done;
  }

  Resources->Kernel = AllocatePool (KernelSize);
  Resources->Ramdisk = AllocatePool (RamdiskSize);
  if (Resources->Kernel == NULL || Resources->Ramdisk == NULL) {
    KblResourcesFree (Resources);
    Status = EFI_OUT_OF_RESOURCES;
    goto Done;
  }
  CopyMem (Resources->Kernel, Kernel, KernelSize);
  Resources->KernelSize = KernelSize;
  CopyMem (Resources->Ramdisk, Ramdisk, RamdiskSize);
  Resources->RamdiskSize = RamdiskSize;

Done:
  if (Destination != NULL) {
    FreePool (Destination);
  }
  if (Scratch != NULL) {
    FreePool (Scratch);
  }
  if (FromStore && Compressed != NULL) {
    FreePool (Compressed);
  }
  return Status;
}

VOID
KblResourcesFree (
  IN OUT KBL_RECOVERY_RESOURCES  *Resources
  )
{
  if (Resources == NULL) {
    return;
  }
  if (Resources->Kernel != NULL) {
    FreePool (Resources->Kernel);
  }
  if (Resources->Ramdisk != NULL) {
    FreePool (Resources->Ramdisk);
  }
  ZeroMem (Resources, sizeof (*Resources));
}

EFI_STATUS
KblResourcesReadCmdline (
  IN     KBL_STORE  *Store,
  OUT    CHAR8      *Buffer,
  IN OUT UINTN      *Size
  )
{
  EFI_STATUS  Status;
  CHAR8       *Data;
  UINTN       DataSize;
  UINTN       Index;
  UINTN       Max;

  if (Store == NULL || Buffer == NULL || Size == NULL || *Size == 0) {
    return EFI_INVALID_PARAMETER;
  }
  Max    = *Size;
  Buffer[0] = '\0';

  Status = KblStoreReadFile (Store, KBL_RESOURCE_CMDLINE, Max, (VOID **)&Data, &DataSize);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < DataSize && Index + 1 < Max && Data[Index] != '\n'; Index++) {
    Buffer[Index] = Data[Index];
  }
  Buffer[Index] = '\0';
  *Size = Index;
  FreePool (Data);
  return EFI_SUCCESS;
}
