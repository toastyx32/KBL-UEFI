# KBL-UEFI

**KernelBootloader-UEFI** is a UEFI third-stage bootloader for Android multi-boot on Qualcomm
arm64 devices. It lives in `boot.img` in place of the Android kernel, keeps every operating
system and every per-OS data image on the existing `userdata` partition, and never repartitions
the device.

It is built on two upstream projects:

- **[Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium)** (Project Silicium) - the
  UEFI platform. It already brings up UEFI on the Galaxy A52s 5G (`a52sxq`, SM7325).
- **[Limine](https://github.com/limine-bootloader/limine)** (Mintsuki and contributors) - the
  menu UI and the Linux boot handoff, modified for KBL's Android multiboot needs.

> Status: **rebasing**. The first EDK2/edk2-msm implementation was removed after it hung on
> real hardware; the UEFI side is being rebuilt on Mu-Silicium + Limine. The KBL Store design,
> the Android `kbl-init` shim, the TWRP fork and the host tools are kept. Research notes:
> [`docs/FINDINGS.md`](docs/FINDINGS.md), plan: [`docs/PLAN.md`](docs/PLAN.md).

## The idea

```
ABL (UEFI) → boot.img → BootShim + Mu-Silicium UEFI firmware → KBL menu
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

Samsung Galaxy A52s 5G (`a52sxq`, Snapdragon 778G / SM7325), boot header **v3**, QHEE
hypervisor at EL2 so KBL runs at **EL1**. See [`docs/DEVICE-a52sxq.md`](docs/DEVICE-a52sxq.md)
and [`docs/HYPERVISOR-QHEE.md`](docs/HYPERVISOR-QHEE.md). Gunyah-based platforms are out of
scope by project rule.

## Repository layout

| Path | What |
|---|---|
| `external/Mu-Silicium/` | UEFI platform base (submodule) |
| `external/limine/` | UI + boot handoff base (submodule) |
| `src/` | KBL's own UEFI code (rebuilt on the bases) |
| `shim/` | `kbl-init`, the initramfs shim that maps OS images |
| `recovery/` | TWRP fork additions (slot management, per-OS wipe, flash-to-slot) |
| `tools/kblctl/` | Host CLI for boot images, installers and the store |
| `configs/` | Per-device configuration |
| `docs/` | Plan, findings, architecture, device, store, recovery and testing docs |
| `tests/` | Unit tests and device checklists |
| `scripts/` | Host build helpers |

## Building

Clone with the upstream bases:

```bash
git clone --recursive https://github.com/toastyx32/KBL-UEFI
```

Upstream builds live in their own trees:

```bash
# Mu-Silicium (device entry: a52sxq; see its Building.md)
cd external/Mu-Silicium
./setup_env.sh -p apt                 # install host packages (distro-specific)
git submodule update --init --recursive
./build_uefi.py -d a52sxq -r RELEASE  # writes Mu-a52sxq.img

# Limine
cd external/limine
./bootstrap && ./configure --enable-uefi-aarch64 && make
```

The KBL build wrapper is being rebuilt together with `src/`; see [`docs/PLAN.md`](docs/PLAN.md).

Host tools:

```bash
PYTHONPATH=tools/kblctl python -m kblctl.cli boot info boot.img
PYTHONPATH=tools/kblctl python -m unittest discover -s tests/unit -v
```

## Documentation

- [`docs/FINDINGS.md`](docs/FINDINGS.md) - everything learned about the device, boot chain and project
- [`docs/PLAN.md`](docs/PLAN.md) - master plan and milestones
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) - component map and invariants
- [`docs/DEVICE-a52sxq.md`](docs/DEVICE-a52sxq.md) - device facts and checklists
- [`docs/HYPERVISOR-QHEE.md`](docs/HYPERVISOR-QHEE.md) - EL2/QHEE compliance rules
- [`docs/KBL-STORE.md`](docs/KBL-STORE.md) - store format
- [`docs/RECOVERY-BUILD.md`](docs/RECOVERY-BUILD.md) - TWRP fork build
- [`docs/HARDWARE-TEST.md`](docs/HARDWARE-TEST.md) - flashing and device test procedure
- [`docs/TESTING.md`](docs/TESTING.md) - test layers
- [`docs/LICENSING.md`](docs/LICENSING.md) - license inventory

## Credits

KBL-UEFI stands on Mu-Silicium, Limine, TianoCore EDK2, Qualcomm ABL, TWRP and AOSP. See
[`CREDITS.md`](CREDITS.md) and [`docs/LICENSING.md`](docs/LICENSING.md).

## License

GPL-3.0-or-later for KBL's own code (see `LICENSE`); components keep their own licenses.
Kernel- and TWRP-derived pieces remain GPL-2.0 where applicable. No warranty.
