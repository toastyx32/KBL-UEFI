/** @file
  Embedded 8x8 bitmap font.

  SPDX-License-Identifier: CC0-1.0
**/

#ifndef KBL_UI_FONT_H_
#define KBL_UI_FONT_H_

#include <Uefi.h>

/**
  Return the 8x8 glyph for an ASCII character (rows top to bottom, bit 0 = left).
**/
CONST UINT8 *
KblFontGlyph (
  IN CHAR8  Char
  );

#endif // KBL_UI_FONT_H_
