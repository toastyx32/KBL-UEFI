# Building KBL Recovery (TWRP fork)

The bundled recovery is TWRP 12.1 (`android-12.1`) for `a52sxq`, with the KBL
plugin and the dark-gray theme integrated.

## Workspace

Everything heavy lives outside the git repo, in `/home/adminz/Projects/KBL-UEFI/.build`:

| Path | What |
|---|---|
| `.build/twrp-build` | synced TWRP 12.1 workspace (`repo`) |
| `.build/twrp-build/bootable/recovery` | TWRP source (theme patched by `integrate.sh`) |
| `.build/twrp-build/device/samsung/a52sxq` | device tree |
| `.build/twrp-build/device/qcom/twrp-common` | Qualcomm common recovery bits |
| `~/.local/qemu-kbl` | isolated QEMU build (not the system QEMU) |

## Sync

```bash
mkdir -p .build/twrp-build && cd .build/twrp-build
export GIT_AUTHOR_NAME=... GIT_AUTHOR_EMAIL=... GIT_COMMITTER_NAME=... GIT_COMMITTER_EMAIL=...
repo init -u https://github.com/minimal-manifest-twrp/platform_manifest_twrp_aosp \
          -b twrp-12.1 --depth=1 --no-clone-bundle
repo sync -c -j16 --no-clone-bundle --no-tags
# AOSP's git server rate-limits large syncs (HTTP 429); retry the failed projects:
repo sync -c -j2 --no-clone-bundle --no-tags <project paths>
```

Device trees (not in the manifest):

```bash
git clone -b android-12.1 --depth 1 https://github.com/TeamWin/android_device_samsung_a52sxq device/samsung/a52sxq
git clone -b android-12.1 --depth 1 https://github.com/TeamWin/android_device_qcom_twrp-common device/qcom/twrp-common
```

## Integrate the KBL plugin

```bash
recovery/kbl-recovery-plugin/integrate.sh \
  .build/twrp-build \
  .build/twrp-build/device/samsung/a52sxq
```

This applies the dark-gray theme patch, installs `libkblflash` into the device
tree, adds `kbl-recovery-init.sh` to the recovery ramdisk, appends the
`init.recovery.qcom.rc` hook and adds `PRODUCT_PACKAGES += libkblflash`.

Note: a library only reaches the *recovery ramdisk* through
`TARGET_RECOVERY_DEVICE_MODULES` + `RECOVERY_LIBRARY_SOURCE_FILES` (the same way
the device tree handles `libion`); `PRODUCT_PACKAGES` alone only puts it in the
system image. `integrate.sh` adds both.

## Build

```bash
cd .build/twrp-build
export ALLOW_MISSING_DEPENDENCIES=true USE_CCACHE=1 CCACHE_EXEC=/usr/bin/ccache
source build/envsetup.sh
lunch twrp_a52sxq-eng
mka recoveryimage -j16
```

Output: `out/target/product/a52sxq/recovery.img` (78 MiB partition, AVB-signed
with the test key from the device tree).

## Verified results (2026-12-08)

- `mka recoveryimage` completed: `recovery.img` 78 MB, header v2, kernel 42,994,176 B,
  ramdisk 25,628,160 B.
- The recovery ramdisk contains `system/bin/kbl-recovery-init.sh`,
  `system/lib64/libkblflash.so` and the `init.recovery.qcom.rc` KBL hook.
- Booting the recovery ramdisk in QEMU (through the then-existing KBL handoff harness) with
  the Android emulator arm64 6.6 kernel: TWRP's init and `recovery` binary run, MTP/USB
  start, SELinux denials are permissive. The framebuffer screenshot is black because the
  emulator kernel has no virtio-gpu DRM driver; TWRP's minui does have a DRM backend
  (`graphics_drm.cpp`), so a DRM-capable kernel would render.
- With the Alpine/Debian kernels (virtio-gpu but no SELinux) TWRP's first-stage init
  aborts on the missing `selinuxfs` - the recovery itself is fine, the kernel lacks the
  Android security features.

## Emulator plan

1. Extract the TWRP ramdisk from `recovery.img`.
2. Boot it through KBL's handoff in QEMU with a kernel that runs on QEMU virt
   (the Alpine kernel used by `tests/qemu/handoff.sh`); the device's prebuilt
   Samsung kernel is not expected to boot on QEMU.
3. Check the TWRP UI on the virtio-gpu framebuffer and the KBL redirection with
   a fake KBL Store.
4. Only after that, flash and test on the A52s.
