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
