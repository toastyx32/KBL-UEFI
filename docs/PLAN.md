# KBL-UEFI Master Plan

**KernelBootloader-UEFI** - a UEFI third-stage bootloader for Android multi-boot that lives in
`boot.img` and keeps every operating system and per-OS data image on the existing `userdata`
partition, without repartitioning the device.

The UEFI platform comes from **Mu-Silicium** (Project Silicium), and the menu UI and Linux boot
handoff are built from **Limine**, both with KBL-specific modifications. See
[`ARCHITECTURE.md`](ARCHITECTURE.md) and [`FINDINGS.md`](FINDINGS.md).

- Status: rebasing on Mu-Silicium + Limine
- First target: Samsung Galaxy A52s 5G (`a52sxq`, Snapdragon 778G / SM7325)
- Boot image header: v3 (A52s)
- Later devices: only after `a52sxq` works. Gunyah-based platforms are out of scope.

---

## 1. Why this shape

On Qualcomm, ABL (`LinuxLoader.efi`) is a UEFI application, but when it boots `boot.img` it does
not use UEFI `LoadImage()`: it parses the Android boot image, copies kernel/ramdisk/DTB to fixed
addresses, calls `ShutdownUefiBootServices()`, disables MMU/caches/interrupts, and jumps with
`x0 = DTB`. A bare `.efi` in the kernel slot gets no UEFI services, so `boot.img` must carry a
complete UEFI platform.

The two predecessors confirm the approach: Mu-Silicium already boots UEFI on `a52sxq`, and Limine
already provides a graphical menu and a well-tested Linux handoff. KBL adds the Android-specific
layer on top instead of reimplementing the platform and the boot protocol.

## 2. Scope and decisions

| Decision | Value |
|---|---|
| First target | Galaxy A52s 5G (`a52sxq`), Qualcomm SM7325 |
| UEFI platform | Mu-Silicium (Project Silicium), modified for KBL |
| UI and boot handoff | Limine, modified for KBL |
| Boot headers | v2/v3/v4 in `kblctl`; v3 first |
| Stock Android | kept as a KBL boot entry ("Stock") |
| Encryption | phase 2: per-OS encrypted data images with user passwords |
| Recovery | KBL Recovery (TWRP fork) bundled; normal TWRP chainloadable and never overwritten |
| Repartitioning | never. Writes limited to `boot`/`init_boot` and `userdata` |
| CPU policy | single core in the UEFI stage; no PSCI `CPU_ON`/`CPU_OFF`, no MP services |
| Exception level | EL1 only on the A52s (QHEE owns EL2) |

**Destructive operation warning:** taking over `userdata` destroys stock Android data. The
installer requires explicit confirmation and offers a backup / stock-slot import.

## 3. Boot chain

```
PBL (mask ROM)
  └─ XBL / UEFI firmware (EDK2, Qualcomm)
       └─ ABL = LinuxLoader.efi (UEFI app)
            └─ loads boot.img  →  BootShim + Mu-Silicium UEFI (KBL build)
                 └─ KBL boot manager (Limine-derived UI + handoff)
                      ├─ OS slot       → target Android kernel + KBL shim ramdisk
                      │                    └─ Android init (system from OS super.img)
                      ├─ Stock Android → stock boot.img + stock super
                      ├─ KBL Recovery  → bundled kernel + TWRP fork ramdisk
                      ├─ Normal TWRP   → recovery.img from recovery partition (read-only)
                      └─ UEFI Shell
```

Hypervisor rules (QHEE at EL2, KBL at EL1) are binding for every stage:
[`HYPERVISOR-QHEE.md`](HYPERVISOR-QHEE.md).

## 4. Repository layout

```
kbl-uefi/
├── external/
│   ├── Mu-Silicium/            # UEFI platform base (submodule)
│   └── limine/                 # UI + boot handoff base (submodule)
├── src/                        # KBL's own UEFI code (rebuilt on the bases)
├── shim/                       # kbl-init: initramfs shim that maps OS images
├── recovery/kbl-recovery-plugin/ # TWRP additions (slot manager, wipe, flash-to-slot)
├── tools/kblctl/               # host CLI (boot image pack/unpack, installer, store)
├── tests/                      # unit tests + device checklists
├── configs/                    # per-device configuration
├── docs/                       # plan, findings, architecture, device, store, testing
└── scripts/                    # host build helpers
```

Upstream source is never edited in place without a recorded patch; KBL changes to
Mu-Silicium/Limine live in `src/` or as patches with an explanation.

## 5. KBL Store

`userdata` is one Linux filesystem (f2fs preferred, ext4 supported) containing:

```
/OS/<slot-id>/     boot.img, vendor_boot.img, dtbo.img, super.img, vbmeta.img, ...
/DATA/<slot-id>/   data.img, metadata.img, cache.img
```

