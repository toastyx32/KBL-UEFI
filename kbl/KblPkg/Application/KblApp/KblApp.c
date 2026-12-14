/** @file
  KBL-UEFI boot manager.

  Runs inside the KBL EDK2 firmware environment started by BootShim from the
  Android boot image, discovers the KBL Store, lists slots and boots the
  selected entry after a confirmation dialog.

  Controls (phone): volume up/down to move, power to select.
  Controls (QEMU): arrow keys to move, enter/space to select, escape to go back.

  SPDX-License-Identifier: GPL-3.0-or-later
**/

#include <Uefi.h>
#include <Guid/FileInfo.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/PrintLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/KblCore.h>
#include <Library/KblStore.h>
#include <Library/KblBootImage.h>
#include <Library/KblUi.h>
#include <Library/KblInput.h>
#include <Library/KblLinuxLoader.h>
#include <Library/KblResources.h>

// Dimmed black/green palette.
#define KBL_BG           0x000000
#define KBL_PANEL        0x06120A
#define KBL_BORDER       0x123A20
#define KBL_TEXT         0xD8E6DC
#define KBL_MUTED        0x3C7A52
#define KBL_ACCENT       0x7CFF9B
#define KBL_ACCENT_DARK  0x001008
#define KBL_GOOD         0x4FD37C
#define KBL_WARN         0xC9A227

typedef enum {
  KBL_SCREEN_MENU = 0,
  KBL_SCREEN_CONFIRM,
  KBL_SCREEN_MESSAGE
} KBL_SCREEN;

typedef struct {
  KBL_UI                 Ui;
  KBL_STORE              Store;
  EFI_HANDLE             ImageHandle;
  KBL_SCREEN             Screen;
  UINTN                  Selected;
  UINTN                  Top;
  UINTN                  ConfirmChoice;   // 0 = Boot, 1 = Cancel
  CHAR16                 Message[192];
  BOOLEAN                StoreFound;
  BOOLEAN                ConfirmRecovery;
  BOOLEAN                HasBoot;
  KBL_BOOT_IMAGE         Boot;
  BOOLEAN                HasVendor;
  KBL_VENDOR_BOOT_IMAGE  Vendor;
} KBL_APP;

STATIC
VOID
KblSizeString (
  IN  UINT64  Bytes,
  OUT CHAR16  *Buffer,
  IN  UINTN   BufferSize
  )
{
  if (Bytes >= 1024 * 1024) {
    UnicodeSPrint (
      Buffer,
      BufferSize,
      L"%u.%u MiB",
      (UINT32)(Bytes / (1024 * 1024)),
      (UINT32)((Bytes % (1024 * 1024)) * 10 / (1024 * 1024))
      );
  } else if (Bytes >= 1024) {
    UnicodeSPrint (
      Buffer,
      BufferSize,
      L"%u.%u KiB",
      (UINT32)(Bytes / 1024),
      (UINT32)((Bytes % 1024) * 10 / 1024)
      );
  } else {
    UnicodeSPrint (Buffer, BufferSize, L"%u B", (UINT32)Bytes);
  }
}

STATIC
CONST CHAR16 *
KblSlotStatus (
  IN KBL_SLOT  *Slot,
  OUT CHAR16   *Buffer,
  IN  UINTN    BufferSize
  )
{
  if (Slot->IsRecovery) {
    UnicodeSPrint (Buffer, BufferSize, L"BUNDLED");
  } else if (Slot->HasOs && Slot->HasData) {
    UnicodeSPrint (Buffer, BufferSize, L"OS + DATA");
  } else if (Slot->HasOs) {
    UnicodeSPrint (Buffer, BufferSize, L"OS ONLY");
  } else if (Slot->HasData) {
    UnicodeSPrint (Buffer, BufferSize, L"DATA ONLY");
  } else {
    UnicodeSPrint (Buffer, BufferSize, L"EMPTY");
  }
  return Buffer;
}

STATIC
BOOLEAN
KblStockSuper (
  IN CONST CHAR8  *Cmdline
  )
{
  return (BOOLEAN)(AsciiStrStr (Cmdline, "kbl.super=stock") != NULL);
}

STATIC
VOID
KblDrawButton (
  IN KBL_UI       *Ui,
  IN UINTN        X,
  IN UINTN        Y,
  IN UINTN        Width,
  IN UINTN        Height,
  IN CONST CHAR16 *Label,
  IN BOOLEAN      Selected
  )
{
  UINTN  Scale;
  UINTN  TextWidth;

  Scale     = Ui->Scale;
  TextWidth = KblUiTextWidth (Label, Scale);

  KblUiFillRect (Ui, X, Y, Width, Height, Selected ? KBL_ACCENT : KBL_BG);
  if (!Selected) {
    KblUiFillRect (Ui, X, Y, Width, Scale, KBL_BORDER);
    KblUiFillRect (Ui, X, Y + Height - Scale, Width, Scale, KBL_BORDER);
    KblUiFillRect (Ui, X, Y, Scale, Height, KBL_BORDER);
    KblUiFillRect (Ui, X + Width - Scale, Y, Scale, Height, KBL_BORDER);
  }
  KblUiDrawText (
    Ui,
    X + (Width - TextWidth) / 2,
    Y + (Height - 8 * Scale) / 2,
    Scale,
    Label,
    Selected ? KBL_ACCENT_DARK : KBL_TEXT
    );
}

