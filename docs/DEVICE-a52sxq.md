# Device: Samsung Galaxy A52s 5G (`a52sxq`)

First KBL-UEFI target. Later devices are ported only after this one boots.

## Facts

| Item | Value | Source |
|---|---|---|
| SoC | Qualcomm Snapdragon 778G 5G (SM7325) | device tree / kernel |
| Codename | `a52sxq` | Samsung kernel |
| Models | SM-A528B family (region variants) | LineageOS/PixelExperience wikis |
| Storage | **128 GB model** | user |
| Slots | **single slot, no A/B** | user |
| Bootloader | **unlocked**, Knox efuse **tripped**, Knox Guard **off**, vbmeta/AVB **disabled** | user |
| Firmware analysed | `A528BXXSBGYI3` (One UI, Android 14) | AP tar in `~/Downloads` |
| Kernel | `5.4.254-qgki-28575149-abA528BXXSBGYI3` | boot.img strings |
| Boot image header | **v3**, page size 4096 | `kblctl boot info` on stock boot.img |
| Recovery image header | v2 | `kblctl boot info` on stock recovery.img |
| Bootloader | Qualcomm UEFI chain (PBL → XBL → ABL) with Samsung/Knox additions; download mode (Odin/Heimdall), no fastboot assumed | GPT list, user |
| Hypervisor | **QHEE at EL2** (user confirmed no Gunyah) | user + DTB/`hyp` partition |
| KBL exception level | **EL1** | user; ABL enters the kernel at EL1 |

## Boot chain and exception levels

```
PBL (EL3 secure) → XBL (EL3 secure setup) → QHEE (EL2) → ABL (EL1) → boot.img payload (KBL, EL1)
                                                                  → Android kernel (EL1)
```

