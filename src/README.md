# src

KBL's build glue and patches for the two upstream bases. The boot manager is **Visor's**,
carried with KBL modifications; the UEFI platform is **Mu-Silicium**.

| Path | What |
|---|---|
| `build-a52sxq.sh` | builds Visor + Mu-Silicium and produces the boot image and TWRP installer |
| `visor/patches/` | KBL modifications to Visor |
| `patches/mu-silicium/` | KBL modifications to Mu-Silicium |

## Visor patches

| Patch | What |
|---|---|
| `0001-portrait-metrics.patch` | bigger icons/text/power labels for a 1080x2400 portrait panel |
| `0002-vertical-menu.patch` | entries as a vertical list of `[icon] [name]` rows instead of a horizontal icon row; page size from usable height; black background; extra title padding; Power Off / Reboot buttons under the list; No/Yes confirmation dialog before booting, powering off or rebooting |
| `0003-hardware-buttons.patch` | volume up/down walks the entries then the buttons, left/right switches groups, F1/F2 fallback; power/Esc never blanks the screen or enters rescue |
| `0004-embedded-config.patch` | built-in `boot.conf` fallback (the A52s has no ESP) |
| `0005-menu-state.patch` | `gui_state_t` fields for the action buttons and confirmation dialog |

A wallpaper/background option for KBL Recovery can be added later through Visor's existing
`background = <path>` config key once recovery boots and can provide a filesystem with assets.

The menu is built with `PROFILE=custom FEATURES=gui,fade,discover`: no pointer
(there is no mouse), no audio, blur, editor, snapshots, LUKS, TPM, etc.

## Mu-Silicium patches

| Patch | What |
|---|---|
| `0001-a52sxq-visor-in-fv.patch` | Visor PE32 in the FV in the `PcdShellFile` slot |
| `0002-bootmanager-launch-visor.patch` | `PlatformBootManagerAfterConsole` launches Visor directly (independent of persisted BootOrder); GOP markers for bring-up diagnostics |

## How the pieces fit

```
boot.img (header v1, Mu-Silicium format)
  kernel = gzip(BootShim + SILICIUM_UEFI.fd) + a52sxq.dtb
  FVMAIN_COMPACT
    ├─ Mu-Silicium DXE drivers (SM7325/a52sxq, proven set)
    ├─ BootManagerMenuApp / MsBootPolicy (Mu)
    └─ Visor (visor_aa64.efi)   <- C57AD6B7 slot + direct launch
```

- Visor reads `\EFI\visor\boot.conf`; when that cannot be read it falls back to the
  configuration compiled into it by patch 0004.
- Hardware keys arrive through the normal UEFI console input (Mu-Silicium `ButtonsDxe`);
  Visor's `move_menu_focus` is adapted for a vertical list.
- Nothing else is brought up by KBL code. Limine is no longer used.

## Rules for changes here

- Do not edit `external/` trees in place without recording the change as a patch here.
- Keep the EL1/QHEE rules from `docs/HYPERVISOR-QHEE.md`.
- Single core only; no PSCI calls.
