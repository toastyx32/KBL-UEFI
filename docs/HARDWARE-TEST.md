# Hardware test plan (A52s 5G)

## What can be tested now vs. later

| Stage | What | State |
|---|---|---|
| 1 | Bundled TWRP recovery (theme, KBL menu, flashing redirection) on the recovery partition | ready to flash |
| 2 | KBL UEFI in `boot` (Visor menu in Mu-Silicium) | built, awaiting hardware test |
| 3 | KBL Store / booting an Android slot from KBL | needs userdata repurposed |

Stage 1 does not touch `boot`: normal Android still boots after flashing `recovery`.
Stage 2 overwrites `boot` only; `recovery` and `userdata` are untouched.
Stage 3 is the only one that changes userdata, and KBL asks for explicit confirmation first.

The history of the UEFI boot attempts is in [`FINDINGS.md`](FINDINGS.md#12-hardware-test-log).

## Artifacts (gitignored, under `out/`)

TWRP-flashable zips (`out/twrp-zips/`):

```
twrp-recovery-installer-a52sxq.zip # flashes our TWRP to recovery
stock-recovery-restore-a52sxq.zip  # restores stock recovery
stock-boot-restore-a52sxq.zip      # restores stock boot
```

Odin tars (`out/odin/`):

```
twrp-recovery-a52sxq.tar.md5   # our TWRP with KBL menu + dark-gray theme
stock-recovery-a52sxq.tar.md5  # stock recovery for restoring
stock-boot-a52sxq.tar.md5      # stock boot.img for restoring
```

Odin: AP slot (never BL for these). Heimdall: flash the extracted image to the matching
partition (`--RECOVERY` or `--BOOT`).

## Stage 1 - TWRP recovery

Flash `twrp-recovery-a52sxq.tar.md5` (AP slot), then boot to recovery (device off, hold
Volume Up + Power). Check:

- TWRP starts with the dark-gray theme.
- Advanced -> "KBL Menu" opens the terminal and runs `/system/bin/kbl-menu`.
- `/tmp/recovery.log` shows `[kbl-recovery]` lines. With encrypted stock userdata the init
  hook logs that it could not mount the store and leaves userdata to TWRP.
- Only `recovery` changed: `boot` and `userdata` are untouched.

Restore: `stock-recovery-a52sxq.tar.md5` (AP slot) or the full stock AP.

## Stage 2 - UEFI in `boot` (Visor in Mu-Silicium)

Current build: `out/boot-a52sxq-visor.img` (Mu-Silicium header-v1 image; Visor runs as the
default FV boot option and is launched directly from `PlatformBootManagerAfterConsole`; its
config is embedded because there is no ESP; no mouse). Flash
`out/twrp-zips/kbl-visor-installer-a52sxq.zip` from TWRP (it backs up `boot` to
`/sdcard/KBL_tmp/boot.img` first) or the raw image via Odin/Heimdall to `boot`.

Expected: Mu-Silicium boots, then Visor shows a vertical list (Android A, Android B,
KBL Recovery, UEFI Shell) using the full portrait screen, with Power Off / Reboot buttons
under it and a `VOL: Select   POWER: Boot` hint. Volume Up/Down should move the selection
(entries, then the buttons); Power opens a No/Yes confirmation (default No) before booting,
powering off or rebooting. The Android placeholder entries will fail to load, which is
expected. Choosing **KBL Recovery** (confirm Yes) should start the bundled TWRP recovery
from the boot ramdisk - it does not touch `recovery`, `userdata` or `super`.

History: the first UEFI attempts hung on the bootloader screen (see
[`FINDINGS.md`](FINDINGS.md#12-hardware-test-log)). Mu-Silicium then booted and Limine appeared;
Limine was replaced by Visor because its terminal grid could not be scaled comfortably on a
portrait phone. The 1080x2400 Visor layout was verified in QEMU before flashing.

Earlier attempts with the first (edk2-msm) implementation stayed on the bootloader screen;
see [`FINDINGS.md`](FINDINGS.md#12-hardware-test-log).

## Stage 3 - KBL Store

Setting up the store repurposes userdata. The menu can mount the existing filesystem and
create `OS/`/`DATA/` without formatting, but Android's data will no longer be usable as stock
data. The `stock` slot (stock kernel + real super) can still boot Android afterwards.

What the installer and recovery do:

1. The TWRP installer backs up the current `boot` partition to
   `/sdcard/KBL_tmp/boot.img` (never overwriting an existing backup) before flashing.
2. In recovery, the KBL menu sets up the store. If `/sdcard/KBL_tmp/boot.img` exists it is
   stashed in `/tmp` first (so a data wipe cannot destroy it), then imported into
   `OS/stock/boot.img`, tagged `kbl.super=stock` and given a `DATA/stock/data.img`.

## Safety rules

- One partition at a time. Never flash `boot` and `recovery` in the same step.
- Verify the tar contents before flashing: `tar -tf file.tar.md5`, then
  `kblctl boot info boot.img`.
- Images are signed with an AVB **test key**, not Samsung's. With the bootloader unlocked and
  vbmeta disabled they are normally accepted; if Odin refuses, nothing changes.
- Battery above 50%, good USB cable, no interruptions.
- A failed recovery flash is recoverable: the phone still boots Android.
- A failed `boot` flash is recoverable through the recovery partition or Odin + stock firmware.
