/** @file
  Non-AArch64 stub for the final Linux jump.

  The real jump only exists for AArch64. On X64 (used for fast QEMU/KVM logic
  tests) KBL refuses to arm the handoff because CurrentEL is not EL1, so this
  stub is never reached in a working flow.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/KblLinuxLoader.h>

VOID
KblLinuxJump (
  IN UINTN  Entry,
  IN UINTN  Dtb
  )
{
  (VOID)Entry;
  (VOID)Dtb;
}
