// SPDX-License-Identifier: BSD-2-Clause-Patent
//
// Final arm64 Linux jump. Called with the MMU on and boot services already
// exited. Masks DAIF, disables the MMU/D-cache/I-cache, sets the arm64 boot
// protocol registers (x0 = DTB, x1..x3 = 0) and branches to the kernel.
//
// Hypervisor note: this only touches EL1 registers and performs EL1 cache/TLB
// maintenance. It issues no HVC/SMC, so QHEE is never entered from here.

.text
.align 2
.global KblLinuxJump
.type KblLinuxJump, %function
KblLinuxJump:
  // x0 = entry, x1 = dtb
  msr     daifset, #0xf
  mov     x4, x0
  mov     x5, x1

  mrs     x9, sctlr_el1
  bic     x9, x9, #1            // M  - MMU off
  bic     x9, x9, #4            // C  - data cache off
  bic     x9, x9, #(1 << 12)    // I  - instruction cache off
  msr     sctlr_el1, x9
  isb

  tlbi    vmalle1
  dsb     sy
  ic      iallu
  dsb     sy
  isb

  mov     x0, x5
  mov     x1, xzr
  mov     x2, xzr
  mov     x3, xzr
  br      x4
.size KblLinuxJump, . - KblLinuxJump
