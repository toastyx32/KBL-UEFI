#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Drive the GPT realistic test: wait for the KBL menu, then quit.

Asserts that KBL found the KBL Store on the 'userdata' GPT partition (mounted
through Ext4Dxe) and enumerated the expected demo slots.
"""

from __future__ import annotations

import argparse
import time
from pathlib import Path

from screenshot import Qmp, send, wait_marker


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--qmp", required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--timeout", type=float, default=300.0)
    args = parser.parse_args()

    serial = Path(args.serial)
    qmp = Qmp(args.qmp)
    try:
        wait_marker(serial, "KBL_MENU_READY", args.timeout)
        log = serial.read_text(errors="ignore")
        print("KBL serial log:")
        for line in log.splitlines():
            if line.startswith("KBL"):
                print("  " + line)

        assert "Ext4Dxe.efi loaded" in log or "F2fsDxe.efi loaded" in log, "no filesystem driver loaded"
        assert "KBL: store on 'userdata'" in log, "store not found on the userdata partition"
        for slot in ("demo-a", "stock", "nodata"):
            assert f"slot {slot} " in log, f"slot {slot} not enumerated"
        assert "slot stock (OS 1, DATA 1)" in log, "stock slot should have OS and DATA"
        assert "slot nodata (OS 1, DATA 0)" in log, "nodata slot should be flagged as data-less"
        assert "super: STOCK partition" in log, "stock slot super tag not detected"

        send(qmp, "q")  # leave the menu
        time.sleep(1)
        qmp.cmd("quit")
        print("GPT realistic test: OK (store on userdata, slots enumerated)")
    finally:
        qmp.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
