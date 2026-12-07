# kblctl

Host-side tooling for KBL-UEFI.

```bash
# from the repo root
PYTHONPATH=tools/kblctl python -m kblctl.cli boot info path/to/boot.img
PYTHONPATH=tools/kblctl python -m kblctl.cli store inspect /mnt/kbl-store
```

Implemented: boot/vendor_boot header probing, directory-level store inspection.
Planned: full boot image unpack/repack (v2/v3/v4), sparse conversion, ext4 store
mount/create, slot create/delete/default, integrity manifests.
