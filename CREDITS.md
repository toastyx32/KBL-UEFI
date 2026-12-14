# Credits

KBL-UEFI would not exist without these projects. All mistakes are ours.

- **TianoCore EDK2** - UEFI firmware framework. <https://github.com/tianocore/edk2>
- **edk2-msm / Renegade Project** - EDK2 UEFI on Qualcomm, BootShim integration, multiboot
  groundwork. <https://github.com/edk2-porting/edk2-msm>, <https://renegade-project.tech>
- **Qualcomm ABL / LinuxLoader** - Android boot image handling, Linux handoff. CodeAurora
  <https://gitlab.com/Codeaurora/abl_tianocore_edk2>
- **EFIDroid** (m11kkaa) - UEFI second-stage bootloader on LK, multiboot. <https://github.com/efidroid>
- **MultiROM** (Tasssadar) - second-stage multiboot and TWRP integration.
  <https://github.com/Tasssadar/multirom>
- **DualBootPatcher** (Chenxiaolong) - ramdisk patching multi-boot. <https://github.com/chenxiaolong/DualBootPatcher>
- **lk2nd / msm8916-mainline** - LK as a secondary bootloader inside an Android boot image.
  <https://github.com/msm8916-mainline/lk2nd>
- **Android Boot Manager** - lk2nd-based multiboot. <https://android-boot-manager.github.io>
- **TWRP / Team Win** - recovery base. <https://github.com/TeamWin/android_bootable_recovery>
- **rEFInd** (Roderick W. Smith) - UI inspiration and the font strips used by the KBL boot menu.
  <https://www.rodsbooks.com/refind/>
- **Liberation Fonts** - Liberation Mono glyphs embedded in the KBL menu (SIL OFL 1.1).
  <https://github.com/liberationfonts/liberation-fonts>
- **EfiFs** (Pete Batard) - UEFI ext4/f2fs drivers from GRUB. <https://github.com/pbatard/EfiFs>
- **GRUB** - the read-only f2fs driver wrapped by EfiFs. <https://www.gnu.org/software/grub/>
- **f2fs-tools** - host tools used to create the f2fs test images.
- **AOSP** - boot image formats, liblp, libsparse, avbtool, mkbootimg.
- **SimpleInit** (BigfootACA) - UEFI boot menu used by edk2-msm. <https://github.com/BigfootACA/simple-init>
- **U-Boot** - ABL simulator / payload reference in the test plan.
- The Android modding communities and everyone who documented the boot chain.
