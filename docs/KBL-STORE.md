# KBL Store format (draft v0)

Status: draft. The goal is a self-describing store: KBL can boot Android from the images alone,
without a separate metadata file.

## Physical layout

`userdata` is one Linux filesystem, v1: **ext4**, label `KBLSTORE`, UUID stable.
f2fs is optional (UEFI read-only via EfiFs).

## Logical layout

```
/OS/<slot-id>/
    boot.img
    vendor_boot.img
    dtbo.img
    super.img
    vbmeta.img          (optional)
    init_boot.img       (v4 devices)
    recovery.img        (optional saved TWRP)
/DATA/<slot-id>/
    data.img
    metadata.img        (optional)
    cache.img           (optional)
```

`<slot-id>`: `[a-z0-9][a-z0-9._-]{0,31}`. The directory name is the slot's identity and display name.

## Self-describing metadata

| Metadata | Stored in |
|---|---|
| Logical partition table | liblp metadata at the head of `super.img` |
| Kernel, ramdisk, cmdline, version | Android boot image header |
| Data image fs type, label, UUID | ext4/f2fs superblock |
| Integrity hashes | SHA-256 xattr `user.kbl.sha256` or the `kbl` liblp partition |
| Slot notes | ext4 xattr `user.kbl.note` |

KBL requires only: GPT (to find `userdata`), an ext4 reader, boot image headers, liblp headers.

## Image conventions

- Bootable images are stored **raw**. Android sparse images are accepted on import and expanded by
  `kblctl`/recovery.
- Data images may be sparse files; they grow as the OS writes.
- `super.img` keeps its original liblp metadata and slot number; KBL passes the matching
  `androidboot.slot_suffix`.
- 4 KiB alignment for all image extents.

## Updates and integrity

1. Write the new image set to `OS/<slot>.new/`.
2. `fsync` files and the directory; verify SHA-256.
3. `rename()` over `OS/<slot>/`; keep `OS/<slot>.old/`.
4. Boot counter in a UEFI variable; on repeated failure offer rollback.
5. Recovery can `fsck` and snapshot data images.

## Capacity

`kblctl` reports free space, refuses to create a slot if free space after creation would be
< 2 GiB, and supports per-slot quotas.
