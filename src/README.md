# src

KBL's own UEFI code lives here. It is being rebuilt on top of the two upstream bases in
`external/`:

- **Mu-Silicium** - the UEFI platform (SM7325 / a52sxq hardware bring-up, DXE, BDS).
- **Limine** - the menu UI (terminal/gterm, input) and the arm64 Linux handoff.

Planned contents:

| Module | Based on | Responsibility |
|---|---|---|
| `KblMenu` | Limine `common/menu.c`, `lib/term.c`, `lib/gterm.c` | slot list, default slot, timeout, confirmation |
| `KblStore` | - | mount `userdata`, enumerate/validate `OS/` and `DATA/` |
| `KblBootImage` | - | Android boot/vendor_boot v2-v4 parsing, sparse decode |
| `KblHandoff` | Limine `protos/linux_risc.c`, `linux_aarch64.asm_uefi_aarch64` | DTB selection, cmdline/bootconfig merge, memory placement, EL1 jump |
| `KblRecovery` | - | load the bundled TWRP resource and hand off to it |

Rules:

- Do not edit `external/` trees in place without recording a patch here.
- Keep the EL1/QHEE rules from `docs/HYPERVISOR-QHEE.md`.
- Single core only; no PSCI calls.
