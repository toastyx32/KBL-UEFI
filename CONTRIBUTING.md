# Contributing

## Before you flash anything

- Read `docs/PLAN.md` and `docs/DEVICE-a52sxq.md`.
- Never test on a device without a verified stock-firmware restore path.
- Never flash both A/B slots.

## Code

- C: EDK2 style, 2-space indent, SPDX header on every file.
- Python: 4-space indent, stdlib only for `kblctl` unless discussed.
- Keep the UEFI stage single-core: no MP services, no PSCI CPU_ON/CPU_OFF.
- Do not add a sidecar metadata file to the KBL Store; metadata goes inside the images.

## Commits

Conventional-ish prefixes: `kbl:`, `shim:`, `recovery:`, `tools:`, `docs:`, `ci:`.
One logical change per commit.

## Tests

Run `python -m unittest discover -s tests/unit -v` before opening a PR. Hardware-dependent
changes need the QEMU result and (if possible) the device log.
