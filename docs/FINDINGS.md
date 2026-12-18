# Findings

Everything we learned about the A52s 5G, its boot chain, and the KBL project, in one place.
Most of this was gathered while the first (EDK2/edk2-msm) implementation was being brought up;
the platform facts apply to any UEFI approach, while the sections marked *historical* describe
work that was later removed and will be rebuilt on Mu-Silicium + Limine.

Cross-references: [`DEVICE-a52sxq.md`](DEVICE-a52sxq.md), [`HYPERVISOR-QHEE.md`](HYPERVISOR-QHEE.md),
[`KBL-STORE.md`](KBL-STORE.md), [`RECOVERY-BUILD.md`](RECOVERY-BUILD.md), [`HARDWARE-TEST.md`](HARDWARE-TEST.md).

## Contents

1. [Device](#1-device)
2. [Boot chain and exception levels](#2-boot-chain-and-exception-levels)
3. [ABL / LinuxLoader](#3-abl--linuxloader)
4. [Boot image formats](#4-boot-image-formats)
5. [Partitions](#5-partitions)
6. [Hardware blocks](#6-hardware-blocks)
7. [Memory map](#7-memory-map)
8. [Hypervisor policy (QHEE)](#8-hypervisor-policy-qhee)
9. [KBL Store](#9-kbl-store)
10. [Recovery](#10-recovery)
11. [Emulator results](#11-emulator-results)
12. [Hardware test log](#12-hardware-test-log)
13. [Upstream bases](#13-upstream-bases)
14. [Open questions](#14-open-questions)

---

## 1. Device

| Item | Value | Source |
|---|---|---|
| Device | Samsung Galaxy A52s 5G, `a52sxq` | device tree / kernel |
| SoC | Qualcomm Snapdragon 778G 5G (SM7325) | device tree / kernel |
| Models | SM-A528B family (region variants) | LineageOS/PixelExperience wikis |
| Storage | 128 GB model, `userdata` > 90 GB | user |
| Slots | single slot, no A/B | user |
| Bootloader | unlocked, Knox efuse tripped, Knox Guard off, vbmeta/AVB disabled | user |
| Firmware analysed | `A528BXXSBGYI3` (One UI, Android 14) | AP tar |
| Kernel | `5.4.254-qgki-28575149-abA528BXXSBGYI3` | boot.img strings |
| Hypervisor | QHEE at EL2 | user + DTB + `hyp` partition |
| KBL exception level | EL1 | user; ABL enters the kernel at EL1 |

The bootloader is Qualcomm's standard UEFI chain with Samsung/Knox additions. There is no
fastboot; flashing is done through Samsung download mode (Odin/Heimdall).

## 2. Boot chain and exception levels

```
PBL (EL3 secure) → XBL (EL3 secure setup) → QHEE (EL2) → ABL (EL1) → boot.img payload (EL1)
                                                                  → Android kernel (EL1)
```

- QHEE is Qualcomm's hypervisor execution environment, loaded and verified by XBL, running at
  EL2 under TZ authority. It drops to EL1 into ABL. KBL and the Android kernel inherit the same
  EL1 context.
- Evidence: the `hyp` GPT partition, `reserved-memory/hyp@80000000` (6 MiB, `no-map`), `HYP_CMA`,
  `qcom,hyplog-enabled`, `qcom,hyp-core-ctl`, and the vendor kernel's `CONFIG_QCOM_HYP_CORE_CTL`.
- `CONFIG_HAVEN_*` (Gunyah's old name) being enabled is generic Qualcomm configuration, **not**
  proof of Gunyah. The user confirmed QHEE; a runtime check is still on the device checklist.
- At EL1 the hypervisor's stage-2 translation, EL2 registers, timers and GIC virtualization are
  all off limits. The binding rules are in [`HYPERVISOR-QHEE.md`](HYPERVISOR-QHEE.md); the short
  version is: EL1 only, no HVC/SMC, no PSCI, single core, never touch `hyp` memory, reuse ABL's
  handoff and DTB.

## 3. ABL / LinuxLoader

The stock BL firmware (`BL_A528BXXSBGYI3_...tar.md5`) contains `abl.elf.lz4`, `xbl.elf.lz4`,
`xbl_config.elf.lz4`, `tz.mbn.lz4`, `hypvm.mbn.lz4`, `devcfg.mbn.lz4`, and the rest of the
secure chain.

`abl.elf`:

```
ELF32 ARM container, 4 MiB
  LOAD segment   physical 0x9FA00000, size 0x220000    <- where ABL itself runs
  inner FV       at file offset 0x3000
    Odin          (download-mode application)
    LinuxLoader   (Android boot logic; PE32+ AArch64)
    Cryptest
    QuestSOD
```

So ABL occupies `0x9FA00000-0x9FC20000`. Any UEFI payload loaded from `boot.img` has to coexist
with that placement (BootShim's firmware volume was placed at `0xCE000000`, which the stock DTB
shows as free).

ABL's `LinuxLoader.efi` is a full UEFI application, but when it boots `boot.img` it does **not**
hand the kernel to UEFI `LoadImage()`:

1. It parses the Android boot image itself.
2. It copies kernel/ramdisk/DTB to fixed physical addresses.
3. It calls `ShutdownUefiBootServices()`.
4. It disables MMU/caches/interrupts and jumps to the kernel entry with `x0 = DTB`
   (arm64 Linux boot protocol).

A bare `.efi` in the kernel slot therefore gets **no UEFI services**. A self-contained UEFI
platform (BootShim + firmware volume) is required; this is what Mu-Silicium provides.

## 4. Boot image formats

Stock `boot.img` (from AP firmware):

```
header v3, page size 4096
kernel   48,808,448 B   raw arm64 Image (PE/MZ stub)
ramdisk     725,840 B   gzip
trailer  SEANDROIDENFORCE
padding  to 96 MiB
footer   AVB hash footer
arm64 Image header: text_offset 0x80000, image_size 0x33e5000, flags 0xa (4K pages, physical placement)
```

Stock `recovery.img`: header **v2**, kernel 48,808,448 B, ramdisk 13,669,764 B.
Stock `vendor_boot.img`: v3, vendor ramdisk 708,742 B, DTB 466,451 B, no bootconfig.
Stock `dtbo.img`: Android DTBO, 3 entries, 764,913 B total.

Samsung-specific details that matter when replacing `boot.img`:

- The `SEANDROIDENFORCE` trailer after the ramdisk is expected by the Samsung boot chain.
- The image is padded to the full partition size.
- The AVB footer is signed with Samsung's key. With vbmeta disabled it is not needed; a
  self-signed footer could make verification stricter, so it is deliberately omitted.
- The arm64 Image header in the kernel slot (`text_offset`, `image_size`, `flags`) should look
  like a real kernel; all-zero fields are suspicious to the bootloader.

A KBL-style `boot.img` is therefore:

```
boot header v3 | "kernel" = BootShim + UEFI firmware volume | ramdisk = resources | SEANDROIDENFORCE | padding
```

## 5. Partitions

Sizes in bytes, inferred from fully padded stock images with an AVB footer:

| Partition | Size | Hex |
|---|---|---|
| `boot` | 100,663,296 | 96 MiB (`0x6000000`) |
| `vendor_boot` | 100,663,296 | 96 MiB |
| `dtbo` | 25,165,824 | 24 MiB (`0x1800000`) |
| `recovery` | 81,788,928 | 78 MiB (`0x4e00000`) |

`super` and `userdata` are measured on the device (GPT/PIT); the AP firmware's `super` is
6.66 GB compressed and the initial `userdata.img` is 1.59 GB.

Write policy: KBL writes only `boot` (or `init_boot` on v4 devices) and `userdata`. It never
writes `recovery`, `super`, or any boot-chain partition. Partition classes and the exact
never-touch list are in [`DEVICE-a52sxq.md`](DEVICE-a52sxq.md).

## 6. Hardware blocks

The A52s uses the standard SM7325 blocks, so SM7325 platform drivers are the right family:

| Block | Address / part |
|---|---|
| UFS controller | `ufshc@1d84000` (`qcom,ufshc`) |
| DSI controller | `mdss_dsi_ctrl0@ae94000` (`qcom,dsi-ctrl-hw-v2.5`) |
| PMICs | PM7325, PM8350B, PM8350C, PMK8350, PMR735A |
| Display | 1080x2400 |

The board-specific gap is panel/regulator configuration and the exact state ABL leaves the
hardware in, not the SoC driver family.

## 7. Memory map

Reserved-memory regions from the stock vendor DTB (high memory only), plus the UEFI
allocations used by the first implementation:

| Range | Size | Name |
|---|---|---|
| `0x80000000` | 6 MiB | `hyp@80000000` (QHEE, `no-map`) |
| `0x9FA00000` | 2.125 MiB | ABL itself |
| `0xB0400000` | 147 MiB | DXE heap (first implementation) |
| `0xC0000000` | 81 MiB | `removed_region@c0000000` |
| `0xCE000000` | 32 MiB | KBL firmware volume (first implementation) |
| `0xD0800000` | ~119 MiB | `pil_trustedvm_region@d0800000` |
| `0xD7EF7000` | 36 KiB | `qrtr-shmem` |
| `0xD7F00000` | 512 KiB | `neuron_block@0` |
| `0xD7F80000` | 512 KiB | `neuron_block@1` |
| `0xE1000000` | 35 MiB | `splash_region` (bootloader framebuffer) |
| `0xE3300000` | 1 MiB | `dfps_data_memory` |

Free gaps of at least 16 MiB found in the same map: `0x83600000` (49 MiB), `0x9C700000`
(56 MiB), `0x9FFD0000` (260 MiB), `0xB9700000` (105 MiB), `0xC5100000` (143 MiB),
`0xD8000000` (144 MiB).

Notes:

- The firmware volume at `0xCE000000` did not collide with any reserved region.
- Mu's own `MemoryMapLib` is the authority for the current firmware (it differs from the
  stock DTB map): UEFI FD `0x9FD00000`, SEC heap `0x9FF00000`, stack `0x9FF90000`, KBL handoff
  page `0x9FFE0000`, DXE heap split around the 70 MiB KBL Recovery window at `0xA1000000`.
- Mu-Silicium's proven a52sxq layout is different and also safe: UEFI FD `0x9FD00000`
  (2 MiB), SEC heap `0x9FF00000`, stack `0x9FF90000`, log buffer `0x9FFF7000` - all inside the
  free gap between `0x9C700000` and `0xB0400000`.
- The framebuffer address `0xE1000000` **is** inside `splash_region` - intentional for the
  splash-paint diagnostic (writing there only changes the displayed image).
- `HYP_CMA` is also reserved; its size is not in the excerpt used above.

## 8. Hypervisor policy (QHEE)

Binding rules for anything KBL runs: EL1 only, no EL2 register writes, no HVC/SMC, no PSCI
calls, single core, never write the `hyp` partition / hyp reserved memory / `HYP_CMA`, preserve
or quiesce timer and GIC state the way ABL does, reuse ABL's DTB and handoff sequence, stay inside
stage-2 mapped memory, exit boot services before jumping, and leave no UEFI runtime services for
the next kernel. Full rationale and the kernel-crash analysis: [`HYPERVISOR-QHEE.md`](HYPERVISOR-QHEE.md).

## 9. KBL Store

`userdata` holds every OS and every per-OS data image; nothing is repartitioned:

```
userdata (Linux filesystem; f2fs preferred, ext4 supported)
├── OS/<slot>/      boot.img, vendor_boot.img, dtbo.img, super.img, vbmeta.img, ...
└── DATA/<slot>/    data.img, metadata.img, cache.img
```

Metadata lives inside the images (liblp in `super.img`, boot headers, filesystem labels/UUIDs),
so no sidecar metadata file is needed to boot. A slot with an OS but no `DATA/<slot>/data.img`
is flagged not bootable - Android cannot start without `/data`. Details:
[`KBL-STORE.md`](KBL-STORE.md).

## 10. Recovery

### Bundled in boot.img (KBL recovery entry)

The TWRP recovery (69 MB: 42 MB EFI-stub kernel, 25 MB ramdisk, 466 KB DTB, cmdline) does not
fit the 2 MiB firmware volume, so it travels in the `boot.img` ramdisk:

1. `src/tools/kbl-recovery-pack.py` extracts kernel/ramdisk/DTB/cmdline from `recovery.img`
   (boot header v2) into a `KBLR` resource blob (offsets, 4 KiB aligned).
2. `src/tools/kbl-embed-ramdisk.py` puts it in the v1 boot image's ramdisk slot and points
   `ramdisk_addr` at `0xA1000000`, a 70 MiB "KBL Recovery RAM" window reserved in
   `a52sxq` `MemoryMapLib` (carved out of the DXE heap).
3. Mu's BootShim stashes the ABL DTB pointer at `0x9FFE0000` (also reserved) before jumping
   into the firmware. ABL records the loaded ramdisk in `/chosen linux,initrd-start/end`.
4. A Visor entry with `kbl_recovery = 1` walks that FDT, finds the initrd range, parses the
   resource blob, installs the recovery DTB as an EFI configuration table, then boots the
   kernel through `LoadImage` with the cmdline as `LoadOptions` and the initrd through the
   `LINUX_EFI_INITRD_MEDIA` (LoadFile2) protocol.

The recovery is read from `.build/twrp-build/.../recovery.img`; nothing on the device is
written except the `boot` partition that the installer already targets.


KBL Recovery is a TWRP 12.1 fork for `a52sxq`, bundled as a resource in the KBL ramdisk and
never written to the `recovery` partition. The normal TWRP on `recovery` remains chainloadable
read-only and is the escape hatch.

Built and verified (2026-12-08): `mka recoveryimage` produced a 78 MB `recovery.img` (header v2,
kernel 42,994,176 B, ramdisk 25,628,160 B) containing the KBL init hook, `libkblflash.so` and
the dark-gray theme patch. Booting that ramdisk through the KBL handoff in QEMU with the Android
emulator arm64 kernel reached TWRP init and the `recovery` binary (MTP/USB started; SELinux
permissive). Framebuffer output was black because that emulator kernel has no virtio-gpu DRM
driver; TWRP's minui has a DRM backend, so a DRM-capable kernel renders.

Flashing redirection (so TWRP writes go to a KBL slot instead of real partitions) uses two
layers:

1. **By-name bind mounts** (primary): `/dev/block/by-name/<part>` is redirected to the slot's
   image.
2. **`LD_PRELOAD` `libkblflash.so`** (fallback, fail-closed) for paths that bypass by-name.

Host test result: `kblflash host test: 7 passed, 0 failed`. Bind-mount test mapping:
`super → KBL-SUPER`, `boot → KBL-BOOT`, `recovery → STOCK-RECOVERY`, `stock → STOCK-SUPER`.

Installers are TWRP zips (no Odin needed); the boot installer backs up `boot` to
`/sdcard/KBL_tmp` before writing. Build steps: [`RECOVERY-BUILD.md`](RECOVERY-BUILD.md).

## 11. Emulator results

*Historical: these were run against the first EFI implementation and its QEMU harness. The
harness was removed with that implementation; the results are kept because they prove the
concepts (boot image parsing, store enumeration, Linux handoff, filesystem drivers).*

- The UEFI app built for AArch64 and X64 and ran in QEMU: x86_64 + OVMF under **KVM**,
  aarch64 + AAVMF under **TCG** (an x86_64 host can only KVM x86_64 guests).
- The rEFInd-flavoured menu rendered and navigated (volume/power keys, confirmation dialog) in
  both architectures; screenshots were captured over QMP.
- Boot image v3/v4 parsing worked, including vendor_boot fragments.
- Real arm64 handoff at EL1: a probe kernel confirmed EL1, MMU off, DAIF masked, `x0 = DTB`,
  and Alpine Linux reached userspace init.
- A GPT disk with the real a52sxq partition sizes plus a KBL Store on `userdata` booted with
  both ext4 and f2fs: the filesystem driver loaded, the store was found on `userdata`, and the
  demo/stock/nodata slots, the `kbl.super=stock` tag and the missing-data flag all behaved.
- TWRP's recovery ramdisk reached TWRP init in QEMU (see above).
- Known QEMU limits: it cannot model Qualcomm hardware, so the device remains the final oracle;
  the host has no ARM KVM.

## 12. Hardware test log

| Attempt | Image | Result |
|---|---|---|
| 1 (2026-12-15) | KBL `boot.img` without `SEANDROIDENFORCE`, not padded | bootloader screen for a long time, then crash |
| 2 | Same with trailer + 96 MiB padding + stock-like Image header | hung indefinitely on the bootloader screen |
| 3 | Diagnostic build with splash-paint DXE marker | not reported (superseded by the Mu-Silicium decision) |
| 4 | Mu-Silicium + Limine | Silicium firmware booted; Limine menu appeared after fixing BDS launch, a NULL `boot_volume` and a double-config checksum panic |
| 5 | Mu-Silicium + Visor (this build) | pending - vertical mobile layout verified in QEMU |


Facts:

- The phone has no accessible UART, so there is no serial log; diagnosis relies on the screen
  and on USB enumeration from a host.
- The bootloader accepted the image (no rejection), so the hang is inside early UEFI/platform
  init, not image format validation.
- The splash-paint diagnostic (`KblPaintDxe`) was meant to distinguish "DXE reached" (colored
  bars) from "hang before DXE" (logo unchanged).
- Conclusion: a from-scratch SM7325 port on edk2-msm was the wrong starting point. Mu-Silicium
  already boots UEFI on this device family, so the project moved to it.
- Limine then booted on hardware, but its terminal grid could not be made comfortable on a
  portrait phone, so Visor replaced it (see section 13).

## 13. Upstream bases

Build status (2026-12-18): `src/build-a52sxq.sh` builds Visor (AArch64, `gui,fade,discover`)
and Mu-Silicium with KBL patches, producing `out/boot-a52sxq-visor.img` (boot header v1, FD at
`0x9FD00000`) and `out/twrp-zips/kbl-visor-installer-a52sxq.zip`. Visor is in the FV in the
`PcdShellFile` slot (`C57AD6B7-0515-40A8-9D21-551652854E37`) and is also launched directly by
`PlatformBootManagerAfterConsole`: the persisted BootOrder cannot be relied on, and BDS had
shown the Silicium "No Operating System Found" screen without ever trying the shell-slot
option.

Earlier base - Limine (now removed): Limine did boot on hardware, but its terminal grid is a
poor fit for a portrait phone. Font scale trades columns for glyph size, and
`menu_init_term()` fell back to the tiny UEFI text console below 40 columns. It was replaced
by Visor; the detailed Limine survey is in git history.

### Visor

- Surveyed checkout: `external/Visor-BootManager` (main, version 1.6.x). License:
  **BSD-2-Clause**, IO-ZetZor. Freestanding C on **gnu-efi**; supports x86_64, AArch64 and RV64.
- GUI (`src/gui/`): `gui_menu.c` lays entries out as one horizontal row of icons
  (`calc_row_layout`, `draw_page`, `gui_draw_menu`), `gui_panels.c` places the power column,
  `gui_run.c` is the input loop (`ConIn->ReadKeyStroke`) and `move_menu_focus`. Metrics are in
  `src/include/gui_internal.h`; `ui_base()` is the smaller screen dimension, and icon, name,
  title and power sizes derive from it.
- Config: `\EFI\visor\boot.conf` (`src/config/config.c`), read through the UEFI
  SimpleFileSystem. Upstream has no built-in default: without the file it auto-detects entries.
- Build: cross-build gnu-efi (`make -C gnu-efi-src ARCH=aarch64 CROSS_COMPILE=aarch64-linux-gnu-
  lib gnuefi`), then `make ARCH=aarch64 PROFILE=custom FEATURES=gui,fade,discover` →
  `visor_aa64.efi`.
- KBL changes (`src/visor/patches/`): portrait metrics (patch 0001), a vertical row list
  `[icon] [name]` using the full screen height with Power Off / Reboot buttons and a No/Yes
  confirmation dialog (0002, 0005), vertical-list key semantics plus an F1/F2 volume-key
  fallback (0003), and an embedded config fallback for the no-ESP device (0004). The
  pointer/mouse feature is disabled in the build.
- Verified: the 1080x2400 vertical layout in QEMU (x86_64 OVMF + bochs display). Hardware
  verification of the Visor build is the next test.

### Mu-Silicium

- Surveyed checkout: `external/Mu-Silicium`, shallow `main` commit `0842714`.
  License: **BSD-2-Clause** for the tree; drivers under `GPLDrivers`/`GPLApplications`/
  `GPLLibrary` are GPL-2.0-or-later (see its `README.md` and `LICENSE`).
- **a52sxq is a supported, Active device**: `Platforms/Samsung/a52sxqPkg/`
  (`a52sxq.dsc`, `a52sxq.fdf`, `DeviceBuild.py`, `ConfigurationMapLib`, `MemoryMapLib`),
  plus `Resources/Configs/a52sxq.toml`, `Resources/DTBs/a52sxq.dts/.dtb` and an entry in
  `Status.md` (State: Active). Not to be confused with `a52qPkg` (A52 4G, SM7125).
- SoC package is `Silicon/Qualcomm/KodiakPkg` (**Kodiak = SM7325**), shared with Xiaomi
  `lisa` and Nothing `spacewar`. GIC distributor `0x17A00000`.
- **UEFI loading** (`Resources/Configs/a52sxq.toml`):

  ```toml
  [boot_shim]
  requires_kernel_header = true
  [uefi_fd]
  base = 0x9FD00000
  size = 0x200000
  [boot_image_kernel]
  kernel_compression = "gzip"
  append_dtb         = true
  [boot_image]
  header_version = 1
  ```

  `BootShim.S` carries an arm64 Image header, copies exactly `FD_SIZE` bytes of payload to
  `FD_BASE` and branches there. The UEFI FD is at **`0x9FD00000`, 2 MiB** (inside the free gap
  found in the stock DTB map). The boot image is **header v1**: kernel =
  `gzip(BootShim + SILICIUM_UEFI.fd)` with `a52sxq.dtb` appended, ramdisk = a 5-byte dummy.
  With mkbootimg defaults the kernel lands at `0x10008000`, tags at `0x10000100`, ramdisk at
  `0x11000000`.
- `MemoryMapLib` reserves the UEFI FD (`0x9FD00000`+2 MiB), SEC heap (`0x9FF00000`), stack
  (`0x9FF90000`) and log buffer (`0x9FFF7000`); `PcdSystemMemoryBase` is `0x80000000`.
  SEC enters at `0x9FD00000`, sets `SP = 0x9FFD0000`, and calls `SecEntry`.
- Drivers: `SimpleFbDxe` for display (`USE_CUSTOM_DISPLAY_DRIVER = 0`; "Display Reserved"
  `0xE1000000`, 1080x2400), prebuilt Qualcomm `UFSDxe`, USB device mode (host mode does not
  work), and Samsung prebuilts (`CcicDxe`, `RedriverDxe`, `MuicDxe`, `ChgDxe`).
- Build: `build_uefi.py` + per-platform `DeviceBuild.py` (edk2toolext/stuart, CLANGPDB,
  `aarch64-linux-gnu-` prefix), `setup_env.sh` for host packages. EDK2 base is **Project Mu**
  (`mu_basecore` `release/202608`, `mu_plus`, `mu_oem_sample`), with `Binaries` and
  `Silicium-ACPI` submodules. `build_active_devices.sh` builds every Active device from
  `Status.md`.

## 14. Open questions

1. Exact Mu-Silicium a52sxq platform structure and build flow (see section 13).
2. How KBL's menu/store logic will be layered on Limine's UI and handoff.
3. Whether the KBL Store should be f2fs only or f2fs + ext4.
4. Desired Android versions for the first guest slots.
5. Whether stock Android is migrated into a KBL slot automatically during install.
6. Runtime confirmation of the hypervisor (`/sys/hypervisor`, dmesg) on the device.