STATIC
VOID
KblDrawHeader (
  IN KBL_APP  *App
  )
{
  KBL_UI  *Ui;
  UINTN   Scale;
  UINTN   Margin;
  UINTN   Width;

  Ui     = &App->Ui;
  Scale  = Ui->Scale;
  Margin = 6 * Scale;

  Width = KblUiTextWidth (L"KBL-UEFI", 2 * Scale);
  KblUiDrawText (Ui, (Ui->Width - Width) / 2, Margin - Scale, 2 * Scale, L"KBL-UEFI", KBL_TEXT);
  Width = KblUiTextWidth (L"KernelBootloader-UEFI / a52sxq", Scale);
  KblUiDrawText (Ui, (Ui->Width - Width) / 2, Margin + 30 * Scale, Scale, L"KernelBootloader-UEFI / a52sxq", KBL_MUTED);
  KblUiFillRect (Ui, Margin, Margin + 46 * Scale, Ui->Width - 2 * Margin, Scale, KBL_BORDER);
}

// rEFInd-style entry tile: a square "icon" with the slot's initial.
STATIC
VOID
KblDrawTile (
  IN KBL_UI   *Ui,
  IN UINTN    X,
  IN UINTN    Y,
  IN UINTN    Size,
  IN CHAR16   Letter,
  IN BOOLEAN  Selected
  )
{
  UINTN   Scale;
  CHAR16  Text[2];
  UINTN   TextWidth;
  UINTN   TextHeight;
  UINTN   TextX;
  UINTN   TextY;

  Scale      = Ui->Scale;
  Text[0]    = Letter;
  Text[1]    = L'\0';
  TextWidth  = KblUiTextWidth (Text, 2 * Scale);
  TextHeight = KBL_FONT_HEIGHT * 2 * Scale;
  TextX      = X + (Size - TextWidth) / 2;
  TextY      = Y + (Size - TextHeight) / 2;

  if (Selected) {
    KblUiFillRect (Ui, X, Y, Size, Size, KBL_ACCENT);
    KblUiFillRect (Ui, X + 2 * Scale, Y + 2 * Scale, Size - 4 * Scale, Size - 4 * Scale, KBL_BG);
    KblUiDrawText (Ui, TextX, TextY, 2 * Scale, Text, KBL_ACCENT);
  } else {
    KblUiFillRect (Ui, X, Y, Size, Size, KBL_PANEL);
    KblUiFillRect (Ui, X, Y, Size, Scale, KBL_BORDER);
    KblUiFillRect (Ui, X, Y + Size - Scale, Size, Scale, KBL_BORDER);
    KblUiFillRect (Ui, X, Y, Scale, Size, KBL_BORDER);
    KblUiFillRect (Ui, X + Size - Scale, Y, Scale, Size, KBL_BORDER);
    KblUiDrawText (Ui, TextX, TextY, 2 * Scale, Text, KBL_MUTED);
  }
}

