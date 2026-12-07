/** @file
  arm64 Linux kernel handoff.

  Responsibilities:
    - validate an arm64 Linux Image header,
    - inspect the CPU exception level (KBL must run at EL1 under QHEE),
    - find a usable device tree (ABL / firmware configuration table),
    - place kernel, initrd and DTB in memory following the arm64 boot protocol,
    - prepare /chosen (bootargs, linux,initrd-start/end),
    - perform the final jump with the MMU/caches off.

  Hypervisor rules (docs/HYPERVISOR-QHEE.md): EL1 only, no HVC/SMC, never
  touch EL2 registers or the hyp memory.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_LINUX_LOADER_H_
#define KBL_LINUX_LOADER_H_

#include <Uefi.h>

#define KBL_ARM64_IMAGE_MAGIC  0x644D5241U  // "ARM\x64" at offset 0x38
#define KBL_ARM64_HEADER_SIZE  64
#define KBL_LINUX_DTB_SLACK    0x4000
#define KBL_LINUX_MAX_KERNEL  (512ULL * 1024 * 1024)
#define KBL_LINUX_MAX_INITRD  (512ULL * 1024 * 1024)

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

typedef struct {
  EFI_PHYSICAL_ADDRESS    KernelBase;   // 2 MiB aligned
  EFI_PHYSICAL_ADDRESS    KernelEntry;  // KernelBase + TextOffset
  UINTN                   KernelPages;
  EFI_PHYSICAL_ADDRESS    InitrdBase;
  UINTN                   InitrdPages;
  EFI_PHYSICAL_ADDRESS    DtbBase;
  UINTN                   DtbPages;
} KBL_LINUX_LAYOUT;

/**
  Read CurrentEL. On the A52s KBL must run at EL1 (QHEE owns EL2).
**/
EFI_STATUS
KblLinuxCheckCpu (
  OUT KBL_CPU_STATE  *State
  );

/**
  Validate an arm64 Linux Image header.
**/
EFI_STATUS
KblLinuxValidateKernel (
  IN  CONST VOID               *Kernel,
  IN  UINTN                    Size,
  OUT KBL_ARM64_KERNEL_HEADER  *Header
  );

/**
  Return the device tree installed by the firmware (gFdtTableGuid).
  On QEMU this is the QEMU virt DT; on the A52s it will be the ABL DT
  installed by BootShim.
**/
EFI_STATUS
KblLinuxGetFirmwareDtb (
  OUT CONST VOID  **Dtb,
  OUT UINTN       *Size
  );

/**
  Return the first /memory range of a device tree (base and size).
**/
EFI_STATUS
KblLinuxGetMemoryRange (
  IN  CONST VOID  *Fdt,
  OUT UINT64      *Base,
  OUT UINT64      *Size
  );

/**
  Find and reserve memory for kernel, initrd and DTB.

  The search starts a quarter into the first /memory region and advances in
  32 MiB steps until all three allocations fit inside one 1 GiB window
  (the arm64 initrd placement requirement).
**/
EFI_STATUS
KblLinuxPrepareLayout (
  IN  CONST VOID        *Fdt,
  IN  UINT64            TextOffset,
  IN  UINT64            KernelSize,
  IN  UINTN             InitrdSize,
  IN  UINTN             DtbSize,
  OUT KBL_LINUX_LAYOUT  *Layout
  );

/**
  Copy the firmware DTB into DtbBuffer (must have at least the original size
  + KBL_LINUX_DTB_SLACK bytes), then set /chosen bootargs and initrd range.
**/
EFI_STATUS
KblLinuxPrepareDtb (
  IN  CONST VOID  *SourceDtb,
  IN  UINTN       SourceSize,
  OUT VOID        *DtbBuffer,
  IN  UINTN       DtbCapacity,
  IN  UINTN       InitrdStart,
  IN  UINTN       InitrdEnd,
  IN  CONST CHAR8 *Cmdline
  );

/**
  Clean the kernel, initrd and DTB ranges to the point of coherency before
  disabling the MMU and jumping. AArch64 only (no-op elsewhere).
**/
VOID
KblLinuxCleanRanges (
  IN CONST KBL_LINUX_LAYOUT  *Layout,
  IN UINTN                  KernelSize,
  IN UINTN                  InitrdSize,
  IN UINTN                  DtbSize
  );

/**
  Final jump: mask DAIF, disable MMU/D-cache/I-cache, set x0 = Dtb, x1..x3 = 0,
  branch to Entry. Does not return. AArch64 only.
**/
VOID
KblLinuxJump (
  IN UINTN  Entry,
  IN UINTN  Dtb
  );

#endif // KBL_LINUX_LOADER_H_
