#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Boot the KBL Recovery ramdisk through KBL and capture screenshots.

Selects the first slot, arms the handoff, waits for the Linux kernel to start
userspace, then captures a series of framebuffer screenshots. TWRP may fail to
fully start under a non-Android kernel; the screenshots and serial log are kept
for diagnosis either way.
"""

from __future__ import annotations

import argparse
import time
from pathlib import Path

from screenshot import Qmp, screenshot, send, wait_marker


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--qmp", required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--timeout", type=float, default=180.0)
    args = parser.parse_args()

    serial = Path(args.serial)
    out = Path(args.out)
    qmp = Qmp(args.qmp)
    try:
        wait_marker(serial, "KBL_MENU_READY", args.timeout)
        send(qmp, "ret")
        wait_marker(serial, "KBL: confirm", 15)
        send(qmp, "down")
        time.sleep(1)
        send(qmp, "ret")

        # The kernel starts with the boot CPU, then userspace. Capture whatever
        # appears, even if TWRP cannot fully start.
        try:
            wait_marker(serial, "Run /init as init process", 90)
        except TimeoutError:
            print("kernel did not reach userspace; capturing the current state")

        for index in range(6):
            time.sleep(5)
            screenshot(qmp, out / f"recovery-{index:02d}.png")

        log = serial.read_text(errors="ignore")
        print("serial tail:")
        for line in log.splitlines()[-25:]:
            print("  " + line.rstrip())

        qmp.cmd("quit")
    finally:
        qmp.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
