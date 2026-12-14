# Testing

## Layers

| Level | Environment | Purpose |
|---|---|---|
| L0 | host x86_64, unit tests, ASan/UBSan | parsers: boot image, liblp, sparse, cpio, GPT |
| L1 | QEMU x86_64 + OVMF + **KVM** | UI, slot logic, shim logic at native speed |
| L2 | QEMU aarch64 + AAVMF + TCG | real AArch64 EDK2 app, exception level, cache code |
| L3 | U-Boot on QEMU virt as "ABL simulator" | BootShim loaded as a kernel with x0=DTB |
| L4 | Cuttlefish x86_64 (KVM) | Android init, fstab and shim against real userland |
| L5 | A52sxq device | UFS, display, touch, PSCI, EL, real bootloader |

> The host is x86_64, so KVM accelerates only x86_64 guests. AArch64 runs under TCG here.
> Native AArch64 KVM requires an AArch64 host or CI runner.

## Host status (verified 2026-12-07)

- QEMU 9.2.0 built locally at `~/.local/qemu-kbl` (no root used, isolated from the
  system/user QEMU 11).
- `qemu-system-aarch64` and `qemu-system-x86_64` both run.
- AAVMF installed (`/usr/share/AAVMF/AAVMF_CODE.fd`, `AAVMF_VARS.fd`).
- OVMF x64 installed (`/usr/share/OVMF/x64/OVMF_CODE.4m.fd`, `OVMF_VARS.4m.fd`).
- EDK2 submodule at `edk2/`, BaseTools built.
- `clang`/`ld.lld` (CLANGDWARF toolchain) work for AARCH64; `nasm` is installed for X64.

Add the local QEMU to PATH:

```bash
export PATH=$HOME/.local/qemu-kbl/bin:$PATH
```

## Build the KBL app

```bash
cd kbl-uefi
export WORKSPACE=$PWD
export PACKAGES_PATH=$PWD/edk2:$PWD/kbl:$PWD/third_party:$PWD
source edk2/edksetup.sh

# AArch64 (real target)
build -a AARCH64 -t CLANGDWARF -b DEBUG -p KblPkg/KblPkg.dsc -n 4
# x86_64 (fast KVM logic tests)
build -a X64 -t CLANGDWARF -b DEBUG -p KblPkg/KblPkg.dsc -n 4
```

`third_party/Ext4Pkg` is the vendored EDK2 ext4 read-only driver
(BSD-2-Clause-Patent, see its `KBL-VENDORED.md`). It builds as `Ext4Dxe.efi`
next to `KblApp.efi`; the app loads it in QEMU when the KBL Store is on ext4.
On the phone it is part of the KBL firmware volume.

Outputs:

```
Build/Kbl/DEBUG_CLANGDWARF/AARCH64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
Build/Kbl/DEBUG_CLANGDWARF/X64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
```

## Boot the app in QEMU (verified)

```bash
# AArch64 + AAVMF, TCG (banner prints, then the firmware menu)
QEMU=$HOME/.local/qemu-kbl/bin/qemu-system-aarch64 \
  timeout 75 tests/qemu/run-aarch64.sh \
  Build/Kbl/DEBUG_CLANGDWARF/AARCH64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi

# x86_64 + OVMF, KVM
QEMU=$HOME/.local/qemu-kbl/bin/qemu-system-x86_64 \
  timeout 45 tests/qemu/run-x64.sh \
  Build/Kbl/DEBUG_CLANGDWARF/X64/KblPkg/Application/KblApp/KblApp/OUTPUT/KblApp.efi
```

Expected serial output (slot list is store-dependent):

```
KBL-UEFI boot manager starting
KBL: default slot demo-a
KBL: slot nodata (OS 1, DATA 0)
KBL: slot stock (OS 1, DATA 1)
KBL:   super: STOCK partition
KBL: slot demo-a (OS 1, DATA 1)
KBL: slot demo-b (OS 1, DATA 1)
KBL_MENU_READY
```

A slot with an OS but no `DATA/<slot>/data.img` is flagged as not bootable
(Android cannot boot without /data).

