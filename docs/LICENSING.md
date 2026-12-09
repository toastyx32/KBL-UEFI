# Licensing

KBL-UEFI is a combination of works with different licenses. There is no single license that can
truthfully cover the whole boot image; each component keeps its own.

| Component | License | Source |
|---|---|---|
| KBL's own UEFI app | GPL-3.0-or-later | this repo (`LICENSE`) |
| EDK2 core | BSD-2-Clause-Patent | tianocore/edk2 |
| edk2-msm platform | BSD-2-Clause; GPL-2.0 drivers | edk2-porting/edk2-msm |
| Qualcomm ABL-derived code | BSD-3-Clause (per file) | CodeAurora |
| Linux kernel / recovery kernel | GPL-2.0 | kernel.org |
| TWRP-derived recovery | Apache-2.0 + GPL-3.0 mix | TeamWin |
| EfiFs (optional ext4/f2fs driver) | GPL-3.0-or-later | pbatard/EfiFs |
| AOSP tools (mkbootimg, liblp, libsparse, avbtool) | Apache-2.0 | AOSP |
| Liberation Mono glyph atlas (via rEFInd) | OFL-1.1 | rEFInd / Liberation Fonts |
| EFIDroid libboot | Apache-2.0 | efidroid |
| MultiROM-derived pieces | GPL-2.0 | Tasssadar/multirom |

## Rules

1. Every source file carries an SPDX header.
2. GPL-2.0-only code and GPL-3.0 code are never statically linked into the same binary. They are
   separate executables or loadable drivers in the same image (aggregation).
3. Qualcomm firmware blobs are not redistributed. Build against the user's device firmware.
4. The source for every binary shipped in a release is available at the matching tag.
5. No warranty; flashing can brick a device.

This document is not legal advice.
