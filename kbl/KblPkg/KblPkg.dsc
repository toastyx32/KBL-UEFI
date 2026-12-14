## @file
# KBL UEFI package build description (scaffold).
#
# Builds the KBL UEFI application for AARCH64 (real target) and X64 (fast QEMU/KVM
# logic tests). Requires EDK2 to be present as a submodule at ../../edk2.
#
# SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Defines]
  PLATFORM_NAME           = KblPkg
  PLATFORM_GUID           = 2f7d4a10-9c3b-4e6a-b8d1-4a0f7c2e9b55
  PLATFORM_VERSION        = 0.1
  DSC_SPECIFICATION       = 0x00010005
  OUTPUT_DIRECTORY        = Build/Kbl
  SUPPORTED_ARCHITECTURES = AARCH64|X64
  BUILD_TARGETS           = DEBUG|RELEASE
  SKUID_IDENTIFIER        = DEFAULT

[LibraryClasses]
  !include MdePkg/MdeLibs.dsc.inc
  FdtLib|MdePkg/Library/BaseFdtLib/BaseFdtLib.inf
  ExtractGuidedSectionLib|MdePkg/Library/BaseExtractGuidedSectionLib/BaseExtractGuidedSectionLib.inf
  UefiDriverEntryPoint|MdePkg/Library/UefiDriverEntryPoint/UefiDriverEntryPoint.inf
  OrderedCollectionLib|MdePkg/Library/BaseOrderedCollectionRedBlackTreeLib/BaseOrderedCollectionRedBlackTreeLib.inf
  BaseUcs2Utf8Lib|RedfishPkg/Library/BaseUcs2Utf8Lib/BaseUcs2Utf8Lib.inf
  BaseLib|MdePkg/Library/BaseLib/BaseLib.inf
  BaseMemoryLib|MdePkg/Library/BaseMemoryLib/BaseMemoryLib.inf
  DebugLib|MdePkg/Library/BaseDebugLibNull/BaseDebugLibNull.inf
  MemoryAllocationLib|MdePkg/Library/UefiMemoryAllocationLib/UefiMemoryAllocationLib.inf
  PcdLib|MdePkg/Library/BasePcdLibNull/BasePcdLibNull.inf
  DevicePathLib|MdePkg/Library/UefiDevicePathLib/UefiDevicePathLib.inf
  PrintLib|MdePkg/Library/BasePrintLib/BasePrintLib.inf
  UefiApplicationEntryPoint|MdePkg/Library/UefiApplicationEntryPoint/UefiApplicationEntryPoint.inf
  UefiBootServicesTableLib|MdePkg/Library/UefiBootServicesTableLib/UefiBootServicesTableLib.inf
  UefiRuntimeServicesTableLib|MdePkg/Library/UefiRuntimeServicesTableLib/UefiRuntimeServicesTableLib.inf
  UefiLib|MdePkg/Library/UefiLib/UefiLib.inf
  KblCore|KblPkg/Library/KblCore/KblCore.inf
  KblStore|KblPkg/Library/KblStore/KblStore.inf
  KblBootImage|KblPkg/Library/KblBootImage/KblBootImage.inf
  KblUi|KblPkg/Library/KblUi/KblUi.inf
  KblInput|KblPkg/Library/KblInput/KblInput.inf
  KblLinuxLoader|KblPkg/Library/KblLinuxLoader/KblLinuxLoader.inf
  KblResources|KblPkg/Library/KblResources/KblResources.inf

[Components]
  KblPkg/Application/KblApp/KblApp.inf
  KblPkg/Application/KblPaintDxe/KblPaintDxe.inf
  KblPkg/Library/KblCore/KblCore.inf
  KblPkg/Library/KblStore/KblStore.inf
  KblPkg/Library/KblBootImage/KblBootImage.inf
  KblPkg/Library/KblUi/KblUi.inf
  KblPkg/Library/KblInput/KblInput.inf
  KblPkg/Library/KblLinuxLoader/KblLinuxLoader.inf
  KblPkg/Library/KblResources/KblResources.inf
  Ext4Pkg/Ext4Dxe/Ext4Dxe.inf
