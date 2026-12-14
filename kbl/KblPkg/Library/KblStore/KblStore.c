/** @file
  KBL Store discovery: find a volume with an OS/ directory and enumerate the
  OS/ and DATA/ slot directories.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Protocol/SimpleFileSystem.h>
#include <Protocol/PartitionInfo.h>
#include <Protocol/BlockIo.h>
#include <Guid/FileInfo.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Library/PrintLib.h>
#include <Library/KblStore.h>

STATIC
KBL_SLOT *
KblSlotFindOrAdd (
  IN OUT KBL_STORE *Store,
  IN CONST CHAR16  *Name
  )
{
  UINTN  Index;
  KBL_SLOT *Slot;

  for (Index = 0; Index < Store->SlotCount; Index++) {
    if (StrCmp (Store->Slots[Index].Name, Name) == 0) {
      return &Store->Slots[Index];
    }
  }

  if (Store->SlotCount >= KBL_STORE_MAX_SLOTS) {
    return NULL;
  }

  Slot = &Store->Slots[Store->SlotCount++];
  ZeroMem (Slot, sizeof (*Slot));
  StrnCpyS (Slot->Name, KBL_SLOT_NAME_MAX, Name, KBL_SLOT_NAME_MAX - 1);
  return Slot;
}

STATIC
EFI_STATUS
KblScanTopLevel (
  IN     EFI_FILE_PROTOCOL *Root,
  IN     CONST CHAR16      *TopLevel,
  IN     BOOLEAN           IsOs,
  IN OUT KBL_STORE         *Store
  )
{
  EFI_STATUS         Status;
  EFI_FILE_PROTOCOL  *Dir;
  EFI_FILE_INFO      *Info;
  UINTN              BufferSize;
  UINTN              ReadSize;
  KBL_SLOT           *Slot;

  Status = Root->Open (Root, &Dir, (CHAR16 *)TopLevel, EFI_FILE_MODE_READ, EFI_FILE_DIRECTORY);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  BufferSize = SIZE_OF_EFI_FILE_INFO + 256 * sizeof (CHAR16);
  Info = AllocatePool (BufferSize);
  if (Info == NULL) {
    Dir->Close (Dir);
    return EFI_OUT_OF_RESOURCES;
  }

  for (;;) {
    ReadSize = BufferSize;
    Status = Dir->Read (Dir, &ReadSize, Info);
    if (EFI_ERROR (Status) || ReadSize == 0) {
      break;
    }
    if (Info->FileName[0] == L'.') {
      continue;
    }
    if ((Info->Attribute & EFI_FILE_DIRECTORY) == 0) {
      continue;
    }

    Slot = KblSlotFindOrAdd (Store, Info->FileName);
    if (Slot != NULL) {
      if (IsOs) {
        Slot->HasOs = TRUE;
      } else {
        // A DATA slot only counts if it has a data image: Android needs /data.
        EFI_FILE_PROTOCOL  *Probe;
        CHAR16             DataPath[KBL_SLOT_NAME_MAX + 32];

        UnicodeSPrint (DataPath, sizeof (DataPath), L"DATA\\%s\\data.img", Info->FileName);
        if (!EFI_ERROR (Root->Open (Root, &Probe, DataPath, EFI_FILE_MODE_READ, 0))) {
          Slot->HasData = TRUE;
          Probe->Close (Probe);
        }
      }
    }
  }

  FreePool (Info);
  Dir->Close (Dir);
  return EFI_SUCCESS;
}

STATIC
VOID
KblGetPartitionName (
  IN  EFI_HANDLE  VolumeHandle,
  OUT CHAR16      *Name,
  IN  UINTN       NameSize
  )
{
  EFI_STATUS                    Status;
  EFI_DEVICE_PATH_PROTOCOL      *DevicePath;
  EFI_HANDLE                    DiskHandle;
  EFI_PARTITION_INFO_PROTOCOL   *PartitionInfo;

  Name[0] = L'\0';
  DiskHandle = VolumeHandle;

  Status = gBS->HandleProtocol (VolumeHandle, &gEfiDevicePathProtocolGuid, (VOID **)&DevicePath);
  if (EFI_ERROR (Status)) {
    return;
  }
  // Walk to the handle that owns the partition node (the BlockIo parent).
  Status = gBS->LocateDevicePath (&gEfiBlockIoProtocolGuid, &DevicePath, &DiskHandle);
  if (EFI_ERROR (Status)) {
    return;
  }

  Status = gBS->HandleProtocol (DiskHandle, &gEfiPartitionInfoProtocolGuid, (VOID **)&PartitionInfo);
  if (EFI_ERROR (Status)) {
    return;
  }
  if (PartitionInfo->Type != PARTITION_TYPE_GPT) {
    return;
  }

  StrnCpyS (Name, NameSize, PartitionInfo->Info.Gpt.PartitionName, KBL_PARTITION_NAME_MAX);
}

EFI_STATUS
KblStoreFind (
  OUT KBL_STORE  *Store
  )
{
  EFI_STATUS                       Status;
  EFI_HANDLE                       *Handles;
  UINTN                            HandleCount;
  UINTN                            Index;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL   *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *ProbeDir;
  KBL_STORE                        Candidate;
  KBL_STORE                        Fallback;
  BOOLEAN                          HaveFallback;
  CHAR16                           PartitionName[KBL_PARTITION_NAME_MAX + 1];

  if (Store == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  ZeroMem (Store, sizeof (*Store));
  ZeroMem (&Fallback, sizeof (Fallback));
  HaveFallback = FALSE;
  Handles = NULL;
  HandleCount = 0;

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
    Status = gBS->HandleProtocol (
                    Handles[Index],
                    &gEfiSimpleFileSystemProtocolGuid,
                    (VOID **)&Fs
                    );
    if (EFI_ERROR (Status)) {
      continue;
    }

    Status = Fs->OpenVolume (Fs, &Root);
    if (EFI_ERROR (Status)) {
      continue;
    }
    ProbeDir = NULL;

    ZeroMem (&Candidate, sizeof (Candidate));
    KblGetPartitionName (Handles[Index], PartitionName, sizeof (PartitionName));
    Print (
      L"KBL: volume %u '%s' OS %r\n",
      Index,
      PartitionName,
      Root->Open (Root, &ProbeDir, L"OS", EFI_FILE_MODE_READ, EFI_FILE_DIRECTORY)
      );
    if (ProbeDir != NULL) {
      ProbeDir->Close (ProbeDir);
      ProbeDir = NULL;
    }
    if (!EFI_ERROR (KblScanTopLevel (Root, L"OS", TRUE, &Candidate))) {
      KblScanTopLevel (Root, L"DATA", FALSE, &Candidate);
      Candidate.VolumeHandle = Handles[Index];
      KblGetPartitionName (Handles[Index], PartitionName, sizeof (PartitionName));
      StrnCpyS (Candidate.PartitionName, KBL_PARTITION_NAME_MAX, PartitionName, KBL_PARTITION_NAME_MAX - 1);

      if (StrCmp (PartitionName, L"userdata") == 0) {
        // The real KBL Store on the userdata partition.
        *Store = Candidate;
        Root->Close (Root);
        FreePool (Handles);
        return EFI_SUCCESS;
      }
      if (!HaveFallback) {
        Fallback     = Candidate;
        HaveFallback = TRUE;
      }
    }

    Root->Close (Root);
  }

  FreePool (Handles);

  if (HaveFallback) {
    *Store = Fallback;
    return EFI_SUCCESS;
  }
  return EFI_NOT_FOUND;
}

EFI_STATUS
KblStoreReadFile (
  IN  KBL_STORE     *Store,
  IN  CONST CHAR16  *Path,
  IN  UINTN         MaxSize,
  OUT VOID          **Buffer,
  OUT UINTN         *Size
  )
{
  EFI_STATUS                       Status;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL   *Fs;
  EFI_FILE_PROTOCOL                *Root;
  EFI_FILE_PROTOCOL                *File;
  EFI_FILE_INFO                    *Info;
  UINTN                            InfoSize;
  UINTN                            FileSize;
  UINTN                            Total;
  UINTN                            ReadSize;
  VOID                             *Data;

  if (Store == NULL || Path == NULL || Buffer == NULL || Size == NULL || MaxSize == 0) {
    return EFI_INVALID_PARAMETER;
  }

  *Buffer = NULL;
  *Size   = 0;

  Status = gBS->HandleProtocol (
                  Store->VolumeHandle,
                  &gEfiSimpleFileSystemProtocolGuid,
                  (VOID **)&Fs
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Fs->OpenVolume (Fs, &Root);
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = Root->Open (Root, &File, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
  if (EFI_ERROR (Status)) {
    Root->Close (Root);
    return Status;
  }

  InfoSize = SIZE_OF_EFI_FILE_INFO + 256 * sizeof (CHAR16);
  Info = AllocatePool (InfoSize);
  if (Info == NULL) {
    File->Close (File);
    Root->Close (Root);
    return EFI_OUT_OF_RESOURCES;
  }

  Status = File->GetInfo (File, &gEfiFileInfoGuid, &InfoSize, Info);
  if (EFI_ERROR (Status)) {
    FreePool (Info);
    File->Close (File);
    Root->Close (Root);
    return Status;
  }

  FileSize = (UINTN)Info->FileSize;
  FreePool (Info);

  if (FileSize > MaxSize) {
    FileSize = MaxSize;
  }

  Data = AllocatePool (FileSize);
  if (Data == NULL) {
    File->Close (File);
    Root->Close (Root);
    return EFI_OUT_OF_RESOURCES;
  }

  Total = 0;
  while (Total < FileSize) {
    ReadSize = FileSize - Total;
    Status = File->Read (File, &ReadSize, (UINT8 *)Data + Total);
    if (EFI_ERROR (Status) || ReadSize == 0) {
      break;
    }
    Total += ReadSize;
  }

  File->Close (File);
  Root->Close (Root);

  if (EFI_ERROR (Status)) {
    FreePool (Data);
    return Status;
  }

  *Buffer = Data;
  *Size   = Total;
  return EFI_SUCCESS;
}
