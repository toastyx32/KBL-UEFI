# KBL-UEFI Master Plan

**KernelBootloader-UEFI** — a UEFI third-stage bootloader for Android multi-boot that lives in
`boot.img` and keeps all operating systems and per-OS data images on the existing `userdata`
partition, without repartitioning the device.

- Status: planning / scaffold
- Target device (first): Samsung Galaxy A52s 5G (`a52sxq`, Snapdragon 778G / SM7325)
- Additional devices: later, after `a52sxq` works. Gunyah-based platforms are out of scope by project rule.
- Boot image headers: v2, v3, v4 supported by the tools; **v3 is the first target** (A52s uses v3).

---

## 0. The hard truth this design is built around

On Qualcomm, the Android bootloader (ABL) is itself a UEFI application (`LinuxLoader.efi`), but when it
boots `boot.img` it does **not** hand the "kernel" to UEFI `LoadImage()`. It parses the Android boot
image, copies kernel/ramdisk/DTB into fixed physical addresses, calls
`ShutdownUefiBootServices()`, disables MMU/caches/interrupts, and jumps to the kernel entry with
`x0 = DTB` (the arm64 Linux boot protocol).

Public ABL source: <https://gitlab.com/Codeaurora/abl_tianocore_edk2/-/blob/uefi.lnx.6.4.9.r1-rel/QcomModulePkg/Library/BootLib/BootLinux.c>
Analysis: <https://blog.inoki.cc/2024/04/20/android-bootloader-analysis-abl-3-en/>

A bare `.efi` placed in the kernel slot therefore gets **no UEFI services**. The proven answer is to
ship a small complete UEFI platform in `boot.img`:

**BootShim (arm64 entry shim with a Linux-Image-compatible header) + EDK2 firmware volume.**

