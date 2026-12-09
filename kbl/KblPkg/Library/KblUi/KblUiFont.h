/** @file
  Embedded glyph atlas (extracted from rEFInd's font strips).

  SPDX-License-Identifier: OFL-1.1
**/

#ifndef KBL_UI_FONT_H_
#define KBL_UI_FONT_H_

#include <Uefi.h>

/**
  Return the alpha coverage for one ASCII character.

  The returned buffer is KBL_FONT_WIDTH * KBL_FONT_HEIGHT bytes, row major,
  one byte of alpha per pixel.
**/
CONST UINT8 *
KblFontGlyph (
  IN CHAR8  Char
  );

#endif // KBL_UI_FONT_H_
