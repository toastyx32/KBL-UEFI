/** @file
  KBL Store discovery and slot enumeration.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_STORE_H_
#define KBL_STORE_H_

#include <Uefi.h>

#define KBL_STORE_MAX_SLOTS  32
#define KBL_SLOT_NAME_MAX    64
#define KBL_PARTITION_NAME_MAX 36

typedef struct {
  CHAR16   Name[KBL_SLOT_NAME_MAX];
  BOOLEAN  HasOs;
  BOOLEAN  HasData;
  BOOLEAN  IsRecovery;   // synthetic entry for the bundled recovery
} KBL_SLOT;

typedef struct {
  EFI_HANDLE  VolumeHandle;
  CHAR16      PartitionName[KBL_PARTITION_NAME_MAX + 1];
  UINTN       SlotCount;
  KBL_SLOT    Slots[KBL_STORE_MAX_SLOTS];
} KBL_STORE;

/**
  Find a mounted volume that contains an OS/ directory and enumerate its
  OS/ and DATA/ slot directories.

  A GPT partition named "userdata" is preferred; otherwise the first volume
  with an OS/ directory is used (QEMU FAT test volumes).

  @param[out] Store  Receives the store description.

  @retval EFI_SUCCESS    A store was found.
  @retval EFI_NOT_FOUND  No volume contains an OS/ directory.
  @retval other          A file protocol error occurred.
**/
EFI_STATUS
KblStoreFind (
  OUT KBL_STORE  *Store
  );

/**
  Read a file from the store volume, up to MaxSize bytes.

  @param[in]  Store    Store returned by KblStoreFind().
  @param[in]  Path     UEFI path relative to the volume root, e.g. L"OS\\demo-a\\boot.img".
  @param[in]  MaxSize  Hard cap; larger files are read only up to this many bytes.
  @param[out] Buffer   Allocated buffer (FreePool by the caller).
  @param[out] Size     Bytes actually read.

  @retval EFI_NOT_FOUND          The file does not exist.
  @retval EFI_BUFFER_TOO_SMALL   MaxSize is 0.
**/
EFI_STATUS
KblStoreReadFile (
  IN  KBL_STORE     *Store,
  IN  CONST CHAR16  *Path,
  IN  UINTN         MaxSize,
  OUT VOID          **Buffer,
  OUT UINTN         *Size
  );

#endif // KBL_STORE_H_
