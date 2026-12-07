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

#define KBL_BG          KBL_COLOR_RGB (0x0B, 0x0D, 0x12)
#define KBL_PANEL       KBL_COLOR_RGB (0x15, 0x1A, 0x23)
#define KBL_BORDER      KBL_COLOR_RGB (0x26, 0x2E, 0x3D)
#define KBL_TEXT        KBL_COLOR_RGB (0xE7, 0xEA, 0xF0)
#define KBL_MUTED       KBL_COLOR_RGB (0x8A, 0x93, 0xA6)
#define KBL_ACCENT      KBL_COLOR_RGB (0x3B, 0x82, 0xF6)
#define KBL_ACCENT_DARK KBL_COLOR_RGB (0x0B, 0x0D, 0x12)
#define KBL_GOOD        KBL_COLOR_RGB (0x34, 0xD3, 0x99)
#define KBL_WARN        KBL_COLOR_RGB (0xF5, 0x9E, 0x0B)

typedef enum {
  KBL_SCREEN_MENU = 0,
  KBL_SCREEN_CONFIRM,
  KBL_SCREEN_MESSAGE
} KBL_SCREEN;

typedef struct {
  KBL_UI                 Ui;
  KBL_STORE              Store;
  KBL_SCREEN             Screen;
  UINTN                  Selected;
  UINTN                  Top;
  UINTN                  ConfirmChoice;   // 0 = Boot, 1 = Cancel
  CHAR16                 Message[160];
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
KblRenderMenu (
  IN KBL_APP  *App
  )
{
  KBL_UI    *Ui;
  UINTN     Scale;
  UINTN     Margin;
  UINTN     Top;
  UINTN     ItemHeight;
  UINTN     Gap;
  UINTN     FooterHeight;
  UINTN     ListWidth;
  UINTN     ListX;
  UINTN     Visible;
  UINTN     Count;
  UINTN     Index;
  UINTN     Y;
  UINTN     TextWidth;
  CHAR16    Text[64];
  CHAR16    Status[32];
  KBL_SLOT  *Slot;

  Ui           = &App->Ui;
  Scale        = Ui->Scale;
  Margin       = 8 * Scale;
  Top          = 46 * Scale;
  ItemHeight   = 11 * Scale;
  Gap          = 2 * Scale;
  FooterHeight = 16 * Scale;
  ListWidth    = MIN (Ui->Width - 2 * Margin, 240 * Scale);
  ListX        = (Ui->Width - ListWidth) / 2;
  Count        = App->Store.SlotCount;
  Visible      = (Ui->Height - Top - FooterHeight - Margin) / (ItemHeight + Gap);

  KblUiClear (Ui, KBL_BG);

  // Header
  KblUiFillRect (Ui, Margin, Margin, 4 * Scale, 10 * Scale, KBL_ACCENT);
  KblUiDrawText (Ui, Margin + 8 * Scale, Margin - Scale, 2 * Scale, L"KBL-UEFI", KBL_TEXT);
  KblUiDrawText (
    Ui,
    Margin + 8 * Scale,
    Margin + 18 * Scale,
    Scale,
    L"KernelBootloader-UEFI  /  a52sxq  /  EL1",
    KBL_MUTED
    );
  KblUiFillRect (Ui, Margin, Margin + 30 * Scale, Ui->Width - 2 * Margin, Scale, KBL_BORDER);

  if (Count == 0) {
    KblUiDrawText (
      Ui,
      (Ui->Width - KblUiTextWidth (L"No slots in the KBL Store", Scale)) / 2,
      Ui->Height / 2,
      Scale,
      L"No slots in the KBL Store",
      KBL_WARN
      );
  } else if (Visible != 0) {
    if (App->Selected < App->Top) {
      App->Top = App->Selected;
    }
    if (App->Selected >= App->Top + Visible) {
      App->Top = App->Selected - Visible + 1;
    }

    for (Index = App->Top; Index < MIN (Count, App->Top + Visible); Index++) {
      BOOLEAN  IsSelected;

      Slot       = &App->Store.Slots[Index];
      IsSelected = (Index == App->Selected);
      Y          = Top + (Index - App->Top) * (ItemHeight + Gap);

      KblUiFillRect (Ui, ListX, Y, ListWidth, ItemHeight, IsSelected ? KBL_ACCENT : KBL_PANEL);
      if (!IsSelected) {
        KblUiFillRect (Ui, ListX, Y + ItemHeight - Scale, ListWidth, Scale, KBL_BORDER);
      }

      UnicodeSPrint (Text, sizeof (Text), L"%u", Index + 1);
      KblUiDrawText (
        Ui,
        ListX + 5 * Scale,
        Y + 2 * Scale,
        Scale,
        Text,
        IsSelected ? KBL_ACCENT_DARK : KBL_MUTED
        );

      KblUiDrawText (
        Ui,
        ListX + 14 * Scale,
        Y + 2 * Scale,
        Scale,
        Slot->Name,
        IsSelected ? KBL_ACCENT_DARK : KBL_TEXT
        );

      if (Slot->HasOs && Slot->HasData) {
        UnicodeSPrint (Status, sizeof (Status), L"OS + DATA");
      } else if (Slot->HasOs) {
        UnicodeSPrint (Status, sizeof (Status), L"OS");
      } else if (Slot->HasData) {
        UnicodeSPrint (Status, sizeof (Status), L"DATA");
      } else {
        UnicodeSPrint (Status, sizeof (Status), L"EMPTY");
      }
      TextWidth = KblUiTextWidth (Status, Scale);
      KblUiDrawText (
        Ui,
        ListX + ListWidth - TextWidth - 5 * Scale,
        Y + 2 * Scale,
        Scale,
        Status,
        IsSelected ? KBL_ACCENT_DARK : KBL_MUTED
        );
    }

    if (App->Top > 0) {
      KblUiDrawText (Ui, Ui->Width / 2 - 4 * Scale, Top - 10 * Scale, Scale, L"^", KBL_MUTED);
    }
    if (App->Top + Visible < Count) {
      KblUiDrawText (
        Ui,
        Ui->Width / 2 - 4 * Scale,
        Top + Visible * (ItemHeight + Gap),
        Scale,
        L"v",
        KBL_MUTED
        );
    }
  }

  // Footer
  KblUiDrawText (
    Ui,
    (Ui->Width - KblUiTextWidth (L"VOL UP/DN  MOVE     POWER  SELECT", Scale)) / 2,
    Ui->Height - Margin - 8 * Scale,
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
  CHAR16    Line[160];
  CHAR16    SizeKernel[32];
  CHAR16    SizeRamdisk[32];
  KBL_SLOT  *Slot;

  Ui      = &App->Ui;
  Scale   = Ui->Scale;
  Margin  = 8 * Scale;
  Slot    = &App->Store.Slots[App->Selected];

  KblRenderMenu (App);

  BoxWidth  = MIN (Ui->Width - 4 * Margin, 220 * Scale);
  BoxHeight = 66 * Scale;
  BoxX      = (Ui->Width - BoxWidth) / 2;
  BoxY      = (Ui->Height - BoxHeight) / 2;

  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, BoxHeight, KBL_PANEL);
  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, Scale, KBL_ACCENT);
  KblUiFillRect (Ui, BoxX, BoxY + BoxHeight - Scale, BoxWidth, Scale, KBL_BORDER);

  KblUiDrawText (Ui, BoxX + 6 * Scale, BoxY + 6 * Scale, Scale, L"BOOT SYSTEM", KBL_MUTED);
  KblUiDrawText (Ui, BoxX + 6 * Scale, BoxY + 16 * Scale, 2 * Scale, Slot->Name, KBL_TEXT);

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
    KblUiDrawText (Ui, BoxX + 6 * Scale, BoxY + 34 * Scale, Scale, Line, KBL_MUTED);
  } else {
    KblUiDrawText (
      Ui,
      BoxX + 6 * Scale,
      BoxY + 34 * Scale,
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
    KblUiDrawText (Ui, BoxX + 6 * Scale, BoxY + 42 * Scale, Scale, Line, KBL_MUTED);
  } else {
    KblUiDrawText (
      Ui,
      BoxX + 6 * Scale,
      BoxY + 42 * Scale,
      Scale,
      L"vendor_boot.img missing",
      KBL_MUTED
      );
  }

  ButtonWidth = (BoxWidth - 18 * Scale) / 2;
  ButtonY     = BoxY + BoxHeight - 14 * Scale;
  KblDrawButton (Ui, BoxX + 6 * Scale, ButtonY, ButtonWidth, 9 * Scale, L"BOOT", App->ConfirmChoice == 0);
  KblDrawButton (
    Ui,
    BoxX + 12 * Scale + ButtonWidth,
    ButtonY,
    ButtonWidth,
    9 * Scale,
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
  Margin  = 8 * Scale;

  KblRenderMenu (App);

  BoxWidth  = MIN (Ui->Width - 4 * Margin, 220 * Scale);
  BoxHeight = 30 * Scale;
  BoxX      = (Ui->Width - BoxWidth) / 2;
  BoxY      = (Ui->Height - BoxHeight) / 2;

  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, BoxHeight, KBL_PANEL);
  KblUiFillRect (Ui, BoxX, BoxY, BoxWidth, Scale, KBL_ACCENT);
  KblUiDrawText (
    Ui,
    BoxX + (BoxWidth - KblUiTextWidth (App->Message, Scale)) / 2,
    BoxY + 8 * Scale,
    Scale,
    App->Message,
    KBL_TEXT
    );
  KblUiDrawText (
    Ui,
    BoxX + (BoxWidth - KblUiTextWidth (L"POWER to continue", Scale)) / 2,
    BoxY + 19 * Scale,
    Scale,
    L"POWER to continue",
    KBL_MUTED
    );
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

  for (Index = 0; Index < App->Store.SlotCount; Index++) {
    Slot = &App->Store.Slots[Index];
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
VOID
KblPrepareHandoff (
  IN KBL_APP  *App,
  IN KBL_SLOT *Slot
  )
{
  EFI_STATUS              Status;
  CHAR16                  Path[KBL_SLOT_NAME_MAX + 32];
  VOID                    *Data;
  UINTN                   Size;
  KBL_BOOT_IMAGE          Boot;
  KBL_ARM64_KERNEL_HEADER Header;
  KBL_CPU_STATE           Cpu;

  UnicodeSPrint (Path, sizeof (Path), L"OS\\%s\\boot.img", Slot->Name);
  Status = KblStoreReadFile (&App->Store, Path, 128 * 1024 * 1024, &Data, &Size);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"boot.img read failed (%r)", Status);
    return;
  }

  Status = KblBootImageParse (Data, Size, &Boot);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"boot.img parse failed (%r)", Status);
    FreePool (Data);
    return;
  }

  Status = KblLinuxCheckCpu (&Cpu);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"CPU state read failed (%r)", Status);
    FreePool (Data);
    return;
  }

  Status = KblLinuxValidateKernel (Boot.Kernel, Boot.KernelSize, &Header);
  if (EFI_ERROR (Status)) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"not a bootable arm64 Image (%r)", Status);
    Print (L"KBL: handoff prep %s: kernel invalid (%r)\n", Slot->Name, Status);
    FreePool (Data);
    return;
  }

  Print (
    L"KBL: handoff prep %s: EL%u, text_offset 0x%lx, image_size 0x%lx\n",
    Slot->Name,
    Cpu.ExceptionLevel,
    Header.TextOffset,
    Header.ImageSize
    );

  if (Cpu.AtEl1) {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"arm64 kernel OK at EL1 - jump not armed");
  } else {
    UnicodeSPrint (App->Message, sizeof (App->Message), L"kernel OK, but not at EL1 - jump not armed");
  }

  FreePool (Data);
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

  (VOID)ImageHandle;
  (VOID)SystemTable;

  Print (L"\nKBL-UEFI boot manager starting\n");

  App = AllocateZeroPool (sizeof (*App));
  if (App == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }

  Status = KblUiInit (&App->Ui);
  if (EFI_ERROR (Status)) {
    Print (L"KBL: no GOP (%r), graphical menu unavailable\n", Status);
    FreePool (App);
    return EFI_SUCCESS;
  }

  if (EFI_ERROR (KblStoreFind (&App->Store))) {
    ZeroMem (&App->Store, sizeof (App->Store));
  }

  KblLogSlotImages (App);

  App->Screen         = KBL_SCREEN_MENU;
  App->Selected       = 0;
  App->Top            = 0;
  App->ConfirmChoice  = 1;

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
          App->ConfirmChoice = 1; // safe default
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
            Print (
              L"KBL: boot requested %s (handoff scaffold)\n",
              App->Store.Slots[App->Selected].Name
              );
            KblPrepareHandoff (App, &App->Store.Slots[App->Selected]);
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