STATIC
VOID
KblRenderMenu (
  IN KBL_APP  *App
  )
{
  KBL_UI    *Ui;
  UINTN     Scale;
  UINTN     Margin;
  UINTN     TileSize;
  UINTN     EntryHeight;
  UINTN     Gap;
  UINTN     ListTop;
  UINTN     FooterHeight;
  UINTN     Available;
  UINTN     Visible;
  UINTN     Count;
  UINTN     Index;
  UINTN     StartY;
  UINTN     Total;
  UINTN     Y;
  UINTN     TileX;
  UINTN     TextWidth;
  UINTN     LineWidth;
  CHAR16    Status[32];
  CHAR16    Description[96];
  KBL_SLOT  *Slot;

  Ui           = &App->Ui;
  Scale        = Ui->Scale;
  Margin       = 6 * Scale;
  TileSize     = 22 * Scale;
  EntryHeight  = TileSize + 50 * Scale;
  Gap          = 4 * Scale;
  ListTop      = 56 * Scale;
  FooterHeight = 34 * Scale;
  Count        = App->Store.SlotCount;
  Available    = Ui->Height - ListTop - FooterHeight - Margin;
  Visible      = Available / (EntryHeight + Gap);
  if (Visible == 0) {
    Visible = 1;
  }

  KblUiClear (Ui, KBL_BG);
  KblDrawHeader (App);

  if (Count == 0) {
    KblUiDrawText (
      Ui,
      (Ui->Width - KblUiTextWidth (L"No slots in the KBL Store", Scale)) / 2,
      Ui->Height / 2,
      Scale,
      L"No slots in the KBL Store",
      KBL_WARN
      );
  } else {
    if (App->Selected < App->Top) {
      App->Top = App->Selected;
    }
    if (App->Selected >= App->Top + Visible) {
      App->Top = App->Selected - Visible + 1;
    }

    Total  = Count * (EntryHeight + Gap) - Gap;
    StartY = ListTop;
    if (Count <= Visible) {
      StartY += (Available - Total) / 2;
    }

    for (Index = App->Top; Index < MIN (Count, App->Top + Visible); Index++) {
      BOOLEAN  IsSelected;

      Slot       = &App->Store.Slots[Index];
      IsSelected = (Index == App->Selected);
      Y          = StartY + (Index - App->Top) * (EntryHeight + Gap);
      TileX      = (Ui->Width - TileSize) / 2;

      KblDrawTile (Ui, TileX, Y, TileSize, Slot->Name[0], IsSelected);

      TextWidth = KblUiTextWidth (Slot->Name, 2 * Scale);
      if (TextWidth > Ui->Width - 2 * Margin) {
        KblUiDrawTextWrapped (
          Ui,
          Margin,
          Y + TileSize + 3 * Scale,
          Ui->Width - 2 * Margin,
          2 * Scale,
          Slot->Name,
          IsSelected ? KBL_ACCENT : KBL_TEXT
          );
      } else {
        KblUiDrawText (
          Ui,
          (Ui->Width - TextWidth) / 2,
          Y + TileSize + 3 * Scale,
          2 * Scale,
          Slot->Name,
          IsSelected ? KBL_ACCENT : KBL_TEXT
          );
      }

      KblUiDrawText (
        Ui,
        (Ui->Width - KblUiTextWidth (KblSlotStatus (Slot, Status, sizeof (Status)), Scale)) / 2,
        Y + TileSize + 33 * Scale,
        Scale,
        Status,
        Slot->HasData ? KBL_MUTED : KBL_WARN
        );

      if (IsSelected) {
        LineWidth = MAX (TextWidth, 18 * Scale);
        if (LineWidth > Ui->Width - 2 * Margin) {
          LineWidth = Ui->Width - 2 * Margin;
        }
        KblUiFillRect (
          Ui,
          (Ui->Width - LineWidth) / 2,
          Y + TileSize + 49 * Scale,
          LineWidth,
          2 * Scale,
          KBL_ACCENT
          );
      }
    }

    // rEFInd-style description of the selected entry.
    Slot = &App->Store.Slots[App->Selected];
    if (Slot->HasOs && Slot->HasData) {
      UnicodeSPrint (Description, sizeof (Description), L"Ready - OS image and data image present");
    } else if (Slot->HasOs) {
      UnicodeSPrint (Description, sizeof (Description), L"Not bootable - Android needs a data image");
    } else {
      UnicodeSPrint (Description, sizeof (Description), L"No OS image in this slot");
    }
    KblUiDrawText (
      Ui,
      (Ui->Width - KblUiTextWidth (Description, Scale)) / 2,
      Ui->Height - Margin - 32 * Scale,
      Scale,
      Description,
      (Slot->HasOs && Slot->HasData) ? KBL_MUTED : KBL_WARN
      );
  }

  KblUiDrawText (
    Ui,
    (Ui->Width - KblUiTextWidth (L"VOL UP/DN  MOVE     POWER  SELECT", Scale)) / 2,
    Ui->Height - Margin - 14 * Scale,
    Scale,
    L"VOL UP/DN  MOVE     POWER  SELECT",
    KBL_MUTED
    );
}

STATIC
VOID
KblRenderConfirm (
  IN KBL_APP  *App
  )
{
  KBL_UI    *Ui;
  UINTN     Scale;
  UINTN     Margin;
  UINTN     BoxWidth;
  UINTN     BoxHeight;
  UINTN     BoxX;
  UINTN     BoxY;
  UINTN     ButtonWidth;
  UINTN     ButtonY;
  UINTN     TextY;
  CHAR16    Line[192];
  CHAR16    SizeKernel[32];
  CHAR16    SizeRamdisk[32];
  KBL_SLOT  *Slot;

  Ui      = &App->Ui;
  Scale   = Ui->Scale;
  Margin  = 6 * Scale;
  Slot    = &App->Store.Slots[App->Selected];

  KblRenderMenu (App);

  BoxWidth  = MIN (Ui->Width - 4 * Margin, 250 * Scale);
  BoxHeight = 150 * Scale;
  BoxX      = (Ui->Width - BoxWidth) / 2;
  BoxY      = (Ui->Height - BoxHeight) / 2;

  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, BoxHeight, KBL_PANEL);
  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, Scale, KBL_ACCENT);
  KblUiFillRect (Ui, BoxX, BoxY + BoxHeight - Scale, BoxWidth, Scale, KBL_BORDER);
  KblUiFillRect (Ui, BoxX, BoxY, Scale, BoxHeight, KBL_BORDER);
  KblUiFillRect (Ui, BoxX + BoxWidth - Scale, BoxY, Scale, BoxHeight, KBL_BORDER);

  TextY = BoxY + 6 * Scale;
  KblUiDrawText (Ui, BoxX + 7 * Scale, TextY, Scale, L"BOOT SYSTEM", KBL_MUTED);
  TextY += 12 * Scale;

  TextY = KblUiDrawTextWrapped (
            Ui,
            BoxX + 7 * Scale,
            TextY,
            BoxWidth - 14 * Scale,
            2 * Scale,
            Slot->Name,
            KBL_TEXT
            );
  TextY += 2 * Scale;

  if (App->HasBoot) {
    KblSizeString (App->Boot.KernelSize, SizeKernel, sizeof (SizeKernel));
    KblSizeString (App->Boot.RamdiskSize, SizeRamdisk, sizeof (SizeRamdisk));
    UnicodeSPrint (
      Line,
      sizeof (Line),
      L"boot.img v%u   kernel %s   ramdisk %s",
      App->Boot.HeaderVersion,
      SizeKernel,
      SizeRamdisk
      );
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              Line,
              KBL_MUTED
              );
  } else {
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              L"boot.img missing or unreadable",
              KBL_WARN
              );
  }

  if (App->HasVendor) {
    UnicodeSPrint (
      Line,
      sizeof (Line),
      L"vendor_boot v%u   dtb %u B   fragments %u",
      App->Vendor.HeaderVersion,
      App->Vendor.DtbSize,
      App->Vendor.FragmentCount
      );
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              Line,
              KBL_MUTED
              );
  } else {
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              L"vendor_boot.img missing",
              KBL_MUTED
              );
  }

  if (App->HasBoot && KblStockSuper (App->Boot.Cmdline)) {
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              L"SUPER: stock partition (not a KBL image)",
              KBL_GOOD
              );
  }

  if (!Slot->HasData) {
    TextY = KblUiDrawTextWrapped (
              Ui,
              BoxX + 7 * Scale,
              TextY,
              BoxWidth - 14 * Scale,
              Scale,
              L"NO DATA IMAGE - Android will not boot",
              KBL_WARN
              );
  }

  ButtonWidth = (BoxWidth - 21 * Scale) / 2;
  ButtonY     = BoxY + BoxHeight - 24 * Scale;
  KblDrawButton (
    Ui,
    BoxX + 7 * Scale,
    ButtonY,
    ButtonWidth,
    18 * Scale,
    L"BOOT",
    App->ConfirmChoice == 0
    );
  KblDrawButton (
    Ui,
    BoxX + 14 * Scale + ButtonWidth,
    ButtonY,
    ButtonWidth,
    18 * Scale,
    L"CANCEL",
    App->ConfirmChoice == 1
    );
}

