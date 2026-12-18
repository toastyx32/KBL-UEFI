# Licensing

KBL-UEFI is a combination of works with different licenses. There is no single license that can
truthfully cover the whole boot image; each component keeps its own.

| Component | License | Source |
|---|---|---|
| KBL's own code and patches | GPL-3.0-or-later | this repo (`LICENSE`) |
| Mu-Silicium platform | BSD-2-Clause; GPL-2.0-or-later for `GPLDrivers`/`GPLApplications`/`GPLLibrary` | Project-Silicium/Mu-Silicium |
| Visor boot manager | BSD-2-Clause | IO-ZetZor/Visor-BootManager |
| gnu-efi | BSD-3-Clause (dual-licensed with GPL-2.0-or-later; the BSD option is used) | ncroxon/gnu-efi |
| Project Mu / EDK2 core | BSD-2-Clause-Patent | microsoft/mu_basecore, tianocore/edk2 |
| Linux kernel / recovery kernel | GPL-2.0 | kernel.org |
| TWRP-derived recovery | Apache-2.0 + GPL-3.0 mix | TeamWin |
| AOSP tools (mkbootimg, liblp, libsparse, avbtool) | Apache-2.0 | AOSP |

## How the pieces are combined

- Visor is a separate PE32 application inside the same firmware volume as
  Mu-Silicium (aggregation, not linked into Mu binaries).
- gnu-efi is statically linked into Visor; it is used under its BSD-3-Clause option, so
  Visor's BSD-2-Clause binary is not combined with GPL code.
- Mu-Silicium's GPL driver directories are separate drivers in the same image.
- KBL's patches to Visor and Mu-Silicium are derivative works of those projects and keep
  their licenses. Visor's `LICENSE` and Mu-Silicium's `LICENSE` ship in the installer zip.

## Rules

1. Every source file we write carries an SPDX header.
2. GPL-2.0-only code and GPL-3.0 code are never statically linked into the same binary. They are
   separate executables or loadable drivers in the same image (aggregation).
3. Qualcomm firmware blobs are not redistributed. Build against the user's device firmware.
4. The source for every binary shipped in a release is available at the matching tag.
5. No warranty; flashing can brick a device.

This document is not legal advice.
