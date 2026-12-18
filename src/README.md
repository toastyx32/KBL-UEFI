# src

KBL's own UEFI-side code and build glue. The boot manager itself is **Limine's**, carried
unmodified (see below); KBL adds the platform integration around it.

| Path | What |
|---|---|
| `build-a52sxq.sh` | builds Limine + Mu-Silicium and produces the boot image and TWRP installer |
| `limine/limine.conf` | Limine config (embedded via SMBIOS Type 11) |
| `limine/no-mouse/mouse.c` | stub replacing Limine's mouse driver (the phone has no mouse) |
| `limine/patches/` | the only Limine changes (entry fallback, input glue) |
| `patches/mu-silicium/` | patches applied to the Mu-Silicium tree at build time |

## How the pieces fit

```
boot.img (header v1, Mu-Silicium format)
  kernel = gzip(BootShim + SILICIUM_UEFI.fd) + a52sxq.dtb
  FVMAIN_COMPACT
    ├─ Mu-Silicium DXE drivers (SM7325/a52sxq, proven set)
    ├─ BootManagerMenuApp / MsBootPolicy (Mu)
    └─ Limine BOOTAA64.EFI   <- FILE APPLICATION with the PcdShellFile GUID,
                                so BDS runs it as the default FV boot option
```

- Limine reads its config from the SMBIOS Type 11 OEM string
  (`limine:config:...`, emitted by the patched `SmBiosTableDxe`) because the A52s has no ESP.
  The string content is generated from `limine/limine.conf`; the build script verifies they
  match.
- Colours, layout and fonts are Limine's desktop defaults. The only config keys set are
  `timeout: no` (wait for the user) and `term_font_scale: 2` (readable on the phone).
- No mouse driver is linked: `common/drivers/mouse.c` is replaced by the no-op stub, which
  `menu.c`/`getchar.c` already handle ("no mouse present").
- Volume keys navigate because Mu-Silicium's `ButtonsDxe` reports them on the UEFI console
  input; a fallback maps F1/F2 to cursor up/down in `getchar.c` (input glue only).
- Nothing else is brought up by KBL code. Hardware drivers that run are Mu-Silicium's proven
  a52sxq set; Limine itself only uses GOP + console input, and leaves the devices alone.

## Licensing

Limine is BSD-2-Clause; Mu-Silicium is BSD-2-Clause (GPL drivers in separate directories).
Limine ships as a separate PE32 application inside the same firmware volume (aggregation),
so no license mixing occurs. The installer zip includes Limine's `COPYING` and
`3RDPARTY.md` and Mu-Silicium's `LICENSE`.

## Rules for changes here

- Do not edit `external/` trees in place without recording the change as a patch here.
- `menu.c`, `term.c`, `gterm.c` (the UI) stay unmodified upstream code.
- Keep the EL1/QHEE rules from `docs/HYPERVISOR-QHEE.md`.
- Single core only; no PSCI calls.
