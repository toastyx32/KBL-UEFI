# QEMU harness

Two boot targets for the KBL UEFI app:

| Script | Emulator | Acceleration | Purpose |
|---|---|---|---|
| `run-x64.sh` | QEMU x86_64 + OVMF | **KVM** | fast logic/UI tests at native speed |
| `run-aarch64.sh` | QEMU aarch64 + AAVMF | TCG (x86_64 host cannot KVM an ARM guest) | real AArch64 code paths |
| `screenshot.sh` | either of the above, QMP-driven | KVM / TCG | menu navigation + PNG screenshots |

QEMU is built locally into `~/.local/qemu` (no root required on this host); add
`~/.local/qemu/bin` to `PATH`. OVMF x64 is already installed at `/usr/share/OVMF/x64`.
AAVMF (`/usr/share/AAVMF`) is not installed yet; install `qemu-efi-aarch64` or build
EDK2 `ArmVirtQemu` and point `AAVMF_CODE`/`AAVMF_VARS` at it.

Both scripts take the UEFI application as the first argument (default
`out/KblApp.efi`) and build a throwaway ESP directory for QEMU's virtual FAT.
An optional second argument sets the KBL Store directory (default: a generated
demo store with `OS/demo-a`, `DATA/demo-a`, `OS/demo-b`), attached as a second
virtual FAT drive.
