# kbl-recovery-plugin

Additions to the TWRP fork. Planned layout once the TWRP submodule is added:

```
kbl-recovery-plugin/
├── Android.bp
├── kbl.cpp / kbl.h        # store access, slot model
├── kbl_slot.cpp          # create/delete/select slots
├── kbl_wipe.cpp          # per-OS data wipe
├── kbl_flash.cpp         # redirect zip installs to a slot
├── kbl_ui.cpp            # main-menu entry and screens
└── kbl_import.cpp        # import stock Android / migrate userdata
```

Rules:

- Never write the recovery partition.
- Never touch another slot's data while wiping one.
- All image writes are followed by fsync + checksum verification.
- On failure, leave the old slot intact (`.old` rename scheme).