STATIC
VOID
KblRenderMessage (
  IN KBL_APP  *App
  )
{
  KBL_UI  *Ui;
  UINTN   Scale;
  UINTN   Margin;
  UINTN   BoxWidth;
  UINTN   BoxHeight;
  UINTN   BoxX;
  UINTN   BoxY;

  Ui      = &App->Ui;
  Scale   = Ui->Scale;
  Margin  = 6 * Scale;

  KblRenderMenu (App);

  BoxWidth  = MIN (Ui->Width - 4 * Margin, 250 * Scale);
  BoxHeight = 64 * Scale;
  BoxX      = (Ui->Width - BoxWidth) / 2;
  BoxY      = (Ui->Height - BoxHeight) / 2;

  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, BoxHeight, KBL_PANEL);
  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, Scale, KBL_ACCENT);
  KblUiFillRect (Ui, BoxX, BoxY + BoxHeight - Scale, BoxWidth, Scale, KBL_BORDER);

  KblUiDrawTextWrapped (
    Ui,
    BoxX + 7 * Scale,
    BoxY + 7 * Scale,
    BoxWidth - 14 * Scale,
    Scale,
    App->Message,
    KBL_TEXT
    );
  KblUiDrawText (
    Ui,
    BoxX + 7 * Scale,
    BoxY + BoxHeight - 20 * Scale,
    Scale,
    L"POWER to continue",
    KBL_MUTED
    );
}

STATIC
VOID
KblDraw (
  IN KBL_APP  *App
  )
{
  switch (App->Screen) {
    case KBL_SCREEN_CONFIRM:
      KblRenderConfirm (App);
      break;
    case KBL_SCREEN_MESSAGE:
      KblRenderMessage (App);
      break;
    case KBL_SCREEN_MENU:
    default:
      KblRenderMenu (App);
      break;
  }
  KblUiPresent (&App->Ui);
}

STATIC
VOID
KblLoadSlotInfo (
  IN KBL_APP  *App
  )
{
  EFI_STATUS  Status;
  CHAR16      Path[KBL_SLOT_NAME_MAX + 32];
  VOID        *Data;
  UINTN       Size;
  KBL_SLOT    *Slot;

  App->HasBoot   = FALSE;
  App->HasVendor = FALSE;
  ZeroMem (&App->Boot, sizeof (App->Boot));
  ZeroMem (&App->Vendor, sizeof (App->Vendor));

  Slot = &App->Store.Slots[App->Selected];
  App->ConfirmRecovery = Slot->IsRecovery;
  if (Slot->IsRecovery) {
    return;
  }

  UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\boot.img", Slot->Name);
  Status = KblStoreReadFile (&App->Store, Path, KBL_BOOT_PAGE_SIZE, &Data, &Size);
  if (!EFI_ERROR (Status)) {
    App->HasBoot = !EFI_ERROR (KblBootImageParseHeader (Data, Size, &App->Boot));
    FreePool (Data);
  }

  UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\vendor_boot.img", Slot->Name);
  Status = KblStoreReadFile (&App->Store, Path, 4 * 1024 * 1024, &Data, &Size);
  if (!EFI_ERROR (Status)) {
    App->HasVendor = !EFI_ERROR (KblVendorBootParse (Data, Size, &App->Vendor));
    FreePool (Data);
  }
}

