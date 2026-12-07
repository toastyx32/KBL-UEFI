# recovery

KBL Recovery is a **TWRP fork** bundled inside the KBL boot image. It is a boot option in the KBL
menu, never written to the recovery partition.

```
recovery/
├── twrp/                    # submodule: our TWRP fork (added at build time)
└── kbl-recovery-plugin/     # our additions
```

## Boot options

| Entry | Source |
|---|---|
| KBL Recovery | bundled kernel + TWRP ramdisk (KBL resource) |
| Normal TWRP | `recovery.img` from the recovery partition, read-only, chainloaded |
| OS slot | the selected Android system |

The normal TWRP option is the escape hatch: flashing a normal custom ROM/recovery there removes
KBL, which is useful for recovery.

## Plugin features

- Slot list with sizes and default marker.
- Wipe one OS's `data.img` only.
- Flash an OS zip into a chosen slot (redirect TWRP's installer writes).
- Import stock Android (`super` + saved stock `boot.img`) as a slot.
- Backup/restore/fsck/resize images.
- Migrate stock `userdata` into KBL slots.

TWRP is built from the `a52sxq` device tree so touch, storage and decryption work.
