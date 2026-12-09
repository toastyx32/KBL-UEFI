/** @file
  Software framebuffer renderer (GOP based, CPU only).

  All drawing goes into a RAM back buffer; KblUiPresent() copies it to the
  video memory with GOP Blt. No GPU acceleration is used or needed.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Protocol/GraphicsOutput.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/KblUi.h>
#include "KblUiFont.h"

STATIC
UINT32
KblUiPackComponent (
  IN UINT8   Value,
  IN UINT32  Mask
  )
{
  UINT32  Shift;
  UINT32  Bits;

  if (Mask == 0) {
    return 0;
  }
  Shift = (UINT32)LowBitSet32 (Mask);
  Bits  = (UINT32)(HighBitSet32 (Mask) - (INTN)Shift + 1);
  if (Bits > 8) {
    Bits = 8;
  }
  return ((UINT32)Value >> (8 - Bits)) << Shift;
}

STATIC
UINT32
KblUiPackPixel (
  IN KBL_UI  *Ui,
  IN UINT32  Rgb
  )
{
  UINT8  R;
  UINT8  G;
  UINT8  B;

  R = (UINT8)((Rgb >> 16) & 0xFF);
  G = (UINT8)((Rgb >> 8) & 0xFF);
  B = (UINT8)(Rgb & 0xFF);

  switch (Ui->Gop->Mode->Info->PixelFormat) {
    case PixelRedGreenBlueReserved8BitPerColor:
      // Memory order R,G,B -> little-endian value B<<16 | G<<8 | R
      return ((UINT32)B << 16) | ((UINT32)G << 8) | R;
    case PixelBlueGreenRedReserved8BitPerColor:
      // Memory order B,G,R -> little-endian value R<<16 | G<<8 | B
      return ((UINT32)R << 16) | ((UINT32)G << 8) | B;
    case PixelBitMask:
      return KblUiPackComponent (R, Ui->Gop->Mode->Info->PixelInformation.RedMask)
             | KblUiPackComponent (G, Ui->Gop->Mode->Info->PixelInformation.GreenMask)
             | KblUiPackComponent (B, Ui->Gop->Mode->Info->PixelInformation.BlueMask);
    default:
      return Rgb;
  }
}

STATIC
VOID
KblUiBlendPacked (
  IN OUT KBL_UI  *Ui,
  IN     UINTN   X,
  IN     UINTN   Y,
  IN     UINT32  Foreground,
  IN     UINT8   Alpha
  )
{
  UINT32  Background;
  UINT8   *Fg;
  UINT8   *Bg;
  UINT8   Out[4];
  UINTN   Index;

  if (Alpha == 0 || X >= Ui->Width || Y >= Ui->Height) {
    return;
  }

  Background = Ui->BackBuffer[Y * Ui->Width + X];
  Fg = (UINT8 *)&Foreground;
  Bg = (UINT8 *)&Background;
  for (Index = 0; Index < 4; Index++) {
    Out[Index] = (UINT8)(((UINTN)Fg[Index] * Alpha + (UINTN)Bg[Index] * (255 - Alpha)) / 255);
  }
  CopyMem (&Ui->BackBuffer[Y * Ui->Width + X], Out, sizeof (Out));
}

EFI_STATUS
KblUiInit (
  OUT KBL_UI  *Ui
  )
{
  EFI_STATUS                    Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL  *Gop;

  if (Ui == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  ZeroMem (Ui, sizeof (*Ui));

  Status = gBS->LocateProtocol (&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Ui->Gop    = Gop;
  Ui->Width  = Gop->Mode->Info->HorizontalResolution;
  Ui->Height = Gop->Mode->Info->VerticalResolution;
  Ui->Scale  = MIN (Ui->Width / 320, Ui->Height / 240);
  if (Ui->Scale < 2) {
    Ui->Scale = 2;
  }
  if (Ui->Scale > 4) {
    Ui->Scale = 4;
  }

  Ui->BackBuffer = AllocatePool (Ui->Width * Ui->Height * sizeof (UINT32));
  if (Ui->BackBuffer == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Ui->Ready = TRUE;
  return EFI_SUCCESS;
}

VOID
KblUiShutdown (
  IN OUT KBL_UI  *Ui
  )
{
  if (Ui == NULL) {
    return;
  }
  if (Ui->BackBuffer != NULL) {
    FreePool (Ui->BackBuffer);
    Ui->BackBuffer = NULL;
  }
  Ui->Ready = FALSE;
}

VOID
KblUiClear (
  IN OUT KBL_UI  *Ui,
  IN     UINT32  Rgb
  )
{
  KblUiFillRect (Ui, 0, 0, Ui->Width, Ui->Height, Rgb);
}

VOID
KblUiFillRect (
  IN OUT KBL_UI  *Ui,
  IN     UINTN   X,
  IN     UINTN   Y,
  IN     UINTN   Width,
  IN     UINTN   Height,
  IN     UINT32  Rgb
  )
{
  UINT32  Pixel;
  UINTN   Row;
  UINTN   Col;

  if (Ui == NULL || Ui->BackBuffer == NULL || Width == 0 || Height == 0) {
    return;
  }
  if (X >= Ui->Width || Y >= Ui->Height) {
    return;
  }
  if (X + Width > Ui->Width) {
    Width = Ui->Width - X;
  }
  if (Y + Height > Ui->Height) {
    Height = Ui->Height - Y;
  }

  Pixel = KblUiPackPixel (Ui, Rgb);
  for (Row = 0; Row < Height; Row++) {
    UINT32 *Line = Ui->BackBuffer + (Y + Row) * Ui->Width + X;
    for (Col = 0; Col < Width; Col++) {
      Line[Col] = Pixel;
    }
  }
}

VOID
KblUiDrawText (
  IN OUT KBL_UI       *Ui,
  IN     UINTN        X,
  IN     UINTN        Y,
  IN     UINTN        Scale,
  IN     CONST CHAR16 *Text,
  IN     UINT32       Rgb
  )
{
  CONST UINT8  *Glyph;
  UINTN        Row;
  UINTN        Col;
  UINTN        Dx;
  UINTN        Dy;
  UINTN        Cursor;
  UINT32       Foreground;
  UINT8        Alpha;

  if (Ui == NULL || Text == NULL || Scale == 0) {
    return;
  }

  Foreground = KblUiPackPixel (Ui, Rgb);
  Cursor     = X;
  while (*Text != L'\0') {
    Glyph = KblFontGlyph ((CHAR8)(*Text & 0x7F));
    for (Row = 0; Row < KBL_FONT_HEIGHT; Row++) {
      for (Col = 0; Col < KBL_FONT_WIDTH; Col++) {
        Alpha = Glyph[Row * KBL_FONT_WIDTH + Col];
        if (Alpha == 0) {
          continue;
        }
        for (Dy = 0; Dy < Scale; Dy++) {
          for (Dx = 0; Dx < Scale; Dx++) {
            KblUiBlendPacked (
              Ui,
              Cursor + Col * Scale + Dx,
              Y + Row * Scale + Dy,
              Foreground,
              Alpha
              );
          }
        }
      }
    }
    Cursor += KBL_FONT_WIDTH * Scale;
    Text++;
  }
}

UINTN
KblUiTextWidth (
  IN CONST CHAR16  *Text,
  IN UINTN         Scale
  )
{
  if (Text == NULL) {
    return 0;
  }
  return StrLen (Text) * KBL_FONT_WIDTH * Scale;
}

UINTN
KblUiDrawTextWrapped (
  IN OUT KBL_UI       *Ui,
  IN     UINTN        X,
  IN     UINTN        Y,
  IN     UINTN        MaxWidth,
  IN     UINTN        Scale,
  IN     CONST CHAR16 *Text,
  IN     UINT32       Rgb
  )
{
  UINTN        LineY;
  UINTN        CursorX;
  UINTN        WordWidth;
  UINTN        CharWidth;
  CONST CHAR16 *Word;
  CHAR16       Buffer[128];
  UINTN        Length;
  UINTN        Index;

  if (Ui == NULL || Text == NULL || Scale == 0 || MaxWidth == 0) {
    return Y;
  }

  LineY   = Y;
  CursorX = X;
  CharWidth = KBL_FONT_WIDTH * Scale;

  while (*Text != L'\0') {
    while (*Text == L' ') {
      Text++;
    }
    if (*Text == L'\0') {
      break;
    }

    Word = Text;
    while (*Text != L'\0' && *Text != L' ') {
      Text++;
    }
    Length = (UINTN)(Text - Word);
    if (Length > ARRAY_SIZE (Buffer) - 1) {
      Length = ARRAY_SIZE (Buffer) - 1;
    }
    CopyMem (Buffer, Word, Length * sizeof (CHAR16));
    Buffer[Length] = L'\0';
    WordWidth = KblUiTextWidth (Buffer, Scale);

    if (CursorX != X && (CursorX + WordWidth > X + MaxWidth)) {
      CursorX = X;
      LineY  += (KBL_FONT_HEIGHT + 2) * Scale;
    }

    if (WordWidth <= MaxWidth) {
      KblUiDrawText (Ui, CursorX, LineY, Scale, Buffer, Rgb);
      CursorX += WordWidth + CharWidth;
    } else {
      // Break an over-long word character by character.
      for (Index = 0; Index < Length; Index++) {
        if (CursorX + CharWidth > X + MaxWidth) {
          CursorX = X;
          LineY  += (KBL_FONT_HEIGHT + 2) * Scale;
        }
        Buffer[0] = Word[Index];
        Buffer[1] = L'\0';
        KblUiDrawText (Ui, CursorX, LineY, Scale, Buffer, Rgb);
        CursorX += CharWidth;
      }
      CursorX += CharWidth;
    }
  }

  return LineY + (KBL_FONT_HEIGHT + 2) * Scale;
}

VOID
KblUiPresent (
  IN OUT KBL_UI  *Ui
  )
{
  if (Ui == NULL || !Ui->Ready) {
    return;
  }
  Ui->Gop->Blt (
              Ui->Gop,
              (EFI_GRAPHICS_OUTPUT_BLT_PIXEL *)Ui->BackBuffer,
              EfiBltBufferToVideo,
              0,
              0,
              0,
              0,
              Ui->Width,
              Ui->Height,
              Ui->Width * sizeof (UINT32)
              );
}
