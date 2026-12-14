/** @file
  Hardware bring-up diagnostic: paint the boot splash framebuffer.

  There is no accessible UART on the A52s, so this driver proves that EDK2
  reached DXE driver dispatch: it fills the splash framebuffer with a
  unmistakable bar pattern. If the bootloader logo is replaced by the bars,
  DXE is alive; if the screen never changes, the hang is earlier.

  The address is the a52sxq splash_region base from the stock device tree
  (0xE1000000). It is valid RAM (reserved by the bootloader), so the write is
  safe; only the displayed image changes.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>

#define KBL_SPLASH_BASE  0xE1000000U
#define KBL_PAINT_WIDTH   1080U
#define KBL_PAINT_HEIGHT  2400U
#define KBL_BAR_WIDTH     90U

EFI_STATUS
EFIAPI
KblPaintEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  volatile UINT32  *Framebuffer;
  UINTN            X;
  UINTN            Y;
  UINT32           Colour;

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Framebuffer = (volatile UINT32 *)(UINTN)KBL_SPLASH_BASE;

  for (Y = 0; Y < KBL_PAINT_HEIGHT; Y++) {
    for (X = 0; X < KBL_PAINT_WIDTH; X++) {
      switch ((X / KBL_BAR_WIDTH) % 3) {
        case 0:
          Colour = 0x00FF00FF; // magenta
          break;
        case 1:
          Colour = 0x0000FFFF; // cyan
          break;
        default:
          Colour = 0x00FFFF00; // yellow
          break;
      }
      Framebuffer[Y * KBL_PAINT_WIDTH + X] = Colour;
    }
  }

  return EFI_SUCCESS;
}