STATIC
VOID
KblLogSlotImages (
  IN KBL_APP  *App
  )
{
  UINTN                  Index;
  KBL_SLOT               *Slot;
  CHAR16                 Path[KBL_SLOT_NAME_MAX + 32];
  VOID                   *Data;
  UINTN                  Size;
  EFI_STATUS             Status;
  KBL_BOOT_IMAGE         Boot;
  KBL_VENDOR_BOOT_IMAGE  Vendor;

  Print (L"KBL: store on '%s'\n", App->Store.PartitionName);
  for (Index = 0; Index < App->Store.SlotCount; Index++) {
    Slot = &App->Store.Slots[Index];
    if (Slot->IsRecovery) {
      continue;
    }
    Print (
      L"KBL: slot %s (OS %d, DATA %d)\n",
      Slot->Name,
      Slot->HasOs,
      Slot->HasData
      );
    if (!Slot->HasOs) {
      continue;
    }

    UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\boot.img", Slot->Name);
    Status = KblStoreReadFile (&App->Store, Path, KBL_BOOT_PAGE_SIZE, &Data, &Size);
    if (!EFI_ERROR (Status)) {
      ZeroMem (&Boot, sizeof (Boot));
      Status = KblBootImageParseHeader (Data, Size, &Boot);
      if (!EFI_ERROR (Status)) {
        Print (
          L"KBL:   boot.img v%u kernel=%u ramdisk=%u\n",
          Boot.HeaderVersion,
          Boot.KernelSize,
          Boot.RamdiskSize
          );
        if (KblStockSuper (Boot.Cmdline)) {
          Print (L"KBL:   super: STOCK partition\n");
        }
      }
      FreePool (Data);
    }

    UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\vendor_boot.img", Slot->Name);
    Status = KblStoreReadFile (&App->Store, Path, 4 * 1024 * 1024, &Data, &Size);
    if (!EFI_ERROR (Status)) {
      ZeroMem (&Vendor, sizeof (Vendor));
      Status = KblVendorBootParse (Data, Size, &Vendor);
      if (!EFI_ERROR (Status)) {
        Print (
          L"KBL:   vendor_boot v%u ramdisk=%u dtb=%u fragments=%u\n",
          Vendor.HeaderVersion,
          Vendor.VendorRamdiskSize,
          Vendor.DtbSize,
          Vendor.FragmentCount
          );
      }
      FreePool (Data);
    }
  }
}

STATIC
BOOLEAN
KblPreparePayload (
  IN  KBL_APP         *App,
  IN  CONST UINT8     *Kernel,
  IN  UINTN           KernelSize,
  IN  CONST UINT8     *Ramdisk,
  IN  UINTN           RamdiskSize,
  IN  CONST CHAR8     *Cmdline,
  IN  CONST CHAR16    *DtbPath,
  OUT KBL_LINUX_LAYOUT *Layout
  )
{
  EFI_STATUS              Status;
  KBL_ARM64_KERNEL_HEADER Header;
  KBL_CPU_STATE           Cpu;
  CONST VOID              *Fdt;
  UINTN                   FdtSize;
  VOID                    *DtbData;
  UINT64                  MemBase;
  UINT64                  MemSize;

  DtbData = NULL;

  Status = KblLinuxCheckCpu (&Cpu);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"CPU state read failed (%r)", Status);
    return FALSE;
  }
  if (!Cpu.AtEl1) {
    // QHEE owns EL2 on the A52s; never try to transition.
    UnicodeSPrint (
      App->Message,
      sizeof (App->Message),
      L"refusing handoff: CurrentEL is EL%u, expected EL1",
      Cpu.ExceptionLevel
      );
    Print (L"KBL: refusing handoff at EL%u (QHEE owns EL2)\n", Cpu.ExceptionLevel);
    return FALSE;
  }

  Status = KblLinuxValidateKernel (Kernel, KernelSize, &Header);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"not a bootable arm64 Image (%r)", Status);
    return FALSE;
  }

  Status = KblLinuxGetFirmwareDtb (&Fdt, &FdtSize);
  if (EFI_ERROR (Status)) {
    // Test/override path: an explicit DTB in the store.
    if (DtbPath != NULL) {
      Status = KblStoreReadFile (&App->Store, DtbPath, 4 * 1024 * 1024, &DtbData, &FdtSize);
      if (!EFI_ERROR (Status)) {
        Fdt = DtbData;
      }
    }
    if (EFI_ERROR (Status)) {
      UnicodeSPrint (App->Message, sizeof (App->Message), L"no device tree available (%r)", Status);
      return FALSE;
    }
  }

  if (!EFI_ERROR (KblLinuxGetMemoryRange (Fdt, &MemBase, &MemSize))) {
    Print (L"KBL: dtb memory 0x%lx+0x%lx\n", MemBase, MemSize);
  }

  Status = KblLinuxPrepareLayout (
             Fdt,
             Header.TextOffset,
             MAX ((UINT64)KernelSize, Header.ImageSize),
             RamdiskSize,
             FdtSize,
             Layout
             );
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"memory placement failed (%r)", Status);
    if (DtbData != NULL) {
      FreePool (DtbData);
    }
    return FALSE;
  }

  CopyMem ((VOID *)(UINTN)Layout->KernelEntry, Kernel, KernelSize);
  if (RamdiskSize != 0) {
    CopyMem ((VOID *)(UINTN)Layout->InitrdBase, Ramdisk, RamdiskSize);
  }

  Status = KblLinuxPrepareDtb (
             Fdt,
             FdtSize,
             (VOID *)(UINTN)Layout->DtbBase,
             Layout->DtbPages * EFI_PAGE_SIZE,
             Layout->InitrdBase,
             Layout->InitrdBase + RamdiskSize,
             Cmdline
             );
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"device tree preparation failed (%r)", Status);
    if (DtbData != NULL) {
      FreePool (DtbData);
    }
    return FALSE;
  }

  KblLinuxCleanRanges (Layout, KernelSize, RamdiskSize, Layout->DtbPages * EFI_PAGE_SIZE);

  Print (
    L"KBL: handoff ready: entry 0x%lx dtb 0x%lx initrd 0x%lx+0x%lx\n",
    Layout->KernelEntry,
    Layout->DtbBase,
    Layout->InitrdBase,
    RamdiskSize
    );

  if (DtbData != NULL) {
    FreePool (DtbData);
  }
  return TRUE;
}

