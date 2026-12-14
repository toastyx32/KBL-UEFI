/** @file
  KBL Recovery resources (bundled TWRP kernel + ramdisk).

  The resources travel in the boot image ramdisk as a LZMA-compressed newc
  cpio archive:

      recovery/kernel
      recovery/ramdisk
      MANIFEST

  On the phone the ramdisk is described by /chosen linux,initrd-start/end in
  the ABL device tree. In QEMU (and for testing) a file in the KBL Store,
  KBL/recovery.cpio.lzma, takes precedence.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_RESOURCES_H_
#define KBL_RESOURCES_H_

#include <Uefi.h>
#include <Library/KblStore.h>

#define KBL_RESOURCE_FILE      L"KBL\\recovery.cpio.lzma"
#define KBL_RESOURCE_CMDLINE   L"KBL\\recovery-cmdline"
#define KBL_RESOURCE_MAX_SIZE  (256ULL * 1024 * 1024)

typedef struct {
  UINT8    *Kernel;
  UINTN    KernelSize;
  UINT8    *Ramdisk;
  UINTN    RamdiskSize;
} KBL_RECOVERY_RESOURCES;

/**
  Load and unpack the recovery resources.

  @retval EFI_NOT_FOUND  No resource archive in the store or the firmware DT.
**/
EFI_STATUS
KblResourcesLoad (
  IN  KBL_STORE              *Store,
  OUT KBL_RECOVERY_RESOURCES  *Resources
  );

VOID
KblResourcesFree (
  IN OUT KBL_RECOVERY_RESOURCES  *Resources
  );

/**
  Read the optional recovery command line override (KBL/recovery-cmdline).
  Returns an empty string when absent.
**/
EFI_STATUS
KblResourcesReadCmdline (
  IN     KBL_STORE  *Store,
  OUT    CHAR8      *Buffer,
  IN OUT UINTN      *Size
  );

#endif // KBL_RESOURCES_H_
