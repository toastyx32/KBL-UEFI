/** @file
  Key input abstraction for the KBL menu.

  On phones the volume up/down and power keys are delivered by the platform
  keypad driver through EFI_SIMPLE_TEXT_INPUT_PROTOCOL, usually as the UP/DOWN
  scan codes and ENTER/ESC. The same mapping is used by QEMU's keyboard, so the
  menu is testable on the host.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_INPUT_H_
#define KBL_INPUT_H_

#include <Uefi.h>

typedef enum {
  KBL_KEY_NONE = 0,
  KBL_KEY_UP,
  KBL_KEY_DOWN,
  KBL_KEY_LEFT,
  KBL_KEY_RIGHT,
  KBL_KEY_SELECT,   // power / enter
  KBL_KEY_BACK,     // escape
  KBL_KEY_QUIT
} KBL_KEY;

/**
  Drain any queued keys (e.g. a key held during firmware boot).
**/
VOID
KblInputFlush (
  VOID
  );

/**
  Block until a mapped key is pressed.
**/
KBL_KEY
KblInputReadKey (
  VOID
  );

#endif // KBL_INPUT_H_