STATIC
BOOLEAN
KblPrepareHandoff (
  IN  KBL_APP         *App,
  IN  KBL_SLOT        *Slot,
  OUT KBL_LINUX_LAYOUT *Layout
  )
{
  EFI_STATUS      Status;
  CHAR16          Path[KBL_SLOT_NAME_MAX + 32];
  VOID            *Data;
  UINTN           Size;
  KBL_BOOT_IMAGE  Boot;
  BOOLEAN         Ready;

  UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\boot.img", Slot->Name);
  Status = KblStoreReadFile (&App->Store, Path, 128 * 1024 * 1024, &Data, &Size);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"boot.img read failed (%r)", Status);
    return FALSE;
  }

  Status = KblBootImageParse (Data, Size, &Boot);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"boot.img parse failed (%r)", Status);
    FreePool (Data);
    return FALSE;
  }

  UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\dtb.img", Slot->Name);
  Ready = KblPreparePayload (
            App,
            Boot.Kernel,
            Boot.KernelSize,
            Boot.Ramdisk,
            Boot.RamdiskSize,
            Boot.Cmdline,
            Path,
            Layout
            );
  FreePool (Data);
  return Ready;
}

STATIC
BOOLEAN
KblPrepareRecovery (
  IN  KBL_APP         *App,
  OUT KBL_LINUX_LAYOUT *Layout
  )
{
  EFI_STATUS              Status;
  KBL_RECOVERY_RESOURCES  Resources;
  CHAR8                   Cmdline[512];
  CHAR8                   Override[512];
  UINTN                   OverrideSize;
  BOOLEAN                 Ready;

  Status = KblResourcesLoad (&App->Store, &Resources);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"recovery resources not found (%r)", Status);
    Print (L"KBL: recovery resources not found: %r\n", Status);
    return FALSE;
  }

  AsciiStrCpyS (Cmdline, sizeof (Cmdline), "androidboot.hardware=qcom");
  OverrideSize = sizeof (Override);
  if (!EFI_ERROR (KblResourcesReadCmdline (&App->Store, Override, &OverrideSize))) {
    AsciiStrCpyS (Cmdline, sizeof (Cmdline), Override);
  }

  Ready = KblPreparePayload (
            App,
            Resources.Kernel,
            Resources.KernelSize,
            Resources.Ramdisk,
            Resources.RamdiskSize,
            Cmdline,
            L"KBL\\dtb.img",
            Layout
            );
  KblResourcesFree (&Resources);
  return Ready;
}

STATIC
VOID
KblArmHandoff (
  IN KBL_APP          *App,
  IN KBL_LINUX_LAYOUT *Layout
  )
{
  EFI_STATUS                Status;
  UINTN                     MapSize;
  UINTN                     MapKey;
  UINTN                     DescriptorSize;
  UINT32                    DescriptorVersion;
  EFI_MEMORY_DESCRIPTOR     *Map;
  UINTN                     Attempt;

  MapKey            = 0;
  DescriptorSize    = 0;
  DescriptorVersion = 0;
  Map               = NULL;
  Status            = EFI_LOAD_ERROR;

  Print (
    L"KBL: ExitBootServices -> jump 0x%lx dtb 0x%lx\n",
    Layout->KernelEntry,
    Layout->DtbBase
    );

  // The memory map key changes whenever anything allocates. Retry with a
  // fresh map instead of printing between GetMemoryMap and ExitBootServices.
  for (Attempt = 0; Attempt < 4; Attempt++) {
    MapSize = 0;
    Status  = gBS->GetMemoryMap (&MapSize, Map, &MapKey, &DescriptorSize, &DescriptorVersion);
    if (Status == EFI_BUFFER_TOO_SMALL) {
      if (Map != NULL) {
        FreePool (Map);
      }
      // Slack for allocations made while getting the map.
      MapSize += 4 * DescriptorSize;
      Map      = AllocatePool (MapSize);
      if (Map == NULL) {
        Status = EFI_OUT_OF_RESOURCES;
        break;
      }
      Status = gBS->GetMemoryMap (&MapSize, Map, &MapKey, &DescriptorSize, &DescriptorVersion);
    }
    if (EFI_ERROR (Status)) {
      break;
    }

    Status = gBS->ExitBootServices (App->ImageHandle, MapKey);
    if (!EFI_ERROR (Status)) {
      break;
    }
  }

  if (EFI_ERROR (Status)) {
    Print (L"KBL: ExitBootServices failed: %r\n", Status);
    UnicodeSPrint (App->Message, sizeof (App->Message), L"ExitBootServices failed (%r)", Status);
    return;
  }

  // Point of no return: no boot services, no console, no UEFI runtime.
  KblLinuxJump (Layout->KernelEntry, Layout->DtbBase);
  CpuDeadLoop ();
}

