/** @file
  KBL Store discovery and slot enumeration.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_STORE_H_
#define KBL_STORE_H_

#include <Uefi.h>

#define KBL_STORE_MAX_SLOTS  32
#define KBL_SLOT_NAME_MAX    64

typedef struct {
  CHAR16   Name[KBL_SLOT_NAME_MAX];
  BOOLEAN  HasOs;
  BOOLEAN  HasData;
} KBL_SLOT;

typedef struct {
  EFI_HANDLE  VolumeHandle;
  UINTN       SlotCount;
  KBL_SLOT    Slots[KBL_STORE_MAX_SLOTS];
} KBL_STORE;

/**
  Find the first mounted volume that contains an OS/ directory and enumerate
  its OS/ and DATA/ slot directories.

  @param[out] Store  Receives the store description.

  @retval EFI_SUCCESS    A store was found.
  @retval EFI_NOT_FOUND  No volume contains an OS/ directory.
  @retval other          A file protocol error occurred.
**/
EFI_STATUS
KblStoreFind (
  OUT KBL_STORE  *Store
  );

#endif // KBL_STORE_H_
