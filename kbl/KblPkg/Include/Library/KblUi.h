/** @file
  Software framebuffer renderer (GOP based, CPU only).

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#ifndef KBL_UI_H_
#define KBL_UI_H_

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>

#define KBL_COLOR_RGB(r, g, b)  (((UINT32)(r) << 16) | ((UINT32)(g) << 8) | (UINT32)(b))

// rEFInd-derived Liberation Mono glyph cell (see KblUiFont.c).
#define KBL_FONT_WIDTH   8
#define KBL_FONT_HEIGHT  14

typedef struct {
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *Gop;
  UINT32                       *BackBuffer;
  UINTN                        Width;
  UINTN                        Height;
  UINTN                        Scale;      // base font scale
  BOOLEAN                      Ready;
} KBL_UI;

/**
  Locate GOP, size the back buffer and compute the UI scale.
**/
EFI_STATUS
KblUiInit (
  OUT KBL_UI  *Ui
  );

VOID
KblUiShutdown (
  IN OUT KBL_UI  *Ui
  );

VOID
KblUiClear (
  IN OUT KBL_UI  *Ui,
  IN     UINT32  Rgb
  );

VOID
KblUiFillRect (
  IN OUT KBL_UI  *Ui,
  IN     UINTN   X,
  IN     UINTN   Y,
  IN     UINTN   Width,
  IN     UINTN   Height,
  IN     UINT32  Rgb
  );

VOID
KblUiDrawText (
  IN OUT KBL_UI       *Ui,
  IN     UINTN        X,
  IN     UINTN        Y,
  IN     UINTN        Scale,
  IN     CONST CHAR16 *Text,
  IN     UINT32       Rgb
  );

UINTN
KblUiTextWidth (
  IN CONST CHAR16  *Text,
  IN UINTN         Scale
  );

/**
  Draw text with word wrapping at MaxWidth. Returns the Y coordinate just
  below the last line. Long words are broken character by character.
**/
UINTN
KblUiDrawTextWrapped (
  IN OUT KBL_UI       *Ui,
  IN     UINTN        X,
  IN     UINTN        Y,
  IN     UINTN        MaxWidth,
  IN     UINTN        Scale,
  IN     CONST CHAR16 *Text,
  IN     UINT32       Rgb
  );

VOID
KblUiPresent (
  IN OUT KBL_UI  *Ui
  );

#endif // KBL_UI_H_
