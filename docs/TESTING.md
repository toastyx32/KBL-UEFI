# Testing

The project currently has two testable pieces: the host tools and the bundled recovery.
The UEFI implementation is being rebuilt on Mu-Silicium + Limine (see
[`FINDINGS.md`](FINDINGS.md)), so its test harness was removed with it.

> Host note: this machine is x86_64, so KVM accelerates x86_64 guests only. Any AArch64
> guest runs under TCG here; native AArch64 KVM needs an AArch64 host or CI runner.

## Layers

| Level | Environment | Purpose |
|---|---|---|
| L0 | host x86_64, Python unit tests | `kblctl`: boot/vendor_boot image parse/pack, installer |
| L1 | QEMU (x86_64 + KVM, aarch64 + TCG) | boot images / UEFI payloads once the new implementation exists |
| L2 | Cuttlefish (x86_64, KVM) | Android init, fstab and the `kbl-init` shim against a real userland |
| L3 | Galaxy A52s 5G | UFS, display, touch, PSCI, EL, real bootloader |

QEMU cannot model Qualcomm hardware; the device is the final oracle.

## Host tools (L0)

```bash
python -m compileall -q tools/kblctl
PYTHONPATH=tools/kblctl python -m unittest discover -s tests/unit -v
```

This is also what CI runs (`.github/workflows/ci.yml`).

## Recovery

Build: [`RECOVERY-BUILD.md`](RECOVERY-BUILD.md). Verified by building `recoveryimage` and
booting the resulting ramdisk in QEMU with an Android emulator arm64 kernel (TWRP init and the
`recovery` binary run; MTP/USB start; SELinux is permissive there). The emulator kernel has no
virtio-gpu DRM driver, so the framebuffer stays black; TWRP's minui has a DRM backend, so a
DRM-capable kernel renders.

Flash to the `recovery` partition only after the image has been checked:

```bash
kblctl boot info recovery.img
tar -tf twrp-recovery-a52sxq.tar.md5
```

## Device

The device checklist is [`HARDWARE-TEST.md`](HARDWARE-TEST.md) and the M0 checklist in
[`DEVICE-a52sxq.md`](DEVICE-a52sxq.md).

Rules:

1. Emulator (QEMU/Cuttlefish) first; no flashing until it works there.
2. Back up `boot` and `recovery` before writing anything.
3. One partition at a time.
4. Keep the stock firmware for Odin restore.
