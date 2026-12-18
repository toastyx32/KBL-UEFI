# kblctl

Host-side tooling for KBL-UEFI.

```bash
# run from the repo root
export PYTHONPATH=tools/kblctl

python -m kblctl.cli boot info boot.img
python -m kblctl.cli boot unpack vendor_boot.img -o out/vendor_boot
python -m kblctl.cli boot pack --header-version 3 --kernel K --ramdisk R \
  --cmdline "console=ttyAMA0" -o out/boot.img
python -m kblctl.cli boot pack --vendor-boot --header-version 4 \
  --vendor-ramdisk V --dtb D --fragment platform=P --fragment-type 1 \
  -o out/vendor_boot.img

# KBL boot image (BootShim + UEFI firmware volume + resource ramdisk)
python -m kblctl.cli kbl pack-boot --shim BootShim.bin --fd UEFI.fd \
  --resources resources.cpio.lz4 --max-size 100663296 -o out/boot.img

# TWRP-flashable installer (embeds the boot image)
python -m kblctl.cli kbl installer --boot-img out/boot.img --device a52sxq \
  --version 0.1.0 -o out/kbl-installer.zip

python -m kblctl.cli store inspect /mnt/kbl
```

Implemented: boot/vendor_boot header probing, packing and unpacking (v3/v4),
KBL boot image assembly, TWRP installer generation, directory-level store
inspection. Planned: sparse conversion, ext4 image mount/create, slot commands,
integrity manifests.
