# Hardware test plan (A52s 5G)

## What can be tested now vs. later

| Stage | What | State |
|---|---|---|
| 1 | Bundled TWRP recovery (theme, KBL menu, flashing redirection) on the recovery partition | ready to flash |
| 2 | KBL UEFI in `boot` (Limine menu in Mu-Silicium) | built, awaiting first hardware test |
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

## Stage 2 - UEFI in `boot` (Limine in Mu-Silicium)

Current build: `out/boot-a52sxq-limine.img` (Mu-Silicium header-v1 image; Limine runs as the
default FV boot option, config from the SMBIOS Type 11 string, no mouse, volume keys
navigate). Flash `out/twrp-zips/kbl-limine-installer-a52sxq.zip` from TWRP (it backs up
`boot` to `/sdcard/KBL_tmp/boot.img` first) or the raw image via Odin/Heimdall to `boot`.

Expected: the stock Limine menu (desktop defaults, font scaled x2) with one
"KBL test entry" placeholder. Volume Up/Down should move the selection; Power/Enter selects
(it will fail to chainload the placeholder path - that is expected, there is no boot
functionality yet). Report: menu appears / stays on bootloader logo / other, and whether
volume keys move the selection.

First test result (2026-12-18): no menu - the Silicium logo was followed by its
"No Operating System Found" screen, i.e. BDS never started Limine (it exhausted the
MsBootPolicy storage/network options first). The current build launches Limine directly
from `PlatformBootManagerAfterConsole`, bypassing BootOrder. Diagnostic markers if it
still fails: magenta block = launching Limine, red block = load failed,
yellow block = Limine returned. Report which colour/text you see.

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
