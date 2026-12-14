# Hardware test plan (A52s 5G)

## What can be tested now vs. later

| Stage | What | State |
|---|---|---|
| 1 | Bundled TWRP recovery (theme, KBL menu, flashing redirection) on the recovery partition | ready to flash |
| 2 | KBL UEFI in `boot` (KBL menu) | boot image built (70.5 MiB), not yet device-tested |
| 3 | KBL Store / booting an Android slot from KBL | needs userdata repurposed |

Stage 1 does not touch `boot`: normal Android still boots after flashing `recovery`.
Stage 2 overwrites `boot` only; `recovery` and `userdata` are untouched.
Stage 3 is the only one that changes userdata, and KBL asks for explicit
confirmation before it does.

## Artifacts (in `out/odin/`, gitignored)

```
twrp-recovery-a52sxq.tar.md5   # our TWRP with KBL menu + dark-gray theme
stock-recovery-a52sxq.tar.md5  # stock recovery for restoring
stock-boot-a52sxq.tar.md5      # stock boot.img for restoring
kbl-boot-a52sxq.tar.md5        # KBL UEFI boot image (70.5 MiB boot.img)
```

Odin: AP slot (never BL for these). Heimdall: flash the extracted image to the
matching partition (`--RECOVERY` or `--BOOT`).

TWRP-flashable zips (in `out/twrp-zips/`, gitignored):

```
kbl-boot-installer-a52sxq.zip      # backs up boot to /sdcard/KBL_tmp then flashes KBL to boot
twrp-recovery-installer-a52sxq.zip # flashes our TWRP to recovery
stock-recovery-restore-a52sxq.zip  # restores stock recovery
stock-boot-restore-a52sxq.zip      # restores stock boot
```

## Stage 1 - TWRP recovery

Flash `twrp-recovery-a52sxq.tar.md5` (AP slot), then boot to recovery (device
off, hold Volume Up + Power). Check:

- TWRP starts with the dark-gray theme.
- Advanced -> "KBL Menu" opens the terminal and runs `/system/bin/kbl-menu`.
- `/tmp/recovery.log` shows `[kbl-recovery]` lines. With encrypted stock
  userdata the init hook logs that it could not mount the store and leaves
  userdata to TWRP.
- Only `recovery` changed: `boot` and `userdata` are untouched.

Restore: `stock-recovery-a52sxq.tar.md5` (AP slot) or the full stock AP.

## Stage 2 - KBL UEFI in boot

The boot image is `kbl-boot-a52sxq.tar.md5` (96 MiB boot.img padded to the
partition size, with the Samsung `SEANDROIDENFORCE` trailer: BootShim +
SM7325_UEFI firmware with KblApp + Ext4/F2fs drivers + the 39 MiB TWRP resource
ramdisk). Content is ~70.5 MiB, padded to the 96 MiB partition.

First hardware attempt (2026-12-15, user report): the phone stayed on the
bootloader screen for a long time and then crashed, never reaching the KBL UI.
The boot image originally lacked the `SEANDROIDENFORCE` trailer and was not
padded to the partition size; both are now fixed. The remaining hang is most
likely platform bring-up (memory map / UFS / display) and needs on-device
iteration.

1. Back up the current boot partition from TWRP:
   ```bash
   dd if=/dev/block/by-name/boot of=/sdcard/boot-backup.img bs=1M
   ```
2. Flash `kbl-boot-a52sxq.tar.md5` (AP slot).
3. Reboot. Expected: the KBL UEFI menu appears.
4. Without a KBL Store it shows the empty menu ("no KBL Store found") - that is
   the expected result when userdata is kept as-is.
5. Restore with `stock-boot-a52sxq.tar.md5` (or your kernel's boot image) if
   needed. Recovery stays available for this even if Android does not boot.

Known bring-up risks (first hardware run): the UEFI firmware volume is placed at
`0xCE000000` by BootShim (no reserved-memory collision was found in the stock
DTB, but this is not a guarantee), and the SM7325 platform drivers were tuned
for other OEM devices of the same SoC family.

## Stage 3 - KBL Store

Setting up the store repurposes userdata. The menu can mount the existing
filesystem and create `OS/`/`DATA/` without formatting, but Android's data will
no longer be usable as stock data. The `stock` slot (stock kernel + real super)
can still boot Android afterwards.

### What the installer and recovery do

1. The TWRP installer backs up the current `boot` partition to
   `/sdcard/KBL_tmp/boot.img` (it never overwrites an existing backup) and then
   flashes the KBL boot image to `boot`. It does not require the KBL Store.
2. In recovery, the KBL menu sets up the store. If `/sdcard/KBL_tmp/boot.img`
   exists it is stashed in `/tmp` first (so a data wipe cannot destroy it), then
   imported into `OS/stock/boot.img`, tagged `kbl.super=stock` and given a
   `DATA/stock/data.img`. The stock Android entry then boots the stock kernel
   with the real `super` partition.

## Safety rules

- One partition at a time. Never flash `boot` and `recovery` in the same step.
- Verify the tar contents before flashing: `tar -tf file.tar.md5`, then
  `kblctl boot info boot.img`.
- The images are signed with an AVB **test key**, not Samsung's. With the
  bootloader unlocked and vbmeta disabled they are normally accepted; if Odin
  refuses, nothing changes.
- Battery above 50%, good USB cable, no interruptions.
- A failed recovery flash is recoverable: the phone still boots Android.
- A failed `boot` flash is recoverable through the recovery partition or
  Odin + stock firmware.
