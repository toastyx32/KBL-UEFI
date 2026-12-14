# edk2-msm port: Samsung Galaxy A52s 5G (a52sxq)

Files to copy into an [edk2-msm](https://github.com/edk2-porting/edk2-msm) checkout:

```
configs/devices/a52sxq.conf
Platform/Samsung/sm7325/a52sxq.dsc
Platform/Samsung/sm7325/a52sxq.fdf       # KblApp instead of SimpleInit/Shell
Platform/Samsung/sm7325/a52sxq.fdf.inc
```

Additional files copied from the device/build (not in the repo):

```
Platform/Samsung/sm7325/KblApp.efi                    # from the KBL-UEFI build
Platform/Samsung/sm7325/FdtBlob_compat/a52sxq.dtb     # stock vendor_boot DTB
```

The port reuses the existing **SM7325** platform support (the same SoC family as
the Xiaomi `mona`/`lisa` ports) and only adds the Samsung device identity,
1080x2400 display geometry and the boot image header version (v3).

## Build (host)

```bash
cd .build/edk2-msm
git submodule update --init --depth 1
# optional: the EDK2 submodules the build actually needs
(cd Common/edk2 && git submodule update --init --depth 1 \
  BaseTools/Source/C/BrotliCompress/brotli \
  MdeModulePkg/Library/BrotliCustomDecompressLib/brotli \
  RedfishPkg/Library/JsonLib/jansson)

export CLANG38_BIN=/usr/bin/
export CROSS_COMPILE=$HOME/.local/bin/aarch64-linux-gnu-
# wrappers for objcopy/ar/ld -> llvm tools (see docs/HARDWARE-TEST.md)

# gcc >= 14: BaseTools warnings are errors in the pinned EDK2
sed -i 's/-Werror/-Wno-error/g' Common/edk2/BaseTools/Source/C/Makefiles/header.makefile
# gcc >= 15 defaults to C23: Pccts uses old-style function pointers
sed -i 's/^COPT=-O$/COPT=-O -std=gnu89/' Common/edk2/BaseTools/Source/C/VfrCompile/Pccts/{dlg,antlr}/makefile

./build.sh --device a52sxq --release RELEASE --toolchain CLANG38 --skip-rootfs-gen
```

Output: `boot-a52sxq.img` in `edk2-msm/out/` (BootShim + UEFI firmware volume).

## Status

- [x] Device config, platform DSC/FDF, SM7325 reuse.
- [x] Firmware builds (`SM7325_UEFI.fd`, 32 MiB FD with ~6 MiB used).
- [x] KblApp replaces SimpleInit/Shell as the UEFI application in the FDF.
- [ ] Boots on hardware (boot partition only; recovery untouched).
- [x] Ext4Dxe/F2fsDxe bundled in the firmware volume.
- [x] KBL resource ramdisk (bundled TWRP) consumed by KblApp (KBL Recovery menu entry).

## Safety

This image goes to the `boot` partition only. Keep the stock boot image and
Odin available. See [docs/HARDWARE-TEST.md](../../../docs/HARDWARE-TEST.md).
