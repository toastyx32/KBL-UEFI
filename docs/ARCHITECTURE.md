# Architecture

```
┌──────────────────────────────────────────────────────────────────────────┐
│ ABL (Qualcomm UEFI, LinuxLoader.efi)                                       │
│   loads boot.img, ExitBootServices, jumps x0=DTB (arm64 boot protocol)     │
└───────────────────────────────┬──────────────────────────────────────────┘
                                │
┌───────────────────────────────▼──────────────────────────────────────────┐
│ BootShim + Mu-Silicium UEFI firmware  (our boot.img "kernel")             │
│   BootShim: arm64 Image header, stash ABL DTB, jump into the firmware FD  │
│   Mu-Silicium: SM7325/a52sxq platform drivers (UFS, display, USB, PMIC,    │
│                buttons, GOP, ...)                                         │
└───────────────────────────────┬──────────────────────────────────────────┘
                                │ DXE / BDS
┌───────────────────────────────▼──────────────────────────────────────────┐
│ KBL boot manager  (Limine BOOTAA64.EFI, unmodified UI)                    │
│   Runs as the default FV boot option (PcdShellFile slot), config from    │
│   the SMBIOS Type 11 OEM string. Menu: slots, Stock Android, KBL         │
│   Recovery, Normal TWRP, UEFI Shell.                                     │
└───────────────────────────────┬──────────────────────────────────────────┘
                                │ Linux handoff (ExitBootServices, MMU off, x0=DTB)
┌───────────────────────────────▼──────────────────────────────────────────┐
│ Target kernel + KBL shim ramdisk                                          │
│   kbl-init: loop-map super/data/metadata/vbmeta, by-name overrides         │
│   exec /init → Android first-stage init mounts logical partitions         │
└──────────────────────────────────────────────────────────────────────────┘
```

KBL runs at **EL1** on the A52s: QHEE owns EL2. Nothing in this stack writes EL2
registers, the `hyp` partition or the hypervisor's reserved memory.

## Layers

| Layer | Source | Location | Role |
|---|---|---|---|
| UEFI platform | Mu-Silicium (Project Silicium) | `external/Mu-Silicium` | SM7325/a52sxq hardware init, DXE, BDS, drivers |
| UI + handoff | Limine (Mintsuki and contributors), unmodified UI | `external/limine` | boot manager menu, terminal/gterm, input, Linux/EFI protocol loaders |
| KBL logic | this project | `src/` (rebuilt) | store, slots, boot image handling, Android handoff, recovery resources |
| Android integration | this project | `shim/` | `kbl-init`, maps a slot's images before Android's init |
| Recovery | this project + TWRP | `recovery/kbl-recovery-plugin` | slot menu, per-OS wipe, flash redirection |
| Host tools | this project | `tools/kblctl` | boot image pack/unpack, installer, store inspection |
| Tests | this project | `tests/` | unit tests, device checklists |

Both upstream projects are git submodules. KBL changes them only through patches kept in
`src/` (or `platform/` when they are platform configuration), so upstream trees stay pristine and
re-clonable.

## Boot flow

1. **ABL** parses `boot.img`, copies the "kernel" and ramdisk, shuts down UEFI boot services and
   jumps to the arm64 Image entry with `x0 = DTB`.
2. **BootShim** provides that Image header, copies the Mu-Silicium firmware volume to its
   fixed load address (`0x9FD00000`, 2 MiB on a52sxq), and branches into it.
3. **Mu-Silicium** initializes the SM7325 platform (`KodiakPkg` plus the a52sxq memory map and
   prebuilt Qualcomm drivers) and enters DXE/BDS.
4. **KBL** is Limine's `BOOTAA64.EFI`, placed in the firmware volume in the `PcdShellFile`
   slot so BDS runs it as the default FV boot option. Its config comes from the SMBIOS
   Type 11 OEM string (the A52s has no ESP); only `timeout: no` and `term_font_scale: 2`
   are set, everything else is Limine's desktop default look. There is no mouse driver.
   Volume keys navigate through Mu-Silicium's `ButtonsDxe`.
5. **Target kernel** starts with ABL's DTB (plus KBL's `/chosen` edits), the KBL ramdisk, and
   `kbl-init` as `rdinit`. `kbl-init` maps the slot's images and execs Android's `/init`.

## KBL Store

`userdata` holds `OS/<slot>/` (bootable images) and `DATA/<slot>/` (per-OS data images).
Metadata lives inside the images; there is no sidecar file. See [`KBL-STORE.md`](KBL-STORE.md).

## Recovery

KBL Recovery (a TWRP 12.1 fork) is bundled as a resource and booted from the KBL menu; it is
never written to the `recovery` partition. Normal TWRP on `recovery` is chainloaded read-only.
Flash redirection in recovery uses by-name bind mounts plus a fail-closed `LD_PRELOAD` guard, so
TWRP writes land in a KBL slot instead of real partitions. See
[`RECOVERY-BUILD.md`](RECOVERY-BUILD.md).

## Key invariants

1. **Single core in the UEFI stage.** No MP services, no PSCI `CPU_ON`/`CPU_OFF`.
2. **EL1 only on the A52s.** Never touch EL2 state, the `hyp` partition or HYP_CMA memory.
3. **The DT passed to the next kernel is the DT ABL built**, plus `/chosen` edits; never
   hand-construct it from scratch when the ABL DT is available.
4. **No UEFI runtime services after handoff.** Android kernels boot without them.
5. **KBL never writes `recovery`.** It is only read and chainloaded.
6. **Every slot is self-contained.** Kernel, modules, vendor_boot and super come from the same
   ROM.
7. **Metadata lives in images**, not in a sidecar file.
8. **Emulator first.** No device flashing until a change works in QEMU/Cuttlefish.
