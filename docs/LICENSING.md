# Licensing

KBL-UEFI is a combination of works with different licenses. There is no single license that can
truthfully cover the whole boot image; each component keeps its own.

| Component | License | Source |
|---|---|---|
| KBL's own code | GPL-3.0-or-later | this repo (`LICENSE`) |
| Mu-Silicium platform | BSD-2-Clause; GPL-2.0-or-later for `GPLDrivers`/`GPLApplications`/`GPLLibrary` | Project-Silicium/Mu-Silicium |
| Project Mu / EDK2 core | BSD-2-Clause-Patent | microsoft/mu_basecore, tianocore/edk2 |
| Limine | BSD-2-Clause | limine-bootloader/limine |
| Linux kernel / recovery kernel | GPL-2.0 | kernel.org |
| TWRP-derived recovery | Apache-2.0 + GPL-3.0 mix | TeamWin |
| AOSP tools (mkbootimg, liblp, libsparse, avbtool) | Apache-2.0 | AOSP |

Third-party components bundled by the upstream bases keep their own licenses: Limine lists
its dependencies in `external/limine/3RDPARTY.md` (PicoEFI, Flanterm, libfdt, stb, ...),
Mu-Silicium's are listed in its tree.

KBL's build-time patches to Limine (`src/limine/patches/`, plus the no-mouse stub) and to
Mu-Silicium (`src/patches/mu-silicium/`) are derivatives of those projects and keep their
licenses; Limine's `COPYING` and `3RDPARTY.md` and Mu-Silicium's `LICENSE` ship in the
installer zip. Limine is included as a separate PE32 application in the firmware volume
(aggregation), not linked into Mu-Silicium binaries.

## Rules

1. Every source file we write carries an SPDX header.
2. GPL-2.0-only code and GPL-3.0 code are never statically linked into the same binary. They are
   separate executables or loadable drivers in the same image (aggregation).
3. Qualcomm firmware blobs are not redistributed. Build against the user's device firmware.
4. The source for every binary shipped in a release is available at the matching tag.
5. No warranty; flashing can brick a device.

This document is not legal advice.
