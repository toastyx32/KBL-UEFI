## @file
#
#  Samsung Galaxy A52s 5G (a52sxq) - SM7325
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#
##

[Defines]
  VENDOR_NAME                    = Samsung
  PLATFORM_NAME                  = a52sxq
  PLATFORM_GUID                  = 7c3a5e10-2b6d-4f8a-9c41-0d5e8b2a6f37
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010019
  OUTPUT_DIRECTORY               = Build/$(PLATFORM_NAME)
  SUPPORTED_ARCHITECTURES       = AARCH64
  BUILD_TARGETS                  = DEBUG|RELEASE
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = Platform/Samsung/sm7325/a52sxq.fdf
  DEVICE_DXE_FV_COMPONENTS       = Platform/Samsung/sm7325/a52sxq.fdf.inc

!include Platform/Qualcomm/sm7325/sm7325.dsc

[BuildOptions.common]
  GCC:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT -DENABLE_LINUX_SIMPLE_MASS_STORAGE
  CLANG38:*_*_AARCH64_CC_FLAGS = -DENABLE_SIMPLE_INIT -DENABLE_LINUX_SIMPLE_MASS_STORAGE

[PcdsFixedAtBuild.common]
  # The SM7325 platform defaults to 8 GiB; use 6 GiB so a 6 GiB phone never
  # touches non-existent memory (an 8 GiB phone just loses 2 GiB for UEFI).
  gArmTokenSpaceGuid.PcdSystemMemorySize|0x180000000

  gQcomTokenSpaceGuid.PcdMipiFrameBufferWidth|1080
  gQcomTokenSpaceGuid.PcdMipiFrameBufferHeight|2400

  # Simple Init
  gSimpleInitTokenSpaceGuid.PcdGuiDefaultDPI|420

  gRenegadePkgTokenSpaceGuid.PcdDeviceVendor|"Samsung"
  gRenegadePkgTokenSpaceGuid.PcdDeviceProduct|"Galaxy A52s 5G"
  gRenegadePkgTokenSpaceGuid.PcdDeviceCodeName|"a52sxq"
