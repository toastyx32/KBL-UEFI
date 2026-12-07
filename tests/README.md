# tests

| Directory | Purpose |
|---|---|
| `unit/` | Host-native tests for parsers and tools (`python -m unittest discover -s tests/unit`) |
| `qemu/` | Scripts to boot the KBL UEFI app on QEMU (x86_64 KVM + OVMF, aarch64 TCG + AAVMF) |
| `cuttlefish/` | Android userland integration tests |
| `device/` | Device bring-up checklists and logs |

Test layers and commands are in [`docs/TESTING.md`](../docs/TESTING.md).

Run the unit tests:

```bash
PYTHONPATH=tools/kblctl python -m unittest discover -s tests/unit -v
```
