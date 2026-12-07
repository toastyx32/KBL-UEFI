# Architecture

```
┌─────────────────────────────────────────────────────────────────────┐
│ ABL (Qualcomm UEFI, LinuxLoader.efi)                                  │
│   loads boot.img, ExitBootServices, jumps x0=DTB (arm64 boot proto)   │
└───────────────┬─────────────────────────────────────────────────────┘
                │
┌───────────────▼─────────────────────────────────────────────────────┐
│ BootShim + KBL EDK2 firmware  (our boot.img kernel payload)          │
│   BootShim: arm64 Image header, stash ABL DTB, jump into EDK2 FD      │
│   EDK2: Qualcomm platform drivers (UFS, display, touch, USB, PMIC)    │
│   KblApp: menu, store, slot validation, boot image handling           │
└───────────────┬─────────────────────────────────────────────────────┘
                │  Linux handoff (ExitBootServices, MMU off, x0=DTB)
┌───────────────▼─────────────────────────────────────────────────────┐
│ Target kernel + KBL shim ramdisk                                       │
│   kbl-init: loop-map super/data/metadata/vbmeta, by-name overrides    │
│   exec /init → Android first-stage init mounts logical partitions     │
└─────────────────────────────────────────────────────────────────────┘
```

## Components

| Component | Location | Language | Notes |
|---|---|---|---|
| KBL app | `kbl/KblPkg/Application/KblApp` | C / EDK2 | UEFI boot manager |
| Core model | `kbl/KblPkg/Library/KblCore` | C | slots, validation, logging |
| Boot image parser | `kbl/KblPkg/Library/KblBootImage` (planned) | C | v0–v4 |
| liblp parser | `kbl/KblPkg/Library/KblSuper` (planned) | C | metadata |
| Linux handoff | `kbl/KblPkg/Library/KblLinuxLoader` (planned) | C + asm | ABL-derived |
| Shim | `shim/kbl-init.c` | C | static initramfs init |
| Recovery plugin | `recovery/kbl-recovery-plugin` | C++ / TWRP | slots, wipe, flash |
| Host tools | `tools/kblctl` | Python | pack/unpack, store |

## Key invariants

1. **Single core in the UEFI stage.** No MP services, no PSCI CPU_ON/CPU_OFF.
2. **The DT passed to the next kernel is the DT ABL built**, unless an OS-specific overlay is
   required; it is never hand-constructed from scratch when the ABL DT is available.
3. **No UEFI runtime services after handoff.** Android kernels boot without them.
4. **KBL never writes `recovery`.** Host recovery is only read and chainloaded.
5. **Every slot is self-contained.** Kernel, modules, vendor_boot and super come from the same ROM.
6. **Metadata lives in images**, not in a sidecar file.
