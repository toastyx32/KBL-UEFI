# Device: Samsung Galaxy A52s 5G (`a52sxq`)

- SoC: Qualcomm Snapdragon 778G 5G (SM7325)
- Platform family: Samsung a52sxq
- Boot image header: **v3** (user provided)
- Recovery: Samsung download mode (Odin/Heimdall); no fastboot assumed
- First goal: KBL UEFI menu boots from `boot`; then one Android slot.

## M0 feasibility checklist (must all pass before flashing)

- [ ] Model/region identified (SM-A528B family) and bootloader is unlockable.
- [ ] OEM unlocking enabled; KG state is not locked; Knox warranty bit consequences understood.
- [ ] Download mode works and Odin/Heimdall can flash/restore full stock firmware.
- [ ] Full stock firmware and a stock `boot.img` are archived outside the device.
- [ ] Hypervisor identified: **Gunyah vs QHEE**. Gunyah platforms are out of scope by project rule.
- [ ] Partition dump: `boot`, `init_boot` (if present), `vendor_boot`, `dtbo`, `vbmeta`,
      `recovery`, `super`, `userdata`; record sizes and boot header version.
- [ ] Boot chain and ABL variant identified (Samsung-modified Qualcomm ABL?).
- [ ] A known-good TWRP/device tree for `a52sxq` exists for the recovery baseline.
- [ ] EDK2 payload can run from `boot` on this bootloader (biggest risk; Samsung devices have
      historically been problematic for edk2-msm ports).

If the EDK2 payload cannot run, the decision is either the Linux-stub fallback architecture or a
different first device. This is recorded here, not hand-waved.

## Safety

- Never flash both A/B slots.
- Keep a stock boot image on hand at all times.
- The first device test must be a non-Android test kernel.
- `userdata` migration is destructive; confirm twice.
