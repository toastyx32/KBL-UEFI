/** @file
  arm64 Linux kernel handoff.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/FdtLib.h>
#include <Library/KblLinuxLoader.h>

STATIC
UINT64
KblReadCurrentEl (
  VOID
  )
{
#if defined (MDE_CPU_AARCH64)
  UINT64  Value;

  __asm__ volatile ("mrs %0, CurrentEL" : "=r" (Value));
  return (Value >> 2) & 0x3;
#else
  // Not the real target; QEMU x86_64 is only used for fast logic tests.
  return 0;
#endif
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
UINT32
KblReadBe32 (
  IN CONST UINT8  *Ptr
  )
{
  UINT32  Value;

  CopyMem (&Value, Ptr, sizeof (Value));
  return SwapBytes32 (Value);
}

STATIC
UINT32
KblFdtTotalSize (
  IN CONST VOID  *Fdt
  )
{
  return KblReadBe32 ((CONST UINT8 *)Fdt + 4);
}

EFI_STATUS
KblLinuxCheckCpu (
  OUT KBL_CPU_STATE  *State
  )
{
  if (State == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  State->ExceptionLevel = (UINTN)KblReadCurrentEl ();
  State->AtEl1          = (BOOLEAN)(State->ExceptionLevel == 1);
  return EFI_SUCCESS;
}

EFI_STATUS
KblLinuxValidateKernel (
  IN  CONST VOID               *Kernel,
  IN  UINTN                    Size,
  OUT KBL_ARM64_KERNEL_HEADER  *Header
  )
{
  CONST UINT8  *Buf;

  if (Kernel == NULL || Header == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (Size < KBL_ARM64_HEADER_SIZE) {
    return EFI_BUFFER_TOO_SMALL;
  }

  Buf                = (CONST UINT8 *)Kernel;
  Header->Magic      = KblReadLe32 (Buf + 0x38);
  Header->TextOffset = KblReadLe64 (Buf + 0x08);
  Header->ImageSize  = KblReadLe64 (Buf + 0x10);
  Header->Flags      = KblReadLe64 (Buf + 0x18);

  if (Header->Magic != KBL_ARM64_IMAGE_MAGIC) {
    return EFI_UNSUPPORTED;
  }

  // image_size is the kernel's memory footprint (it can be larger than the
  // file because of BSS). It is not a buffer-size error; callers must reserve
  // max(image_size, file size) at the load address.
  return EFI_SUCCESS;
}

EFI_STATUS
KblLinuxGetFirmwareDtb (
  OUT CONST VOID  **Dtb,
  OUT UINTN       *Size
  )
{
  EFI_STATUS  Status;
  VOID        *Table;
  UINTN       Index;

  if (Dtb == NULL || Size == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  Status = EfiGetSystemConfigurationTable (&gFdtTableGuid, &Table);
  if (!EFI_ERROR (Status) && Table != NULL) {
    if (FdtCheckHeader (Table) == 0) {
      *Dtb  = Table;
      *Size = KblFdtTotalSize (Table);
      return EFI_SUCCESS;
    }
  }

  // Some firmware builds keep the DT in a different configuration table (or in
  // ACPI mode only keep it in memory). Accept any table that starts with the
  // FDT magic and validates.
  for (Index = 0; Index < gST->NumberOfTableEntries; Index++) {
    Table = gST->ConfigurationTable[Index].VendorTable;
    if (Table == NULL) {
      continue;
    }
    if (CompareMem (Table, "\xD0\x0D\xFE\xED", 4) != 0) {
      continue;
    }
    if (FdtCheckHeader (Table) == 0) {
      *Dtb  = Table;
      *Size = KblFdtTotalSize (Table);
      return EFI_SUCCESS;
    }
  }

  return EFI_NOT_FOUND;
}

STATIC
EFI_STATUS
KblFdtMemoryRange (
  IN  CONST VOID              *Fdt,
  OUT EFI_PHYSICAL_ADDRESS    *Base,
  OUT UINT64                 *Size
  )
{
  INT32        Node;
  INT32        Len;
  CONST UINT8  *Reg;
  INT32        AddressCells;
  INT32        SizeCells;
  UINT64       Address;
  UINT64       Length;

  Node = FdtPathOffset (Fdt, "/memory");
  if (Node < 0) {
    // QEMU names it /memory@<base>.
    INT32  Child;

    Child = FdtFirstSubnode (Fdt, 0);
    while (Child >= 0) {
      CONST CHAR8  *Name;

      Name = FdtGetName (Fdt, Child, NULL);
      if (Name != NULL && AsciiStrnCmp (Name, "memory", 6) == 0) {
        Node = Child;
        break;
      }
      Child = FdtNextSubnode (Fdt, Child);
    }
  }
  if (Node < 0) {
    return EFI_NOT_FOUND;
  }

  Reg = FdtGetProp (Fdt, Node, "reg", &Len);
  if (Reg == NULL || Len < 16) {
    return EFI_NOT_FOUND;
  }

  // libfdt does not walk up to the parent for the cell defaults, and it
  // defaults #size-cells to 1. The memory node normally inherits both from
  // the root, so read them from the parent.
  {
    INT32  Parent;

    Parent = FdtParentOffset (Fdt, Node);
    if (Parent >= 0) {
      AddressCells = FdtAddressCells (Fdt, Parent);
      SizeCells    = FdtSizeCells (Fdt, Parent);
    } else {
      AddressCells = FdtAddressCells (Fdt, Node);
      SizeCells    = FdtSizeCells (Fdt, Node);
    }
  }
  if (AddressCells < 1 || AddressCells > 2 || SizeCells < 1 || SizeCells > 2) {
    return EFI_UNSUPPORTED;
  }

  if (AddressCells == 2) {
    Address = ((UINT64)KblReadBe32 (Reg) << 32) | KblReadBe32 (Reg + 4);
    Reg += 8;
  } else {
    Address = KblReadBe32 (Reg);
    Reg += 4;
  }

  if (SizeCells == 2) {
    Length = ((UINT64)KblReadBe32 (Reg) << 32) | KblReadBe32 (Reg + 4);
  } else {
    Length = KblReadBe32 (Reg);
  }

  *Base = Address;
  *Size = Length;
  return EFI_SUCCESS;
}

EFI_STATUS
KblLinuxGetMemoryRange (
  IN  CONST VOID  *Fdt,
  OUT UINT64      *Base,
  OUT UINT64      *Size
  )
{
  EFI_STATUS             Status;
  EFI_PHYSICAL_ADDRESS   Address;

  if (Fdt == NULL || Base == NULL || Size == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  Status = KblFdtMemoryRange (Fdt, &Address, Size);
  if (!EFI_ERROR (Status)) {
    *Base = Address;
  }
  return Status;
}

EFI_STATUS
KblLinuxPrepareLayout (
  IN  CONST VOID        *Fdt,
  IN  UINT64            TextOffset,
  IN  UINT64            KernelSize,
  IN  UINTN             InitrdSize,
  IN  UINTN             DtbSize,
  OUT KBL_LINUX_LAYOUT  *Layout
  )
{
  EFI_STATUS             Status;
  EFI_PHYSICAL_ADDRESS   MemBase;
  UINT64                 MemSize;
  EFI_PHYSICAL_ADDRESS   Start;
  UINTN                  Attempt;
  UINTN                  KernelPages;
  UINTN                  InitrdPages;
  UINTN                  DtbPages;
  EFI_PHYSICAL_ADDRESS   KernelBase;
  EFI_PHYSICAL_ADDRESS   InitrdBase;
  EFI_PHYSICAL_ADDRESS   DtbBase;
  UINT64                 End;

  if (Fdt == NULL || Layout == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (KernelSize == 0 || KernelSize > KBL_LINUX_MAX_KERNEL ||
      InitrdSize > KBL_LINUX_MAX_INITRD)
  {
    return EFI_INVALID_PARAMETER;
  }

  Status = KblFdtMemoryRange (Fdt, &MemBase, &MemSize);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  KernelPages = EFI_SIZE_TO_PAGES ((UINTN)(TextOffset + KernelSize));
  InitrdPages = EFI_SIZE_TO_PAGES (InitrdSize == 0 ? 1 : InitrdSize);
  DtbPages    = EFI_SIZE_TO_PAGES (DtbSize + KBL_LINUX_DTB_SLACK);

  Start = ALIGN_VALUE (MemBase + MemSize / 4, SIZE_2MB);

  for (Attempt = 0; Attempt < 64; Attempt++) {
    KernelBase = Start;
    Status     = gBS->AllocatePages (AllocateAddress, EfiLoaderCode, KernelPages, &KernelBase);
    if (EFI_ERROR (Status)) {
      Start += SIZE_32MB;
      continue;
    }

    InitrdBase = ALIGN_VALUE (KernelBase + KernelPages * EFI_PAGE_SIZE, EFI_PAGE_SIZE);
    Status     = gBS->AllocatePages (AllocateAddress, EfiLoaderData, InitrdPages, &InitrdBase);
    if (EFI_ERROR (Status)) {
      gBS->FreePages (KernelBase, KernelPages);
      Start += SIZE_32MB;
      continue;
    }

    DtbBase = ALIGN_VALUE (InitrdBase + InitrdPages * EFI_PAGE_SIZE, 8);
    Status  = gBS->AllocatePages (AllocateAddress, EfiLoaderData, DtbPages, &DtbBase);
    if (EFI_ERROR (Status)) {
      gBS->FreePages (InitrdBase, InitrdPages);
      gBS->FreePages (KernelBase, KernelPages);
      Start += SIZE_32MB;
      continue;
    }

    End = DtbBase + DtbPages * EFI_PAGE_SIZE;
    if ((KernelBase & ~(SIZE_1GB - 1)) != ((End - 1) & ~(SIZE_1GB - 1))) {
      // Crosses a 1 GiB boundary: the initrd would be outside the window the
      // kernel can address at boot.
      gBS->FreePages (DtbBase, DtbPages);
      gBS->FreePages (InitrdBase, InitrdPages);
      gBS->FreePages (KernelBase, KernelPages);
      Start = ALIGN_VALUE (End, SIZE_1GB);
      continue;
    }

    Layout->KernelBase  = KernelBase;
    Layout->KernelEntry = KernelBase + (UINTN)TextOffset;
    Layout->KernelPages = KernelPages;
    Layout->InitrdBase  = InitrdBase;
    Layout->InitrdPages = InitrdPages;
    Layout->DtbBase     = DtbBase;
    Layout->DtbPages    = DtbPages;
    return EFI_SUCCESS;
  }

  return EFI_OUT_OF_RESOURCES;
}

EFI_STATUS
KblLinuxPrepareDtb (
  IN  CONST VOID  *SourceDtb,
  IN  UINTN       SourceSize,
  OUT VOID        *DtbBuffer,
  IN  UINTN       DtbCapacity,
  IN  UINTN       InitrdStart,
  IN  UINTN       InitrdEnd,
  IN  CONST CHAR8 *Cmdline
  )
{
  INT32   Node;
  INT32   Result;

  if (SourceDtb == NULL || DtbBuffer == NULL || SourceSize == 0) {
    return EFI_INVALID_PARAMETER;
  }
  if (DtbCapacity < SourceSize + KBL_LINUX_DTB_SLACK) {
    return EFI_BUFFER_TOO_SMALL;
  }
  if (FdtCheckHeader (SourceDtb) != 0) {
    return EFI_VOLUME_CORRUPTED;
  }

  if (FdtOpenInto (SourceDtb, DtbBuffer, (INT32)DtbCapacity) != 0) {
    return EFI_OUT_OF_RESOURCES;
  }

  Node = FdtPathOffset (DtbBuffer, "/chosen");
  if (Node < 0) {
    Result = FdtAddSubnode (DtbBuffer, 0, "chosen");
    if (Result != 0) {
      return EFI_VOLUME_CORRUPTED;
    }
    Node = FdtPathOffset (DtbBuffer, "/chosen");
    if (Node < 0) {
      return EFI_VOLUME_CORRUPTED;
    }
  }

  if (Cmdline != NULL && Cmdline[0] != '\0') {
    if (FdtSetProp (
          DtbBuffer,
          Node,
          "bootargs",
          Cmdline,
          (UINT32)AsciiStrLen (Cmdline) + 1
          ) != 0)
    {
      return EFI_VOLUME_CORRUPTED;
    }
  }

  if (InitrdEnd > InitrdStart) {
    if (FdtSetPropU64 (DtbBuffer, Node, "linux,initrd-start", (UINT64)InitrdStart) != 0) {
      return EFI_VOLUME_CORRUPTED;
    }
    if (FdtSetPropU64 (DtbBuffer, Node, "linux,initrd-end", (UINT64)InitrdEnd) != 0) {
      return EFI_VOLUME_CORRUPTED;
    }
  }

  FdtPack (DtbBuffer);
  return EFI_SUCCESS;
}

STATIC
VOID
KblCleanCacheRange (
  IN VOID   *Start,
  IN UINTN  Size
  )
{
#if defined (MDE_CPU_AARCH64)
  UINT64  Ctr;
  UINTN   LineSize;
  UINTN   Address;
  UINTN   End;

  if (Start == NULL || Size == 0) {
    return;
  }

  __asm__ volatile ("mrs %0, ctr_el0" : "=r" (Ctr));
  LineSize = 4U << ((Ctr >> 16) & 0xF);
  Address  = (UINTN)Start & ~(LineSize - 1);
  End      = (UINTN)Start + Size;

  while (Address < End) {
    __asm__ volatile ("dc civac, %0" : : "r" (Address) : "memory");
    Address += LineSize;
  }
  __asm__ volatile ("dsb sy" : : : "memory");
#else
  (VOID)Start;
  (VOID)Size;
#endif
}

VOID
KblLinuxCleanRanges (
  IN CONST KBL_LINUX_LAYOUT  *Layout,
  IN UINTN                  KernelSize,
  IN UINTN                  InitrdSize,
  IN UINTN                  DtbSize
  )
{
  if (Layout == NULL) {
    return;
  }

  KblCleanCacheRange ((VOID *)(UINTN)Layout->KernelEntry, KernelSize);
  if (InitrdSize != 0) {
    KblCleanCacheRange ((VOID *)(UINTN)Layout->InitrdBase, InitrdSize);
  }
  KblCleanCacheRange ((VOID *)(UINTN)Layout->DtbBase, DtbSize);
}
