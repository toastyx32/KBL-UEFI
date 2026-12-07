/** @file
  KBL-UEFI boot manager - scaffold entry point.

  This binary runs inside the KBL EDK2 firmware environment that BootShim
  starts from the Android boot image. It currently discovers the KBL Store and
  lists its slots. It will eventually:

    - validate boot images, super metadata and data images,
    - hand off to the selected kernel (single core, no UEFI runtime),
    - offer KBL Recovery, the normal TWRP and a UEFI shell.

  SPDX-License-Identifier: GPL-3.0-or-later
**/

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/KblCore.h>
#include <Library/KblStore.h>

EFI_STATUS
EFIAPI
KblAppEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  KBL_STORE   Store;
  UINTN       Index;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"\n");
  Print (L"KBL-UEFI - KernelBootloader-UEFI\n");
  Print (L"Version: %a\n", KblGetVersionString ());
  Print (L"Store format: v%u (draft)\n", KblGetStoreFormatVersion ());
  Print (L"\n");

  Status = KblStoreFind (&Store);
  if (EFI_ERROR (Status)) {
    Print (L"KBL Store: not found (%r)\n", Status);
    Print (L"Attach a volume with OS/ and DATA/ directories.\n");
    return EFI_SUCCESS;
  }

  Print (L"KBL Store: %u slot(s)\n", Store.SlotCount);
  for (Index = 0; Index < Store.SlotCount; Index++) {
    Print (
      L"  %s (OS: %s, DATA: %s)\n",
      Store.Slots[Index].Name,
      Store.Slots[Index].HasOs ? L"yes" : L"no",
      Store.Slots[Index].HasData ? L"yes" : L"no"
      );
  }

  Print (L"\nScaffold: boot image parsing and menu are next (docs/PLAN.md).\n");
  return EFI_SUCCESS;
}
