# Credits

KBL-UEFI would not exist without these projects. All mistakes are ours.

## Upstream bases

- **Mu-Silicium** (Project Silicium) - UEFI platform for Qualcomm arm64 devices, including the
  Galaxy A52s 5G (`a52sxq`, SM7325). KBL's firmware is built from it.
  <https://github.com/Project-Silicium/Mu-Silicium>
- **Visor** (IO-ZetZor) - graphical UEFI boot manager. KBL's menu is a modified Visor:
  vertical phone layout, hardware-key navigation, embedded configuration.
  <https://github.com/IO-ZetZor/Visor-BootManager>
- **gnu-efi** (Hewlett-Packard, Intel and contributors) - the EFI development environment
  Visor is built with. <https://github.com/ncroxon/gnu-efi>

## Platform and boot chain

- **Project Mu / TianoCore EDK2** - UEFI firmware framework underneath Mu-Silicium.
  <https://github.com/microsoft/mu_basecore>, <https://github.com/tianocore/edk2>
- **Qualcomm ABL / LinuxLoader** - Android boot image handling and the arm64 handoff that any
  `boot.img` payload must fit into. <https://gitlab.com/Codeaurora/abl_tianocore_edk2>

## Recovery and Android integration

- **TWRP / Team Win** - recovery base for KBL Recovery.
  <https://github.com/TeamWin/android_bootable_recovery>
- **AOSP** - boot image formats, liblp, libsparse, avbtool, mkbootimg.
  <https://source.android.com>

## Notes

- Component licenses are inventoried in [`docs/LICENSING.md`](docs/LICENSING.md).
- Visor's and Mu-Silicium's own dependencies are listed in their trees.
