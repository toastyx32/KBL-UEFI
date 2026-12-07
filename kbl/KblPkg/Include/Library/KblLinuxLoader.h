/** @file
  arm64 Linux kernel handoff scaffold.

  This library validates a kernel image and inspects the CPU exception level
  before any jump. The actual handoff (ExitBootServices, cache maintenance,
  MMU off, jump) is intentionally not executed yet: it must be hypervisor
  compliant first. See docs/HYPERVISOR-QHEE.md.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_LINUX_LOADER_H_
#define KBL_LINUX_LOADER_H_

#include <Uefi.h>

#define KBL_ARM64_IMAGE_MAGIC  0x644D5241U  // "ARM\x64" at offset 0x38
#define KBL_ARM64_HEADER_SIZE  64

typedef struct {
  UINT64    TextOffset;
  UINT64    ImageSize;
  UINT64    Flags;
  UINT32    Magic;
} KBL_ARM64_KERNEL_HEADER;

typedef struct {
  UINTN      ExceptionLevel;
  BOOLEAN    AtEl1;
} KBL_CPU_STATE;

/**
  Read CurrentEL. On the A52s KBL must run at EL1 (QHEE owns EL2).
**/
EFI_STATUS
KblLinuxCheckCpu (
  OUT KBL_CPU_STATE  *State
  );

/**
  Validate an arm64 Linux Image header.

  @retval EFI_INVALID_PARAMETER  Null pointer.
  @retval EFI_UNSUPPORTED        Not an arm64 Image (bad magic).
  @retval EFI_BUFFER_TOO_SMALL   Size is smaller than image_size.
**/
EFI_STATUS
KblLinuxValidateKernel (
  IN  CONST VOID               *Kernel,
  IN  UINTN                    Size,
  OUT KBL_ARM64_KERNEL_HEADER  *Header
  );

#endif // KBL_LINUX_LOADER_H_
