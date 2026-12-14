#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Drive KBL to hand off to a kernel and report the entry state.

With the default marker (KBL_PROBE_OK) the probe kernel's register state is
asserted: EL1, MMU off, DAIF masked, x0 = valid DTB. With any other marker
(e.g. "Linux version" for a real kernel) it just waits for the kernel output
and prints the interesting lines.
"""

from __future__ import annotations

import argparse
import re
import time
from pathlib import Path

from screenshot import Qmp, send, wait_marker


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--qmp", required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--marker", default="KBL_PROBE_OK")
    parser.add_argument("--downs", type=int, default=0)
    parser.add_argument("--timeout", type=float, default=180.0)
    args = parser.parse_args()

    serial = Path(args.serial)
    qmp = Qmp(args.qmp)
    try:
        wait_marker(serial, "KBL_MENU_READY", args.timeout)
        for _ in range(args.downs):
            send(qmp, "down")
            time.sleep(0.3)
        send(qmp, "ret")  # open confirmation for the selected entry
        wait_marker(serial, "KBL: confirm", 15)
        send(qmp, "down")  # Cancel -> Boot
        time.sleep(1)
        send(qmp, "ret")  # arm the handoff
        wait_marker(serial, args.marker, 90)

        log = serial.read_text(errors="ignore")
        if args.marker == "KBL_PROBE_OK":
            el = re.search(r"EL=([0-9a-f]+)", log)
            dtb = re.search(r"DTB=([0-9a-f]+)", log)
            magic = re.search(r"DTB_MAGIC=([0-9a-f]+)", log)
            sctlr = re.search(r"SCTLR_EL1=([0-9a-f]+)", log)
            daif = re.search(r"DAIF=([0-9a-f]+)", log)

            print("probe report:")
            for line in log.splitlines():
                if line.startswith(("KBL", "EL=", "DTB", "SCTLR", "DAIF")):
                    print("  " + line)

            assert el and int(el.group(1), 16) == 1, "probe did not run at EL1"
            # The probe reads the first word of the DTB little-endian, so the FDT
            # magic d0 0d fe ed shows up as 0xedfe0dd0.
            assert magic and int(magic.group(1), 16) in (0xD00DFEED, 0xEDFE0DD0), "x0 is not a DTB"
            assert sctlr and int(sctlr.group(1), 16) & 1 == 0, "MMU still on at entry"
            assert daif and int(daif.group(1), 16) & 0x3C0 == 0x3C0, "DAIF not masked"
            print(f"  x0 DTB = {dtb.group(1) if dtb else '?'}")
            print("handoff checks: OK (EL1, MMU off, DAIF masked, valid DTB)")
        else:
            print(f"kernel marker found: {args.marker}")
            interesting = (
                "Linux version",
                "Booting Linux",
                "Kernel command line",
                "Memory:",
                "initramfs",
                "Kernel panic",
                "Unable to mount",
                "Run /init",
            )
            for line in log.splitlines():
                if any(key in line for key in interesting):
                    print("  " + line.rstrip())

        qmp.cmd("quit")
    finally:
        qmp.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