Metadata lives inside the images, so no sidecar file is required to boot.
Format and update rules: [`KBL-STORE.md`](KBL-STORE.md).

## 6. Android integration

KBL does not mount Android's system partitions. `kbl-init` (a tiny static init in the
concatenated initramfs, selected with `rdinit=/kbl-init`) maps the slot's images onto loop/dm
devices and overrides `/dev/block/by-name/*`, then `exec`s Android's `/init`. Android's own
liblp/fs_mgr code does the rest. See [`ARCHITECTURE.md`](ARCHITECTURE.md) and
[`DEVICE-a52sxq.md`](DEVICE-a52sxq.md) for the `/data` fstab nuance.

## 7. Recovery

- **KBL Recovery**: TWRP fork + bundled kernel/ramdisk stored as a KBL resource. A menu
  option, never written to the recovery partition.
- **Normal TWRP**: chainloaded read-only from `recovery.img`. Flashing a normal custom
  ROM/recovery remains the documented escape hatch that removes KBL.
- TWRP additions: KBL menu (slot list, sizes, default), wipe one OS data image, flash an OS
  zip to a slot, import stock, backup/restore/fsck/resize, migrate userdata.
- Flashing redirection: by-name bind mounts (primary) + `LD_PRELOAD` guard (fallback,
  fail-closed).
- Build: [`RECOVERY-BUILD.md`](RECOVERY-BUILD.md).

## 8. Testing

Emulator first, device last. Layers and commands: [`TESTING.md`](TESTING.md).
Hardware procedure and safety rules: [`HARDWARE-TEST.md`](HARDWARE-TEST.md).

## 9. Milestones

### R0 - Research (done)
- Device, boot chain, EL and hypervisor policy documented.
- Boot image, partition and memory map facts collected.
- Recovery built, theme applied, flash redirection verified on the host.
- First UEFI implementation tried on hardware and abandoned after hangs.

### R1 - UEFI platform on a52sxq (done, hardware-verifying)
- Mu-Silicium a52sxq platform builds (Mu-a52sxq.img, header v1, FD at 0x9FD00000).
- Limine BOOTAA64.EFI is included in the FV in the PcdShellFile slot. Relying on the
  persisted BootOrder to reach it failed on hardware (BDS exhausted the MsBootPolicy
  options and showed "No Operating System Found"), so `PlatformBootManagerAfterConsole`
  now launches Limine directly (patch 0002, with GOP diagnostic markers). Limine config
  is embedded in the SMBIOS Type 11 OEM string.
- Limine UI (menu.c/term.c/gterm.c) unmodified; mouse driver replaced by a no-op stub;
  volume keys navigate via ButtonsDxe (+ F1/F2 fallback in the input glue).
- Build: `src/build-a52sxq.sh`.

### R2 - KBL boot manager
- KBL's own store/slot logic integrated with the Limine menu (entries generated from the
  store instead of the static placeholder in `src/limine/limine.conf`).
- Slot enumeration, default slot, timeout, confirmation.
- Gate: menu navigates and lists the demo store in QEMU.

### R3 - Linux handoff
- Limine-derived arm64 handoff loads boot/vendor_boot/dtbo and jumps at EL1 with the ABL DTB.
- Gate: probe kernel and Alpine userspace boot in QEMU.

### R4 - Android slot
- `kbl-init` shim, ramdisk assembly, bootconfig.
- Gate: Android reaches the lock screen from a KBL slot in Cuttlefish, then on device.

### R5 - Store and recovery
- Store setup, atomic updates, TWRP KBL menu, per-OS wipe, flash-to-slot.
- Gate: create a slot, flash an OS, wipe one slot's data, boot it; other slot and recovery
  partition unaffected.

### R6 - Device bring-up and hardening
- Full matrix (2+ slots, recovery, normal TWRP, power-loss), fuzzing, docs, installer,
  signed release.

## 10. Risks

| Risk | Mitigation |
|---|---|
| Mu-Silicium a52sxq build does not boot in KBL configuration | start from its known-good configuration, change one thing at a time; QEMU first where possible |
| Limine handoff differs from Android's expectations (DTB, bootconfig, initrd placement) | keep ABL's DTB, test with probe kernel, then Cuttlefish |
| QHEE traps EL1 state set by UEFI | EL1-only rules, no EL2 access, reuse ABL handoff |
| userdata loss | typed confirmation, backup, stock-slot import |
| Brick | Odin stock restore path, never flash both partitions |
| Boot partition too small (96 MiB is generous here) | resource fallback |
| License mixing | per-component SPDX, keep GPL-2.0 and GPL-3.0 binaries separate |
