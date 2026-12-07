// SPDX-License-Identifier: GPL-2.0-or-later
//
// KBL handoff probe kernel.
//
// A freestanding arm64 Image with a valid Linux Image header that prints the
// state it was entered with over QEMU's PL011 UART (0x09000000):
// CurrentEL, x0 (DTB), DTB magic, SCTLR_EL1 and DAIF. Used to verify that KBL's
// handoff leaves the CPU in the state required by the arm64 boot protocol.
//
// Build: tests/kernels/build-probe.sh

.text
.global _start
_start:
  b       real_start
  .space  0x38 - 4          // text_offset/image_size/flags/reserved = 0
  .word   0x644d5241        // "ARM\x64" at offset 0x38
  .word   0

real_start:
  mov     x19, x0           // DTB
  mrs     x20, CurrentEL
  mrs     x21, sctlr_el1
  mrs     x22, daif

  adr     x0, msg_banner
  bl      puts

  adr     x0, msg_el
  bl      puts
  lsr     x0, x20, #2
  and     x0, x0, #3
  bl      puthex
  bl      newline

  adr     x0, msg_dtb
  bl      puts
  mov     x0, x19
  bl      puthex
  bl      newline

  adr     x0, msg_magic
  bl      puts
  ldr     w0, [x19]
  bl      puthex
  bl      newline

  adr     x0, msg_sctlr
  bl      puts
  mov     x0, x21
  bl      puthex
  bl      newline

  adr     x0, msg_daif
  bl      puts
  mov     x0, x22
  bl      puthex
  bl      newline

  adr     x0, msg_done
  bl      puts

1:
  wfe
  b       1b

// x0 = NUL-terminated string
puts:
  mov     x9, x0
  movz    x10, #0x0900, lsl #16
2:
  ldrb    w11, [x9], #1
  cbz     w11, 3f
  str     w11, [x10]
  b       2b
3:
  ret

// x0 = 64-bit value, print 16 hex digits
puthex:
  mov     x9, x0
  mov     x12, #60
  movz    x10, #0x0900, lsl #16
4:
  lsr     x11, x9, x12
  and     x11, x11, #15
  cmp     x11, #10
  b.lo    5f
  add     x11, x11, #('a' - 10)
  b       6f
5:
  add     x11, x11, #'0'
6:
  str     w11, [x10]
  subs    x12, x12, #4
  b.ge    4b
  ret

newline:
  movz    x10, #0x0900, lsl #16
  mov     w11, #'\n'
  str     w11, [x10]
  ret

.section .rodata
msg_banner: .asciz "\nKBL_PROBE_OK\n"
msg_el:     .asciz "EL="
msg_dtb:    .asciz "DTB="
msg_magic:  .asciz "DTB_MAGIC="
msg_sctlr:  .asciz "SCTLR_EL1="
msg_daif:   .asciz "DAIF="
msg_done:   .asciz "KBL_PROBE_DONE\n"