The QEMU scripts create a demo store (a second virtual FAT drive) with
`OS/demo-a`, `DATA/demo-a`, `OS/demo-b`, `DATA/demo-b`, `OS/stock`, `DATA/stock`
and `OS/nodata`, so slot enumeration is exercised on every boot.

## Menu screenshots and navigation test

```bash
tests/qemu/screenshot.sh aarch64   # QEMU aarch64 + AAVMF, TCG, virtio-gpu/keyboard
tests/qemu/screenshot.sh x64       # QEMU x86_64 + OVMF, KVM, USB keyboard
```

The harness drives the menu over QMP (`send-key`), verifies serial markers
(`KBL: confirm`, `KBL: boot requested`, `KBL: cancel`) and writes
`docs/screenshots/<arch>/01-menu.png ... 06-back-to-menu.png`.

## Kernel handoff tests

Probe kernel (checks the entry state: EL1, MMU off, DAIF masked, x0 = DTB):

```bash
tests/qemu/handoff.sh
```

Real kernel (Alpine aarch64). `vmlinuz-virt` is an EFI zboot wrapper, so extract
the arm64 Image first (the zimg payload is gzip):

```bash
KERNEL=.../Image INITRAMFS=.../initramfs-virt MARKER="Linux version" \
  CMDLINE="console=ttyAMA0 earlycon=pl011,0x09000000" tests/qemu/handoff.sh
```

Verified 2026-12-08 with Alpine `7.3.7-1-virt`: KBL loads it, jumps at EL1 with
the MMU/caches off, and the kernel reaches `Run /init as init process`
(userspace init). Note: QEMU's dumped virt DTB advertises `pl061`/`pl031`
primecells that abort on probe in this QEMU configuration; disabling those two
nodes with `dtc` is a test-only workaround for the userspace test, unrelated to
KBL. The A52s stock kernel was also entered successfully but stays silent on
QEMU virt, as expected for a platform-specific Samsung kernel.

## GPT / ext4 / f2fs realistic test

Builds a GPT disk with the a52sxq partition layout (real sizes for `boot` 96 MiB,
`recovery` 78 MiB, `vendor_boot` 96 MiB, `dtbo` 24 MiB, plus scaled `super` and
`userdata`), puts a real KBL Store on the `userdata` partition (`ext4` by default,
`f2fs` with `FSTYPE=f2fs`), and boots KBL with it:

```bash
tests/qemu/gpt-test.sh x64       # QEMU x86_64 + OVMF, KVM
tests/qemu/gpt-test.sh aarch64   # QEMU aarch64 + AAVMF, TCG

FSTYPE=f2fs tests/qemu/gpt-test.sh aarch64   # f2fs userdata
```

It asserts: the filesystem driver loaded, `store on 'userdata'`, the
demo/stock/nodata slots, the stock-super tag and the missing-data flag.

The f2fs driver comes from EfiFs (GPL-3.0-or-later, GRUB's read-only f2fs
driver). Build it with `scripts/build-f2fs-driver.sh AARCH64|X64`; the script
pins EfiFs/GRUB commits and applies the required build fixes. The ext4 driver
is the vendored EDK2 Ext4Pkg in `third_party/`.

Android's real userdata is usually encrypted (FBE/metadata encryption); KBL can
read f2fs only when it is not encrypted. The KBL installer repurposes userdata
anyway (the old Android content is wiped), so encryption only matters when
migrating existing data; decryption stays TWRP's job.

## KBL Recovery menu test

`handoff.sh` puts a synthetic recovery resource archive (the probe kernel as
`recovery/kernel` plus a dummy ramdisk) in the KBL Store. Selecting the
"KBL Recovery" entry exercises the LZMA resource decoder, the cpio parser and
the recovery handoff:

```bash
MENU_DOWNS=1 tests/qemu/handoff.sh
```

The real resources are built by `scripts/make-kbl-resources.sh` from the TWRP
`recovery.img` and packed into the KBL boot image.

## Golden images

`tests/images/` will contain small synthetic stores (a few MiB) built by `kblctl`:
ext4 store, one fake OS slot with a minimal boot header, one liblp super image, one data image.
They are generated by `tests/unit/make_images.sh`, not committed as blobs.

## Device checklist

See `docs/DEVICE-a52sxq.md`.