STATIC
EFI_STATUS
KblLoadFsDriver (
  IN EFI_HANDLE    ImageHandle,
  IN CONST CHAR16  *DriverName
  )
{
  EFI_STATUS                        Status;
  EFI_HANDLE                        *Handles;
  UINTN                             HandleCount;
  UINTN                             Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL   *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *File;
  VOID                             *Buffer;
  UINTN                             Size;
  UINTN                             ReadSize;
  EFI_FILE_INFO                    *Info;
  UINTN                             InfoSize;
  EFI_HANDLE                        DriverHandle;

  // Test-only fallback: on the phone Ext4Dxe is part of the KBL firmware.
  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiSimpleFileSystemProtocolGuid,
                  NULL,
                  &HandleCount,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  for (Index = 0; Index < HandleCount; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs))) {
      continue;
    }
    if (EFI_ERROR (Fs->OpenVolume (Fs, &Root))) {
      continue;
    }
    if (EFI_ERROR (Root->Open (Root, &File, (CHAR16 *)DriverName, EFI_FILE_MODE_READ, 0))) {
      Root->Close (Root);
      continue;
    }

    InfoSize = SIZE_OF_EFI_FILE_INFO + 256 * sizeof (CHAR16);
    Info = AllocatePool (InfoSize);
    if (Info == NULL || EFI_ERROR (File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info))) {
      if (Info != NULL) {
        FreePool (Info);
      }
      File->Close (File);
      Root->Close (Root);
      continue;
    }

    Size = (UINTN)Info->FileSize;
    FreePool (Info);
    Buffer = AllocatePool (Size);
    if (Buffer == NULL) {
      File->Close (File);
      Root->Close (Root);
      continue;
    }
    ReadSize = Size;
    Status = File->Read (File, &ReadSize, Buffer);
    File->Close (File);
    Root->Close (Root);
    if (EFI_ERROR (Status)) {
      FreePool (Buffer);
      continue;
    }

    DriverHandle = NULL;
    Status = gBS->LoadImage (TRUE, ImageHandle, NULL, Buffer, ReadSize, &DriverHandle);
    if (!EFI_ERROR (Status)) {
      Status = gBS->StartImage (DriverHandle, NULL, NULL);
      Print (L"KBL: %s loaded (%r)\n", DriverName, Status);
      if (!EFI_ERROR (Status)) {
        // A driver loaded after the block devices were connected is not
        // dispatched automatically: connect it to every block device.
        EFI_HANDLE  *BlockHandles;
        UINTN       BlockCount;
        UINTN       BlockIndex;

        if (!EFI_ERROR (
              gBS->LocateHandleBuffer (
                    ByProtocol,
                    &gEfiBlockIoProtocolGuid,
                    NULL,
                    &BlockCount,
                    &BlockHandles
                    )
              ))
        {
          for (BlockIndex = 0; BlockIndex < BlockCount; BlockIndex++) {
            gBS->ConnectController (BlockHandles[BlockIndex], NULL, NULL, TRUE);
          }
          FreePool (BlockHandles);
        }
      }
    }
    FreePool (Handles);
    return Status;
  }

  FreePool (Handles);
  return EFI_NOT_FOUND;
}

