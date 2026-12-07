/** @file
  arm64 Linux kernel handoff scaffold.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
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

  Buf        = (CONST UINT8 *)Kernel;
  Header->Magic      = KblReadLe32 (Buf + 0x38);
  Header->TextOffset = KblReadLe64 (Buf + 0x08);
  Header->ImageSize  = KblReadLe64 (Buf + 0x10);
  Header->Flags      = KblReadLe64 (Buf + 0x18);

  if (Header->Magic != KBL_ARM64_IMAGE_MAGIC) {
    return EFI_UNSUPPORTED;
  }

  // image_size == 0 is the pre-v3.17 legacy case; otherwise the buffer must
  // hold the whole image.
  if (Header->ImageSize != 0 && Size < Header->ImageSize) {
    return EFI_BUFFER_TOO_SMALL;
  }

  return EFI_SUCCESS;
}
