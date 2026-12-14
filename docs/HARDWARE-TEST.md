# Hardware test plan (A52s 5G)

## What can be tested now vs. later

| Stage | What | State |
|---|---|---|
| 1 | Bundled TWRP recovery (theme, KBL menu, flashing redirection) on the recovery partition | ready to flash |
| 2 | KBL UEFI in `boot` | **blocked**: the a52sxq EDK2 platform port / BootShim / KBL boot image do not exist yet |

Stage 1 does not touch `boot`: normal Android still boots after flashing `recovery`.
Stage 2 is the risky one.

## Stage 1 - TWRP recovery

Artifacts (in `out/odin/`, gitignored):

```
twrp-recovery-a52sxq.tar.md5    # our TWRP with KBL menu + dark-gray theme
stock-recovery-a52sxq.tar.md5   # stock recovery for restoring
```

Both are Samsung-style `.tar.md5` packages containing `recovery.img`.

Flash with Odin (AP slot, **not** BL) or with Heimdall on Linux:

```bash
heimdall flash --RECOVERY recovery.img
```

Then boot to recovery (device off, hold Volume Up + Power; on some builds the
key combo differs). Things to check:

- TWRP starts, dark-gray theme is visible.
- Advanced -> "KBL Menu" opens the terminal and runs `/system/bin/kbl-menu`.
- `/tmp/recovery.log` shows `[kbl-recovery]` lines from the init hook. With an
  encrypted stock userdata it should say it could not mount the store and
  leave userdata to TWRP.
- The `recovery` partition only: `boot` and `userdata` are untouched.

Restore:

```bash
# Odin: AP slot with stock-recovery-a52sxq.tar.md5
# Heimdall:
heimdall flash --RECOVERY recovery.img      # the stock image
```

Or flash the full stock AP firmware.

## Stage 2 - KBL UEFI (when the platform port exists)

Prerequisites: a working KBL boot image for a52sxq, the stock `boot.img`
backed up, and full stock firmware for restore.

1. Emulator gate first (no flashing before QEMU boots KBL on a52sxq-like setup).
2. Odin: flash the KBL boot image to the `boot` partition only.
3. Keep the stock boot image and the full firmware available.
4. Reboot; the KBL menu should appear.
5. Set up the KBL Store from KBL Recovery (explicit `WIPE`), or leave userdata
   untouched and just look at the UI.

### Boot-only install (the intended workflow)

`recovery` is left alone: KBL never writes it, and a boot-only flash means
TWRP (or any recovery) is still there to reflash your kernel afterwards.

Restore package (in `out/odin/`, gitignored):

```
stock-boot-a52sxq.tar.md5   # stock boot.img
```

Before flashing anything, back up the **current** boot partition from TWRP:

```bash
dd if=/dev/block/by-name/boot of=/sdcard/boot-backup.img bs=1M
# restore later:
dd if=/sdcard/boot-backup.img of=/dev/block/by-name/boot bs=1M
```

Odin restore: AP slot with `stock-boot-a52sxq.tar.md5` (or your kernel's own
boot image). Because `recovery` is untouched, you can always boot TWRP to
reflash boot even if Android no longer boots.

**Blocker:** the KBL boot image for a52sxq does not exist yet - it needs the
a52sxq EDK2 platform port (edk2-msm SM7325 base), BootShim and the KBL firmware
volume. Until then there is nothing to flash into `boot`.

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
  `kblctl boot info recovery.img`.
- The recovery image is signed with an AVB **test key**, not Samsung's. With the
  bootloader unlocked and vbmeta disabled it is normally accepted; if Odin
  refuses, nothing changes.
- Battery above 50%, good USB cable, no interruptions.
- A failed recovery flash is recoverable: the phone still boots Android.
- A failed `boot` flash is not: you need Odin + stock firmware to recover.
