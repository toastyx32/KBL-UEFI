# kbl-recovery-plugin

Additions to the bundled TWRP fork (KBL Recovery):

| Path | What |
|---|---|
| `kblflash/` | `libkblflash.so`: LD_PRELOAD redirector for raw block-device writes, plus a host test |
| `init/` | by-name bind-mount redirection (primary defence), init.rc hook, host test (needs root) |
| `theme/` | dark-gray TWRP theme patch for `portrait_hdpi` and an apply script |

## How flashing is redirected

Install scripts sometimes write to raw block devices instead of files:

```sh
dd if=system.img of=/dev/block/by-name/super
package_extract_file("boot.img", "/dev/block/by-name/boot")
```

In the KBL split system those stock partitions are not the target. Two layers
prevent the write:

1. **Device-node bind mount (primary, `init/kbl-recovery-init.sh`)**: loop-attach
   the selected slot's `OS/<slot>/{super,boot,init_boot,vendor_boot,dtbo,vbmeta,...}.img`
   and `DATA/<slot>/{userdata,metadata,cache}.img`, then bind-mount those nodes over
   the underlying by-name device nodes. Every process - static or dynamic - sees
   the KBL images. The stock `recovery` partition is never redirected.
2. **LD_PRELOAD (`kblflash/`)**: interposes `open`/`openat`/`fopen`/`stat`/`access`/
   `ioctl`, matches paths by suffix (`by-name/super`), and fakes
   `BLKGETSIZE64`/`BLKGETSIZE`/`BLKSSZGET`. Fail-closed if the target image is
   missing. Covers paths that bypass `/dev` and gives installers a sane size.

## Test on the host

```bash
make test                              # kblflash interposer (no root)

# bind-mount redirection (uses a private mount namespace)
sudo bash init/test-redirection.sh
```

Expected: super/boot show the KBL image contents, recovery still shows the stock
content, and the interposer test reports `7 passed, 0 failed`.

## Build inside TWRP

`Android.bp` builds `libkblflash` and installs `kbl-recovery-init.sh`. Add the
`init.recovery.kbl.rc` hook to the device recovery ramdisk. Apply the theme with
`theme/apply-theme.sh /path/to/android_bootable_recovery`.

Rules:

- Never write the recovery partition.
- Never touch another slot's data while wiping one.
- All image writes are followed by fsync + checksum verification.
- On failure, leave the old slot intact (`.old` rename scheme).
