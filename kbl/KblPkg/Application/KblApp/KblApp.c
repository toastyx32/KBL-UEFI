/** @file
  KBL-UEFI boot manager - scaffold entry point.

  This binary runs inside the KBL EDK2 firmware environment that BootShim
  starts from the Android boot image. It will eventually:

    - mount the KBL Store (ext4) on the userdata partition,
    - enumerate OS/<slot> and DATA/<slot>,
    - validate boot images, super metadata and data images,
    - hand off to the selected kernel (single core, no UEFI runtime),
    - offer KBL Recovery, the normal TWRP and a UEFI shell.

  Nothing of that is implemented yet; this scaffold only proves the package
  builds and prints its identity.

  SPDX-License-Identifier: GPL-3.0-or-later
**/

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/KblCore.h>

EFI_STATUS
EFIAPI
KblAppEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"\n");
  Print (L"KBL-UEFI - KernelBootloader-UEFI\n");
  Print (L"Version: %a\n", KblGetVersionString ());
  Print (L"Store format: v%u (draft)\n", KblGetStoreFormatVersion ());
  Print (L"\n");
  Print (L"Scaffold only: store, menu and boot handoff are not implemented yet.\n");
  Print (L"See docs/PLAN.md.\n");

  return EFI_SUCCESS;
}
