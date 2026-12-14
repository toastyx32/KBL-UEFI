# Vendored Ext4Pkg

Source: https://github.com/tianocore/edk2-platforms, path `Features/Ext4Pkg`
Commit: 9e5c669 (see the sync date in the commit message of the vendoring change).

Ext4Pkg is the EDK2 ext2/3/4 read-only filesystem driver used by KBL to mount the
KBL Store on the userdata partition. It is licensed BSD-2-Clause-Patent; the
SPDX headers in each file are unchanged.

To update: sparse-checkout `Features/Ext4Pkg` from edk2-platforms and copy it
over this directory, then rebuild and re-run the QEMU GPT test.
