/** @file
  Key input abstraction for the KBL menu.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/KblInput.h>

STATIC
KBL_KEY
KblInputMap (
  IN EFI_INPUT_KEY  *Key
  )
{
  switch (Key->ScanCode) {
    case SCAN_UP:
      return KBL_KEY_UP;
    case SCAN_DOWN:
      return KBL_KEY_DOWN;
    case SCAN_LEFT:
      return KBL_KEY_LEFT;
    case SCAN_RIGHT:
      return KBL_KEY_RIGHT;
    case SCAN_ESC:
      return KBL_KEY_BACK;
    default:
      break;
  }

  switch (Key->UnicodeChar) {
    case CHAR_CARRIAGE_RETURN:
    case L' ':
      return KBL_KEY_SELECT;
    case L'w':
    case L'W':
      return KBL_KEY_UP;
    case L's':
    case L'S':
      return KBL_KEY_DOWN;
    case L'a':
    case L'A':
      return KBL_KEY_LEFT;
    case L'd':
    case L'D':
      return KBL_KEY_RIGHT;
    case L'q':
    case L'Q':
      return KBL_KEY_QUIT;
    default:
      return KBL_KEY_NONE;
  }
}

VOID
KblInputFlush (
  VOID
  )
{
  EFI_INPUT_KEY  Key;

  if (gST == NULL || gST->ConIn == NULL) {
    return;
  }
  while (gST->ConIn->ReadKeyStroke (gST->ConIn, &Key) == EFI_SUCCESS) {
    // drain
  }
}

KBL_KEY
KblInputReadKey (
  VOID
  )
{
  EFI_STATUS     Status;
  EFI_INPUT_KEY  Key;
  UINTN          Index;
  KBL_KEY        Mapped;

  if (gST == NULL || gST->ConIn == NULL) {
    return KBL_KEY_QUIT;
  }

  for (;;) {
    Status = gBS->WaitForEvent (1, &gST->ConIn->WaitForKey, &Index);
    if (EFI_ERROR (Status)) {
      return KBL_KEY_QUIT;
    }

    Status = gST->ConIn->ReadKeyStroke (gST->ConIn, &Key);
    if (EFI_ERROR (Status)) {
      continue;
    }

    Mapped = KblInputMap (&Key);
    if (Mapped != KBL_KEY_NONE) {
      return Mapped;
    }
  }
}
