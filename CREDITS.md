# Credits

KBL-UEFI would not exist without these projects. All mistakes are ours.

## Upstream bases

- **Mu-Silicium** (Project Silicium) - UEFI platform for Qualcomm arm64 devices, including the
  Galaxy A52s 5G (`a52sxq`, SM7325). KBL's firmware is built from it.
  <https://github.com/Project-Silicium/Mu-Silicium>
- **Limine** (Mintsuki and contributors) - bootloader UI (menu, terminal, fonts, input) and the
  arm64 Linux handoff that KBL's boot manager is derived from.
  <https://github.com/limine-bootloader/limine>

## Platform and boot chain

- **TianoCore EDK2** - UEFI firmware framework underneath Mu-Silicium.
  <https://github.com/tianocore/edk2>
- **Qualcomm ABL / LinuxLoader** - Android boot image handling and the arm64 handoff that any
  `boot.img` payload must fit into. <https://gitlab.com/Codeaurora/abl_tianocore_edk2>

## Recovery and Android integration

- **TWRP / Team Win** - recovery base for KBL Recovery.
  <https://github.com/TeamWin/android_bootable_recovery>
- **AOSP** - boot image formats, liblp, libsparse, avbtool, mkbootimg.
  <https://source.android.com>

## Notes

- Component licenses are inventoried in [`docs/LICENSING.md`](docs/LICENSING.md).
- Limine's bundled third-party components are listed in its own `3RDPARTY.md`;
  Mu-Silicium's dependencies are listed in its tree.
