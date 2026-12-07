# KBL EDK2 package

`KblPkg` contains the UEFI application that runs inside the KBL firmware environment
(BootShim + EDK2 on Qualcomm).

```
KblPkg/
├── Application/KblApp/       # the boot manager application
├── Include/Library/          # public library headers
└── Library/KblCore/          # slot model, validation, version info
```

Planned libraries (see `docs/PLAN.md`):

- `KblBootImage` - Android boot image v0-v4
- `KblSuper` - liblp metadata
- `KblSparse` - Android sparse images
- `KblCpio` - initramfs assembly
- `KblStore` - OS/ and DATA/ enumeration
- `KblLinuxLoader` - arm64 handoff

Invariants: single-core UEFI stage, no PSCI CPU_ON/CPU_OFF, no UEFI runtime services after
handoff, never write the recovery partition.