This is exactly how the [edk2-msm / Renegade Project](https://github.com/edk2-porting/edk2-msm)
multiboots Android, mainline Linux and Windows on Snapdragon phones, and how
[EFIDroid](https://github.com/efidroid) and [lk2nd](https://github.com/msm8916-mainline/lk2nd) work in
spirit. KBL-UEFI adds its own boot manager, store format, Android handoff shim and bundled recovery on
top.

From the user's perspective KBL still "lives in `boot.img` in place of the Android kernel". Internally
it is a self-contained UEFI environment that chain-boots the selected OS kernel.

---

## 1. Scope and decisions

| Decision | Value |
|---|---|
| First target | Galaxy A52s 5G (`a52sxq`), Qualcomm SM7325 |
| Later targets | Other Qualcomm UEFI devices with an EDK2 platform port |
| Excluded | Gunyah-based platforms (verify A52s at M0; retarget if it is Gunyah) |
| Boot headers | v2/v3/v4; v3 first |
| Stock Android | Kept as a KBL boot entry ("Stock") |
| Encryption | Phase 2: per-OS encrypted data images with user passwords |
| Recovery | KBL Recovery (TWRP fork) bundled in `boot.img`; user's normal recovery chainloadable and never overwritten |
| Repartitioning | Never. Writes limited to `boot`/`init_boot` and `userdata` |

**Destructive operation warning:** taking over `userdata` destroys the stock Android data. The
installer must require explicit confirmation and offer a full backup/stock-slot import.

---

## 2. Boot chain

```
PBL (mask ROM)
  └─ XBL / UEFI firmware (EDK2, Qualcomm)
       └─ ABL = LinuxLoader.efi (UEFI app)
            └─ loads boot.img  →  BootShim + KBL EDK2 firmware
                 └─ KBL App (UEFI menu)
                      ├─ OS slot       → target Android kernel + KBL shim ramdisk
                      │                    └─ Android init (system from OS super.img)
                      ├─ Stock Android → stock boot.img + stock super
                      ├─ KBL Recovery  → bundled kernel + TWRP fork ramdisk
                      ├─ Normal TWRP   → recovery.img from recovery partition (read-only)
                      └─ UEFI Shell
```

**CPU policy:** the KBL UEFI stage runs on the boot CPU only. It must never call PSCI
`CPU_ON`/`CPU_OFF` or EDK2 MP services. Secondary CPUs stay as ABL left them; each target kernel
performs its own bring-up. The arm64 boot protocol explicitly says `psci`-method CPUs "should remain
outside of the kernel" and the kernel issues `CPU_ON`:
<https://www.kernel.org/doc/html/latest/arch/arm64/booting.html>

The bundled recovery kernel is a normal Linux kernel and does bring up all cores.

**Hypervisor:** on the A52s, QHEE owns EL2 and KBL runs at EL1. KBL must never touch EL2
state, the `hyp` partition or the hypervisor's reserved memory, and must not copy Renegade's
EL2 setup path. The OS's `hyp_core_ctl` driver reserves CPUs for the hypervisor; KBL leaves
all CPU power state alone. Full policy: `docs/DEVICE-a52sxq.md`.

---

## 3. Repository layout

```
kbl-uefi/
├── docs/                       # PLAN, ARCHITECTURE, KBL-STORE, DEVICE, TESTING, LICENSING
├── kbl/KblPkg/                 # our EDK2 package (KblApp + libraries)
├── shim/                       # kbl-init: initramfs shim that maps OS images
├── recovery/kbl-recovery-plugin/ # TWRP fork additions (slot manager, wipe, flash-to-slot)
├── tools/kblctl/               # host CLI (slot create/list, boot img pack/unpack, store inspect)
├── tests/                      # unit + QEMU + Cuttlefish + device checklists
├── configs/                    # per-device configuration
├── edk2/                       # submodule (added at build time)
└── edk2-msm/                   # submodule/fork (added at build time)
```

The first build step is `git submodule add` for EDK2 and edk2-msm. The scaffold keeps them out so the
repo is small; `docs/TESTING.md` lists the exact commands.

---

## 4. KBL Store format

`userdata` is formatted as **ext4** (label `KBLSTORE`) for v1: readable in UEFI via EDK2 `Ext4Pkg`
(BSD) and writable from the recovery kernel. f2fs is optional via EfiFs (read-only, GPLv3+):
<https://github.com/pbatard/EfiFs>

```
userdata (ext4, LABEL=KBLSTORE)
├── OS/
│   └── <slot-id>/              # e.g. "lineage-21"
│       ├── boot.img
│       ├── vendor_boot.img
│       ├── dtbo.img
│       ├── super.img           # liblp metadata: system, vendor, product, ...
│       ├── vbmeta.img          # optional
│       ├── init_boot.img       # v4 devices only
│       └── recovery.img        # optional saved TWRP
└── DATA/
    └── <slot-id>/
        ├── data.img            # /data for this OS
        ├── metadata.img        # optional /metadata
        └── cache.img           # optional
```

### Metadata lives inside the images

| Data | Location |
|---|---|
| Partition names/offsets/groups | liblp metadata at the head of `super.img` |
| Kernel/ramdisk/cmdline/version | Android boot image header |
| Data image identity | ext4/f2fs label + UUID in the filesystem superblock |
| Slot display name | `OS/<slot-id>/` directory name, optional ext4 xattr |
| Boot counters/default slot | UEFI variables |
| Integrity | SHA-256 xattr / manifest inside the `super.img` `kbl` partition |

No sidecar metadata file is required to boot Android.

### Update rules

- New OS image set: write `OS/<slot>.new/`, fsync, rename over the old directory, keep `.old` until a
  successful boot.
- Data images are updated in place by their OS; recovery snapshots them.
- Capacity: `kblctl` reports usage, supports sparse data images, and refuses to create a slot that
  would leave less than a 2 GB safety margin.

---

## 5. KBL App (UEFI)

| Module | Responsibility |
|---|---|
| `KblStore` | mount store, enumerate/validate `OS/` and `DATA/` |
| `KblBootImage` | boot header v0–v4, kernel/ramdisk/cmdline, sparse decode |
| `KblSuper` | liblp metadata read/validate, slot number |
| `KblCpio` | initramfs assembly, compression detection |
| `KblLinuxLoader` | arm64 handoff (ABL-derived) |
| `KblUi` | touch menu, volume/power fallback, timeout, logs |
| `KblHandoff` | DTB selection, cmdline/bootconfig merge, memory placement |

Settings: UEFI variables (`KBL_DEFAULT_SLOT`, `KBL_TIMEOUT`, `KBL_BOOT_COUNT`, `KBL_LAST_ERROR`),
falling back to store xattrs.

Menu:

```
> Boot OS slot ...
  Stock Android
  KBL Recovery (TWRP fork)
  Normal TWRP (recovery partition)
  UEFI Shell
```

Autoboot after 10 s; hold volume-down to stop; failed boots fall back to KBL Recovery after N attempts.

---

## 6. Linux handoff

Reference: ABL `BootLinux.c` plus the arm64 boot protocol
(<https://www.kernel.org/doc/html/latest/arch/arm64/booting.html>).

1. Load kernel, ramdisk and DTB into UEFI-allocated pages; kernel 2 MB aligned; initrd inside the
   required 1 GB aligned / 32 GB window.
2. DTB: default is the DTB ABL passed to KBL (stashed by BootShim and exposed through an EFI config
   table), which already has the correct memory map. Add `/chosen` `linux,initrd-start/end`,
   `bootargs`, and `/memreserve/` for the DTB and anything the kernel must not clobber. Apply an
   OS-specific `dtbo.img` with `libufdt` only if required.
3. `x0 = DTB`, `x1..x3 = 0`.
4. DAIF masked, MMU off, D-cache off, I-cache invalidated, kernel/ramdisk/DTB cleaned to PoC.
5. Detect `CurrentEL`; mirror ABL's exception-level behaviour (EL1 or EL2; all CPUs same EL).
6. Do not touch PSCI. Leave GIC re-initializable. Ensure `CNTFRQ` and consistent `CNTVOFF`.
7. `ExitBootServices`, then jump. No UEFI runtime services for Android.
8. Never enable secondary CPUs.

---

## 7. Android integration (`kbl-init` shim)

KBL does not mount Android's system partitions. It maps the OS's block devices and lets Android's
first-stage init do the rest (the DualBootPatcher/MultiROM ramdisk-patching idea, done minimally).

`kbl-init` is a small static binary in the concatenated initramfs, selected with
`rdinit=/kbl-init`. It:

1. loads `loop.ko`/dm modules from the vendor ramdisk if needed (matching kernel),
2. opens the raw `userdata` block device,
3. sets up loop devices for `super.img`, `data.img`, `metadata.img`, `vbmeta.img`,
4. creates `/dev/block/by-name/*` overrides (or a private path referenced by patched fstab),
5. `exec /init` with the original environment.

Then Android's own init reads liblp metadata from `super`, creates dm-linear devices for
`system`/`vendor`/`product`, mounts `/data` from our loop device, and `/metadata` from the per-OS
metadata image.

Details:

- **Fstab:** v1 patches the first-stage fstab to drop `forceencrypt`, `metadata_encryption`,
  `keydirectory` and `verify` (or points entries at KBL devices).
- **Slot suffix:** read from liblp metadata and pass `androidboot.slot_suffix`.
- **dm-verity:** v1 disables it for secondary slots; v2 maps the OS's own `vbmeta.img` and passes its
  digest so per-OS verification works.
- **Encryption:** stock `/data` is FBE + metadata-encrypted with TEE/Keymaster-wrapped keys
  (<https://source.android.com/docs/security/features/encryption/file-based>,
  <https://source.android.com/docs/security/encryption/metadata>). v1 slots are unencrypted;
  v2 adds per-OS `metadata.img` and user-password encryption once unencrypted boot is reliable.
- **SELinux:** `restorecon` in recovery or let each OS format its own data on first boot.
- **Bootconfig:** Android 12+ parameters live in `vendor_boot`
  (<https://source.android.com/docs/core/architecture/bootloader/implementing-bootconfig>); KBL must
  pass them, not just the cmdline.
- **init_boot:** v4 devices keep the generic ramdisk there
  (<https://source.android.com/docs/core/architecture/partitions/generic-boot>); v3 (A52s) keeps it in
  `boot`.
- **/data fstab:** the first-stage fstab in `vendor_boot` only covers `system`/`vendor`/`product`.
  The `/data` and `/metadata` entries live in the OS vendor image (and recovery fstab), so
  redirecting `/data` means either mapping the `userdata` by-name device to the slot image (no fstab
  change, keeps encryption expectations) or patching the vendor fstab at slot import. See
  `docs/DEVICE-a52sxq.md`.
- **GKI match:** each slot stores its complete kernel + vendor_boot + vendor_dlkm set. Never mix
  kernels and modules across ROMs (no KMI ABI stability guarantee).

Ramdisk assembly follows the vendor_boot rules: same compression for vendor and generic ramdisk, no
padding between them, generic ramdisk last
(<https://source.android.com/docs/core/architecture/partitions/vendor-boot-partitions>).

---

## 8. Recovery

- **KBL Recovery**: TWRP fork + bundled kernel/ramdisk stored as a KBL resource in the boot/init_boot
  ramdisk. It is a menu option, never written to the recovery partition.
- **Normal TWRP**: chainloaded read-only from `recovery.img` (or a saved image). Flashing a normal
  custom ROM/recovery remains the documented escape hatch that removes KBL.
- TWRP changes: KBL main menu (slot list, sizes, default), wipe one OS data image, flash OS zip to a
  chosen slot, import stock, backup/restore/fsck/resize, migrate userdata.
- Built from the device's TWRP tree so touch, storage and decryption work.
- TWRP source: <https://github.com/TeamWin/android_bootable_recovery> (Apache-2.0 + GPLv3 mix).

---

## 9. Packing into `boot.img`

`boot header | KBL kernel payload (BootShim + EDK2 FD) | KBL resource ramdisk | dtb`

- Resources: TWRP kernel/ramdisk, fonts, config, minimal slot tools, SHA-256 manifest.
- BootShim stashes the ABL DTB; KBL reads `/chosen` `linux,initrd-start/end` to find the resource
  archive.
- For v4/init_boot devices, place resources in whichever ramdisk ABL actually passes, or embed in
  the EDK2 FD.
- **Capacity gate:** boot partitions are often 64 MB. If it does not fit: strip TWRP, compress,
  keep the UEFI slot manager as guaranteed recovery, load full TWRP from userdata when available.

Install (Samsung: Odin/Heimdall in download mode; no fastboot assumption):

```bash
# Qualcomm fastboot-capable devices (later targets)
fastboot flash boot_a boot.img
# A52sxq (Samsung, download mode)
# build a tar.md5 for Odin, or use heimdall flash --BOOT boot.img
```

Uninstall: restore the stock boot image and reformat userdata.

---

## 10. Build

Host tools: EDK2 BaseTools, `gcc-aarch64-linux-gnu`, `uuid-dev`, `nasm`, `dtc`, Python 3, QEMU
(aarch64 + x86_64), `qemu-efi-aarch64`, `ovmf`.

```bash
source edk2/edksetup.sh
export GCC_AARCH64_PREFIX=aarch64-linux-gnu-
build -a AARCH64 -t GCC5 -b RELEASE -p kbl/KblPkg/KblPkg.dsc
tools/kblctl pack-boot --device a52sxq --fd out/FV/KBL_EFI.fd --resources out/resources.cpio.lz4 -o out/boot.img
```

CI: host unit tests, AArch64 EDK2 build, QEMU aarch64 TCG smoke test, QEMU x86_64 KVM logic test,
`kblctl` tests. TWRP builds run on a self-hosted/ARM runner.

---

## 11. Testing

The host is x86_64, so **KVM accelerates x86_64 guests only**; an AArch64 guest runs under TCG here.

| Level | Target | Proves |
|---|---|---|
| L0 | host unit tests, ASan/UBSan | boot image, liblp, sparse, cpio, GPT parsers |
| L1 | QEMU x86_64 + OVMF + KVM | UI, slot logic, shim logic at native speed |
| L2 | QEMU aarch64 + AAVMF + TCG | real AArch64 EDK2 app, EL/cache code |
| L3 | U-Boot as ABL simulator | BootShim "loaded as kernel" entry path |
| L4 | Cuttlefish (x86_64, KVM) | Android init/fstab/shim against a real userland |
| L5 | A52sxq device | UFS, display, touch, PSCI, EL, real bootloader |

Device testing procedure:

1. Back up boot/init_boot/vendor_boot/dtbo/vbmeta/recovery and userdata.
2. Unlock bootloader (OEM unlocking + download mode), verify KG state.
3. Never flash both slots; keep a stock image for Odin restore.
4. First boot KBL with a test kernel, not Android.
5. Then boot Android with `userdata` untouched (read-only store on a test image), then migrate.

---

## 12. Milestones

### M0 — Feasibility gate (A52sxq)
1. Confirm bootloader unlock policy, KG state, download mode, Odin/Heimdall availability.
   *Unlocked + Knox tripped confirmed by user; KG state pending.*
2. Confirm the platform's hypervisor is not Gunyah (project exclusion). *Confirmed by user:
   QHEE. KBL runs at EL1.*
3. Dump partitions; confirm boot header v3, boot partition size, A/B layout. *v3 and sizes
   confirmed from the AP firmware; no A/B; GPT dump still needed for `userdata`.*
4. Determine whether EDK2 can be brought up on this Samsung/Qualcomm bootloader at all.
   *(edk2-msm historically warns against Samsung ports; this is the biggest risk.)*
5. Verify an unbrick path (Odin full stock firmware) before any write.
6. **Gate:** KBL boots in the emulator (QEMU/Cuttlefish) and a UEFI payload boots from
   `boot` on the device only after that.

### M1 — Repo and tooling
7. Repo, licenses, submodules, CI.
8. `kblctl` skeleton: boot image pack/unpack, store inspect/create, GPT list.
9. QEMU L0–L2 harness with a golden test image.
10. **Gate:** CI builds the AArch64 KBL app and boots it in QEMU.

### M2 — KBL app MVP
11. Store enumeration and validation.
12. Boot image v2/v3/v4 parsing; liblp parsing.
13. UI with slot list, default slot, timeout.
14. Linux handoff with a test kernel.
15. **Gate:** QEMU aarch64 boots busybox Linux from a KBL slot.

### M3 — Android handoff
16. `kbl-init` shim (loop mapping, by-name overrides, fstab patching, `exec /init`).
17. Ramdisk assembly and bootconfig.
18. Cuttlefish test, then one Android slot on device.
19. **Gate:** Android reaches the lock screen from a KBL slot, nothing flashed yet.

### M4 — Store and recovery
20. Store spec, integrity, atomic updates.
21. TWRP fork: KBL menu, per-OS wipe, flash-to-slot, import stock.
22. Bundle KBL Recovery; Normal TWRP chainload.
23. **Gate:** from KBL Recovery: create slot, flash OS, wipe one slot's data, boot it; other slot and
    recovery partition unaffected.

### M5 — Device bring-up and flashing
24. Display/touch/keys/charging/watchdog.
25. Flash `boot` only after the full backup; keep a stock restore path.
26. Matrix: 2+ OS slots, KBL Recovery, Normal TWRP, UEFI Shell, power-loss tests.
27. **Gate:** stable for a week; uninstall restores stock.

### M6 — Hardening and release
28. Fuzzing, error recovery, logs, docs, installer, signed release, credits.

---

## 13. Caveats and workarounds

| # | Caveat | Workaround |
|---|---|---|
| 1 | A `.efi` in the kernel slot gets no UEFI services | BootShim + EDK2 platform (edk2-msm) |
| 2 | BootShim must look like an arm64 kernel | keep the arm64 Image header; test before flashing |
| 3 | AVB may reject the new boot image | unlock; disable verity/verification in vbmeta; flash boot |
| 4 | Samsung has no fastboot (`fastboot boot` unavailable) | Odin/Heimdall download mode; full stock restore path; never flash blindly |
| 5 | Boot partition size limit | compress, strip, resource fallback, minimal UEFI recovery |
| 6 | v4/init_boot moves the ramdisk | detect at runtime; place resources where ABL passes them |
| 7 | Wrong exception level | detect `CurrentEL`; mirror ABL; test EL1/EL2 in QEMU |
| 8 | UEFI starts secondary cores | never use MP services/PSCI; BSP only |
| 9 | PSCI/DTB mismatch | pass the ABL DTB unchanged |
| 10 | Cache/MMU state | clean to PoC, invalidate I-cache, disable MMU/D-cache, mask DAIF |
| 11 | Initrd placement window | follow the 1 GB/32 GB rule |
| 12 | Missing `/chosen` initrd | write `linux,initrd-start/end` |
| 13 | Stock userdata is encrypted | full wipe/format as KBL Store (explicit consent) |
| 14 | UEFI filesystem drivers are read-only | writes from recovery kernel; settings in UEFI vars |
| 15 | ext4 feature incompatibility | pin mkfs options, test matrix |
| 16 | loop/dm may be modules | load matching modules from the vendor ramdisk |
| 17 | Android fstab expects stock devices | by-name overrides or patched fstab |
| 18 | Metadata encryption is TEE-wrapped | v1 unencrypted; v2 per-OS metadata; TWRP decrypt |
| 19 | dm-verity/AVB mismatch | v1 disable; v2 per-OS vbmeta |
| 20 | GKI/vendor module mismatch | store the complete set per slot |
| 21 | Bootconfig ignored | pass bootconfig correctly |
| 22 | Ramdisk compression mismatch | same format, generic last, no padding |
| 23 | SELinux denials | restorecon, fresh per-OS data |
| 24 | TWRP needs device kernel/modules | use the device TWRP tree |
| 25 | Recovery-as-boot devices | store TWRP as `recovery.img` in the slot and chainload |
| 26 | Charging/watchdog | PMIC driver, short timeout, watchdog handling |
| 27 | ARM KVM unavailable on x86_64 | KVM for x86_64 tests; TCG for ARM; ARM CI for native KVM |
| 28 | QEMU cannot model Qualcomm hardware | layered tests; device is the final oracle |
| 29 | License mixing | per-component SPDX, no GPLv2-only + GPLv3 static link |
| 30 | Proprietary firmware | build against the user's device firmware; ship only open parts |

---

## 14. Reuse and licensing

| Project | Reuse | License |
|---|---|---|
| edk2-msm / Renegade | Qualcomm EDK2 platform, BootShim integration | BSD-2-Clause + GPLv2 drivers |
| EDK2 | UEFI core, ArmPkg | BSD-2-Clause-Patent |
| Qualcomm ABL (CodeAurora) | Linux handoff, boot image/cmdline/DTB logic | BSD-3-Clause headers |
| EFIDroid | UEFI-on-LK architecture, libboot | Apache-2.0 / mixed |
| MultiROM | second-stage design, TWRP multiboot | GPLv2 |
| DualBootPatcher | ramdisk patching strategy | GPLv3 |
| lk2nd | second-stage-in-boot-image technique | BSD-3-Clause |
| TWRP | recovery base | Apache-2.0 + GPLv3 mix |
| EfiFs | ext4/f2fs UEFI drivers (optional) | GPL-3.0-or-later |
| AOSP mkbootimg/avbtool/liblp/libsparse | tooling and formats | Apache-2.0 |

Recommended: top-level GPL-3.0-or-later for the KBL UEFI app if EfiFs is linked; BSD-2-Clause-Patent
for EDK2-style glue; GPL-2.0 for kernel/TWRP-derived pieces; Apache-2.0 for tools. Keep GPLv2-only and
GPLv3 binaries separate. Per-file SPDX headers; full corresponding source.

---

## 15. Risks and gates

| Risk | Mitigation |
|---|---|
| A52s/Samsung bootloader cannot run EDK2 payload | M0 gate; retarget or use the Linux-stub fallback |
| Gunyah platform | M0 check; project exclusion |
| Android handoff hangs | QEMU/Cuttlefish first; EL/cache checklist; serial logs |
| userdata loss | typed confirmation, backup, stock slot import |
| Boot partition too small | resource fallback |
| Recovery kernel incompatible | device TWRP tree, QEMU test |
| Brick | Odin stock restore verified, never flash both slots |

---

## 16. Open questions

1. Exact region variant of the A52s (SM-A528B family) and its bootloader unlock behaviour.
2. ~~Is the A52s platform Gunyah-based?~~ **Answered: QHEE, not Gunyah (user). KBL runs at EL1.**
3. Which TWRP/device tree is the recovery baseline for a52sxq?
4. Desired Android versions for the first guest slots.
5. Whether to migrate stock Android into a KBL slot automatically during install.