QHEE is verified by XBL and runs at EL2 under TZ authority. XBL sets up EL3, drops to EL2
into QHEE, and QHEE drops to EL1 into ABL. This is the standard Qualcomm QHEE flow (general
description: <https://jaseg.de/blog/kvm-on-qualcomm-arduino-uno-q>).

The `hyp` GPT partition, the `hyp@80000000` reserved-memory node (6 MiB, `no-map`), the
`HYP_CMA` ion heap and `qcom,hyplog-enabled` are all part of this. Full compliance rules
and the kernel-init crash analysis: [`HYPERVISOR-QHEE.md`](HYPERVISOR-QHEE.md).

## Binding hypervisor policy

KBL runs at **EL1 only**. QHEE (and any Knox EL2 component) is never modified.

1. Never write EL2 system registers (`HCR_EL2`, `CNTHCTL_EL2`, `VTTBR_EL2`, `ICH_*`, `SCTLR_EL2`,
   `CPTR_EL2`, `MDCR_EL2`, ...). At EL1 they are inaccessible or trapped anyway.
2. Never call `HVC`/`SMC` directly. KBL makes no PSCI calls. The target kernel owns PSCI.
3. Never write the `hyp` partition or the hyp reserved memory / `HYP_CMA`.
4. Do not copy Renegade/edk2-msm's EL2 setup path. Detect `CurrentEL`, assert EL1 on this
   device, and hand off at EL1.
5. Single core only: no MP services, no CPU hotplug, no PSCI `CPU_ON`/`CPU_OFF`.
   The OS's `hyp_core_ctl` driver reserves CPUs for the hypervisor; KBL must leave all CPU
   power state alone.
6. GIC/timer: touch only EL1-accessible state and restore it before handoff.
7. If an EDK2 driver unconditionally touches an EL2 register, patch it behind a
   `CurrentEL` check (M1 task, tracked in `docs/PLAN.md`).

## Kernel source findings (a52sxq)

Samsung/Qualcomm 5.4 vendor kernel (`kernel-samsung/reference-bone-machine`):

- `CONFIG_QCOM_HYP_CORE_CTL=y` - `drivers/soc/qcom/hyp_core_ctl.c`, reserves CPUs for the
  hypervisor through the HAVEN hcall interface.
- `CONFIG_ARM64_VHE=y` - VHE support, but the kernel runs at EL1 under QHEE; VHE is only
  used when the kernel actually owns EL2 (e.g. as a KVM host).
- `CONFIG_HAVEN_DRIVERS=y`, `CONFIG_QRTR_HAVEN=y`, `CONFIG_HVC_HAVEN=y`,
  `CONFIG_NEURON_CH_HAVEN=y` - Qualcomm's HAVEN/Gunyah guest interface code is compiled in.
  This is generic Qualcomm configuration and is **not** proof that the device runs Gunyah.
  The user confirmed it does not; verify at runtime (`/sys/hypervisor`, `dmesg`) in M0.
- `drivers/soc/qcom/hab/hyp_stub.c` - hypervisor bus stub.
- Reserved memory: `hyp@80000000` (0x600000), `HYP_CMA`, `qcom,hyp-core-ctl`,
  `qcom,hyplog-enabled` in the static vendor DTB.

## Firmware image findings

From the AP tar (`AP_A528BXXSBGYI3_...tar.md5`):

| Image | Header | Payload | Partition size |
|---|---|---|---|
| `boot.img` | v3, page 4096 | kernel 48,808,448 B, ramdisk 725,840 B | **96 MiB** (`0x6000000`) |
| `vendor_boot.img` | v3, page 4096 | vendor ramdisk 708,742 B, DTB 466,451 B, no bootconfig | **96 MiB** |
| `dtbo.img` | Android DTBO, 3 entries | 764,913 B total | **24 MiB** (`0x1800000`) |
| `recovery.img` | v2, page 4096 | kernel 48,808,448 B, ramdisk 13,669,764 B | **78 MiB** (`0x4e00000`) |

Partition sizes are inferred from the fully padded images with an AVB footer at the end.
The boot partition is large, which is good news for the KBL payload + recovery resources.

Other facts:

- `super` is 6.66 GB compressed in the AP; `userdata.img` is 1.59 GB compressed (initial image only).
- The kernel is a GKI 5.4 kernel; boot and recovery use the same kernel image.
- Vendor ramdisk (`vendor_boot`) contains `first_stage_ramdisk/fstab.qcom` and vendor modules
  (`lib/modules/5.4-gki`). The modules list includes UFS, crypto, clock, pinctrl, RPMH, SCM.
- The vendor defconfig has `CONFIG_F2FS_FS=y`, `CONFIG_BLK_DEV_LOOP=y`, `CONFIG_BLK_DEV_DM=y`,
  `CONFIG_DM_CRYPT=y`, `CONFIG_DM_VERITY=y`, `CONFIG_EXT4_FS=y`: the shim can expect loop,
  device-mapper, ext4 and f2fs in the kernel. Verify against the actual GKI binary at M1.

## `/data` fstab nuance (important)

`first_stage_ramdisk/fstab.qcom` in `vendor_boot` only mounts `system`, `vendor`, `product`.
The `/data` and `/metadata` entries are elsewhere (vendor image / recovery fstab). The stock
recovery fstab shows:

```
/dev/block/by-name/metadata  /metadata ext4 ... wait,first_stage_mount,formattable,check
/dev/block/bootdevice/by-name/userdata /data f2fs ... wait,encryptable=footer,length=-16384
```

Consequences for KBL:

- Mapping the `userdata` by-name device to the slot's `data.img` requires no fstab change at
  all, but keeps the OS's encryption expectations.
- Removing encryption flags (v1, unencrypted slots) requires patching the OS vendor fstab at
  slot import time, or injecting an init hook - not just the vendor_boot ramdisk.
- Per-OS `metadata.img` mapping is needed before first-stage init if `/metadata` is
  first-stage mounted.

Decision deferred to M3; documented so it is not discovered late.

The recovery fstab also references `keydata`, `carrier` and `vbmeta_samsung`, which do not
appear in the GPT list provided. Verify on the device; fstab files are often generic across
Qualcomm/Samsung variants.

## Partition handling

| Class | Partitions | KBL |
|---|---|---|
| Secure boot chain | `xbl`, `xbl_sec`, `tz`, `hyp`, `abl`, `devcfg`, `cdt`, `ddr` | never touch |
| TZ / Knox / secure | `cmnlib`, `cmnlib64`, `keymaster`, `uefisecapp`, `tziccc`, `tz_kg`, `storsec`, `spu`, `bksecapp`, `secdata`, `devinfo` | never touch |
| UEFI-adjacent | `imagefv`, `uefivarstore` | read only (variables via UEFI services) |
| Modem/DSP | `apnhlos`, `modem`, `modemst1/2`, `dsp`, `fsg`, `aop`, `cpucp`, `qupfw` | never touch |
| Debug/factory | `debug`, `logdump`, `logfs`, `rawdump`, `apdp`, `fsc`, `bota`, `testparti`, `em`, `hdm`, `omr`, `shrm`, `steady`, `ssd`, `uhuh` | never touch |
| Android standard | `boot`, `vendor_boot`, `dtbo`, `recovery`, `super`, `metadata`, `userdata`, `cache`, `vbmeta`, `vbmeta_system`, `persist`, `persistent`, `param`, `frp`, `limits`, `limits-cdsp`, `btd`, `keyrefuge`, `keystore`, `misc`, `pad` | **write only `boot` + `userdata`** |
| Samsung identity/calibration | `efs`, `sec_efs`, `prism`, `optics` | never touch |
| Misc | `vk` | never touch |

`super` is left untouched in v1; the Stock Android KBL entry can still boot it with a saved
stock `boot.img`.

## M0 checklist

Done from the host (this document):

- [x] Firmware identified and boot images extracted.
- [x] Boot header version confirmed: **v3**.
- [x] Kernel version and GKI nature confirmed.
- [x] Partition sizes for `boot`, `vendor_boot`, `dtbo`, `recovery` measured.
- [x] Hypervisor checked in kernel source and DTB: QHEE/HAVEN code exists; no Gunyah
      confirmation from config. User confirms QHEE, not Gunyah.
- [x] EL1 execution requirement and hypervisor policy written down.
- [x] `/data` fstab location discovered.
- [x] Kernel built-in loop/dm/ext4/f2fs indicated by the vendor defconfig.
- [x] Bootloader unlocked and Knox efuse tripped (user).
- [x] Knox Guard off (user).
- [x] vbmeta verification/verity disabled - standard for an unlocked bootloader (user).
- [x] Storage variant: 128 GB model (user); `userdata` is > 90 GB. Exact size is read
      dynamically at install time - never hardcode it (the 256 GB model is larger).
- [x] TWRP baseline identified: <https://github.com/TeamWin/android_device_samsung_a52sxq>
      (mirror: <https://github.com/salvogiangri/android_device_samsung_a52sxq>, branch
      `android-12.1`; kernel source `salvogiangri/android_kernel_samsung_sm7325`, branch
      `twrp-12.1`). Simon1511's LineageOS trees are a second reference.

Still needs the device (user):

- [ ] Bootloader unlock state, KG state, Knox warranty state. **Unlocked + Knox tripped confirmed by user; KG state still to check.**
- [ ] **Full** stock firmware for Odin restore (AP + BL + CP + CSC/HOME_CSC + USERDATA).
      Currently only the AP tar is on the host. The user accepts downloading it if the device is
      bricked; downloading it *before* flashing is still strongly recommended.
- [ ] Download-mode access and Odin/Heimdall flashing verified.
- [ ] GPT/PIT dump and real partition sizes (verify the inferred ones).
- [ ] `userdata` size is measured at install time (> 90 GB on the 128 GB model; larger on 256 GB).
- [ ] Whether `boot` is the only KBL write target (`init_boot` is not in the GPT list).

> Universal rule for unlocked devices: AVB off, no Knox Guard, userdata size varies per phone.
> The installer must detect these at runtime and never assume them.

## Universal assumptions for unlocked devices

Anyone with an unlocked bootloader has:

- AVB/vbmeta verification disabled (or must disable it),
- no Knox Guard enforcement,
- a `userdata` partition whose size depends on the model.

So the installer checks all three at runtime, and KBL never hardcodes `userdata` size.

## Safety rules

- **Emulator first.** Nothing is flashed until KBL boots and runs in the emulator
  (QEMU/Cuttlefish). This is a hard requirement from the user.
- Never flash both slots (there is only one).
- Keep a stock `boot.img` and full firmware outside the device.
- First device test is a non-Android test kernel.
- `userdata` migration is destructive; confirm twice.

## Evidence commands

```bash
tar -tvf AP_*.tar.md5 | grep -iE '(boot|dtbo|vbmeta|recovery|super|userdata)'
lz4 -d boot.img.lz4 boot.img
kblctl boot info boot.img                     # v3, 4096, sizes
unpack_bootimg --boot_img boot.img --out boot_unpacked --format mkbootimg
unpack_bootimg --boot_img vendor_boot.img --out vendor_boot_unpacked --format mkbootimg
dtc -I dtb -O dts vendor_boot_unpacked/dtb -o vendor_boot.dts
grep -nE 'hyp@|HYP_CMA|hyp-core-ctl' vendor_boot.dts
```
