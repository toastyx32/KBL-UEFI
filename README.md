# KBL-UEFI

**KernelBootloader-UEFI** is a UEFI third-stage bootloader for Android multi-boot. It lives in
`boot.img` in place of the Android kernel, keeps every operating system and every per-OS data image
on the existing `userdata` partition, and never repartitions the device.

> Status: **M2 scaffold**. `KblApp` builds for AArch64/X64, boots in QEMU (AArch64 + AAVMF under
> TCG, x86_64 + OVMF under KVM), parses boot/vendor_boot v3/v4, renders a rEFInd-flavoured menu
> (VOL UP/DN + POWER, confirmation dialog), and performs a real arm64 Linux handoff at EL1.
> Verified in QEMU with a probe kernel and with Alpine Linux reaching userspace init. Recovery
> integration is not implemented yet. See [`docs/PLAN.md`](docs/PLAN.md) and
> [`docs/HYPERVISOR-QHEE.md`](docs/HYPERVISOR-QHEE.md).

## The idea

```
ABL (UEFI) → boot.img → BootShim + KBL EDK2 firmware → KBL menu
                                                        ├─ Android OS slot
                                                        ├─ Stock Android
                                                        ├─ KBL Recovery (TWRP fork)
                                                        ├─ Normal TWRP (recovery partition)
                                                        └─ UEFI Shell
```

`userdata` becomes the KBL Store:

```
userdata/
├── OS/<slot>/      boot.img, vendor_boot.img, dtbo.img, super.img, ...
└── DATA/<slot>/    data.img, metadata.img, ...
```

Metadata lives inside the images (liblp in `super.img`, boot headers, filesystem labels), so KBL
needs no sidecar metadata file to boot Android.

## First target

Samsung Galaxy A52s 5G (`a52sxq`, Snapdragon 778G / SM7325), boot header **v3**. See
[`docs/DEVICE-a52sxq.md`](docs/DEVICE-a52sxq.md) for the feasibility checklist. Gunyah-based
platforms are out of scope by project rule.

## Repository layout

| Path | What |
|---|---|
| `kbl/KblPkg/` | EDK2 package: KBL UEFI application and libraries |
| `shim/` | `kbl-init`, the initramfs shim that maps OS images |
| `recovery/` | TWRP fork additions (slot management, per-OS wipe, flash-to-slot) |
| `tools/kblctl/` | Host CLI for slots and boot images |
| `docs/` | Plan, architecture, store format, device and testing docs |
| `tests/` | Unit, QEMU, Cuttlefish and device checklists |

## Build (planned)

EDK2 and edk2-msm are added as submodules at build time:

```bash
git submodule add https://github.com/tianocore/edk2 edk2
git submodule add https://github.com/edk2-porting/edk2-msm edk2-msm

source edk2/edksetup.sh
export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
build -a AARCH64 -t GCC5 -b RELEASE -p kbl/KblPkg/KblPkg.dsc
```

## Credits

KBL-UEFI stands on EDK2, edk2-msm/Renegade, Qualcomm ABL, EFIDroid, MultiROM, DualBootPatcher, lk2nd,
TWRP, EfiFs and AOSP. See [`CREDITS.md`](CREDITS.md) and [`docs/LICENSING.md`](docs/LICENSING.md).

## License

GPL-3.0-or-later for KBL's own code (see `LICENSE`); components keep their own licenses. Kernel and
TWRP-derived pieces remain GPL-2.0 where applicable. No warranty.