EFI_STATUS
EFIAPI
KblAppEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;
  KBL_APP     *App;
  KBL_KEY     Key;

  (VOID)SystemTable;

  Print (L"\nKBL-UEFI boot manager starting\n");

  App = AllocateZeroPool (sizeof (*App));
  if (App == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  App->ImageHandle = ImageHandle;

  Status = KblUiInit (&App->Ui);
  if (EFI_ERROR (Status)) {
    Print (L"KBL: no GOP (%r), graphical menu unavailable\n", Status);
    FreePool (App);
    return EFI_SUCCESS;
  }

  App->StoreFound = !EFI_ERROR (KblStoreFind (&App->Store));
  if (!App->StoreFound) {
    // The store may live on an ext4 or f2fs partition (the real userdata
    // layout). In QEMU the drivers are loaded from the ESP; on the phone they
    // are part of the KBL firmware volume.
    if (!EFI_ERROR (KblLoadFsDriver (ImageHandle, L"\\EFI\\BOOT\\Ext4Dxe.efi"))) {
      App->StoreFound = !EFI_ERROR (KblStoreFind (&App->Store));
    }
  }
  if (!App->StoreFound) {
    if (!EFI_ERROR (KblLoadFsDriver (ImageHandle, L"\\EFI\\BOOT\\F2fsDxe.efi"))) {
      App->StoreFound = !EFI_ERROR (KblStoreFind (&App->Store));
    }
  }
  if (!App->StoreFound) {
    ZeroMem (&App->Store, sizeof (App->Store));
    Print (L"KBL: no KBL Store found\n");
  } else {
    VOID    *DefaultData;
    UINTN   DefaultSize;
    CHAR16  DefaultName[KBL_SLOT_NAME_MAX];
    UINTN   Index;
    UINTN   Char;

    if (!EFI_ERROR (KblStoreReadFile (&App->Store, L"KBL\\default", 64, &DefaultData, &DefaultSize))) {
      for (Char = 0; Char < DefaultSize && Char < KBL_SLOT_NAME_MAX - 1 && ((CHAR8 *)DefaultData)[Char] != '\n'; Char++) {
        DefaultName[Char] = (CHAR16)((CHAR8 *)DefaultData)[Char];
      }
      DefaultName[Char] = L'\0';
      for (Index = 0; Index < App->Store.SlotCount; Index++) {
        if (StrCmp (App->Store.Slots[Index].Name, DefaultName) == 0) {
          App->Selected = Index;
          Print (L"KBL: default slot %s\n", DefaultName);
          break;
        }
      }
      FreePool (DefaultData);
    }
  }

  if (App->StoreFound) {
    KblLogSlotImages (App);
  }

  // Always offer the bundled recovery, even without a store.
  if (App->Store.SlotCount < KBL_STORE_MAX_SLOTS) {
    KBL_SLOT  *RecoverySlot;

    RecoverySlot = &App->Store.Slots[App->Store.SlotCount++];
    ZeroMem (RecoverySlot, sizeof (*RecoverySlot));
    StrCpyS (RecoverySlot->Name, KBL_SLOT_NAME_MAX, L"KBL Recovery");
    RecoverySlot->HasOs     = TRUE;
    RecoverySlot->HasData   = TRUE;
    RecoverySlot->IsRecovery = TRUE;
  }

  App->Screen        = KBL_SCREEN_MENU;
  App->Top           = 0;
  App->ConfirmChoice = 1;

  KblInputFlush ();
  Print (L"KBL_MENU_READY\n");

  for (;;) {
    KblDraw (App);
    Key = KblInputReadKey ();

    switch (App->Screen) {
      case KBL_SCREEN_MENU:
        if (App->Store.SlotCount == 0) {
          if (Key == KBL_KEY_BACK || Key == KBL_KEY_QUIT) {
            goto Done;
          }
          break;
        }
        if (Key == KBL_KEY_UP) {
          App->Selected = (App->Selected + App->Store.SlotCount - 1) % App->Store.SlotCount;
        } else if (Key == KBL_KEY_DOWN) {
          App->Selected = (App->Selected + 1) % App->Store.SlotCount;
        } else if (Key == KBL_KEY_SELECT) {
          KblLoadSlotInfo (App);
          Print (L"KBL: confirm %s\n", App->Store.Slots[App->Selected].Name);
          App->ConfirmChoice = 1;
          App->Screen        = KBL_SCREEN_CONFIRM;
        } else if (Key == KBL_KEY_BACK || Key == KBL_KEY_QUIT) {
          goto Done;
        }
        break;

      case KBL_SCREEN_CONFIRM:
        if (Key == KBL_KEY_UP || Key == KBL_KEY_DOWN || Key == KBL_KEY_LEFT || Key == KBL_KEY_RIGHT) {
          App->ConfirmChoice ^= 1;
        } else if (Key == KBL_KEY_SELECT) {
          if (App->ConfirmChoice == 0) {
            KBL_LINUX_LAYOUT  Layout;

            if (App->ConfirmRecovery) {
              Print (L"KBL: recovery requested\n");
              if (KblPrepareRecovery (App, &Layout)) {
                KblArmHandoff (App, &Layout);
              } else {
                Print (L"KBL: recovery handoff not armed: %s\n", App->Message);
              }
              App->Screen = KBL_SCREEN_MESSAGE;
              break;
            }

            if (!App->Store.Slots[App->Selected].HasData) {
              Print (L"KBL: refused %s: no data image\n", App->Store.Slots[App->Selected].Name);
              UnicodeSPrint (
                App->Message,
                sizeof (App->Message),
                L"Refusing to boot: no /data image for this slot"
                );
              App->Screen = KBL_SCREEN_MESSAGE;
              break;
            }

            Print (
              L"KBL: boot requested %s (handoff)\n",
              App->Store.Slots[App->Selected].Name
              );
            if (KblPrepareHandoff (App, &App->Store.Slots[App->Selected], &Layout)) {
              KblArmHandoff (App, &Layout);
            } else {
              Print (L"KBL: handoff not armed: %s\n", App->Message);
            }
            App->Screen = KBL_SCREEN_MESSAGE;
          } else {
            Print (L"KBL: cancel\n");
            App->Screen = KBL_SCREEN_MENU;
          }
        } else if (Key == KBL_KEY_BACK) {
          Print (L"KBL: cancel\n");
          App->Screen = KBL_SCREEN_MENU;
        }
        break;

      case KBL_SCREEN_MESSAGE:
        if (Key == KBL_KEY_SELECT || Key == KBL_KEY_BACK) {
          App->Screen = KBL_SCREEN_MENU;
        }
        break;

      default:
        break;
    }
  }

Done:
  KblUiShutdown (&App->Ui);
  FreePool (App);
  Print (L"KBL-UEFI: menu exited\n");
  return EFI_SUCCESS;
}
