# shim

`kbl-init` is the tiny init that runs from the concatenated Android initramfs before
Android's own `/init`.

- It is selected with `rdinit=/kbl-init` on the kernel command line.
- It maps the selected KBL slot's images (`super.img`, `data.img`, `metadata.img`,
  `vbmeta.img`) onto loop/dm devices.
- It overrides `/dev/block/by-name/*` (or a private path used by a patched fstab).
- It `exec`s `/init` with the original environment, so Android's first-stage init
  mounts the logical partitions exactly as it would on a stock device.

Why a shim instead of patching Android's ramdisk: Android's own `liblp`/`fs_mgr` code
already knows how to map dynamic partitions from `super`. KBL only has to present the
right block devices. This is the minimal-patch approach used by DualBootPatcher/MultiROM,
moved one layer down.

Constraints:

- Must be static (no libc dependency in the recovery ramdisk other than what we ship).
- Must not rely on kernel modules that are not in the OS's own vendor ramdisk; it loads
  `loop.ko`/dm modules from `/lib/modules` when needed.
- Must be idempotent and fail into a diagnostic shell rather than a boot loop.
