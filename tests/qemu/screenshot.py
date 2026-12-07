#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Drive the KBL QEMU menu over QMP and save screenshots.

Waits for the KBL_MENU_READY marker on the serial log, then takes screenshots
while sending key events: menu -> move down -> open confirmation -> toggle to
Cancel -> back to menu. QEMU must run with a QMP socket and a graphical console
(virtio-gpu / stdvga), even with -display none.
"""

from __future__ import annotations

import argparse
import json
import os
import socket
import struct
import time
import zlib
from pathlib import Path


class Qmp:
    def __init__(self, path: str, timeout: float = 30.0) -> None:
        end = time.time() + timeout
        while True:
            try:
                self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                self.sock.connect(path)
                break
            except OSError:
                if time.time() > end:
                    raise
                time.sleep(0.5)
        self.file = self.sock.makefile("rwb", buffering=0)
        self._read()  # greeting
        self.cmd("qmp_capabilities")

    def _read(self) -> dict:
        line = self.file.readline()
        if not line:
            raise RuntimeError("QMP connection closed")
        message = json.loads(line)
        if "error" in message:
            raise RuntimeError(f"QMP error: {message['error']}")
        return message

    def cmd(self, name: str, **arguments) -> dict:
        request: dict = {"execute": name}
        if arguments:
            request["arguments"] = arguments
        self.file.write((json.dumps(request) + "\n").encode())
        return self._read()

    def close(self) -> None:
        try:
            self.sock.close()
        except OSError:
            pass


def wait_marker(serial: Path, marker: str, timeout: float) -> None:
    end = time.time() + timeout
    while time.time() < end:
        if serial.exists() and marker in serial.read_text(errors="ignore"):
            return
        time.sleep(0.5)
    raise TimeoutError(f"serial marker not seen: {marker}")


def ppm_to_png(data: bytes) -> bytes:
    """Convert a binary PPM (P6) image to PNG using zlib only."""
    fields: list[bytes] = []
    pos = 0
    while len(fields) < 4:
        while pos < len(data) and data[pos : pos + 1].isspace():
            pos += 1
        if data[pos : pos + 1] == b"#":
            while pos < len(data) and data[pos] != 0x0A:
                pos += 1
            continue
        start = pos
        while pos < len(data) and not data[pos : pos + 1].isspace():
            pos += 1
        fields.append(data[start:pos])
    pos += 1  # single whitespace after maxval
    magic, width, height, maxval = fields
    if magic != b"P6" or maxval != b"255":
        raise ValueError("unsupported PPM (expected P6/255)")
    w, h = int(width), int(height)
    pixels = data[pos : pos + w * h * 3]
    if len(pixels) != w * h * 3:
        raise ValueError("truncated PPM")
    raw = b"".join(b"\x00" + pixels[y * w * 3 : (y + 1) * w * 3] for y in range(h))

    def chunk(kind: bytes, payload: bytes) -> bytes:
        return (
            struct.pack(">I", len(payload))
            + kind
            + payload
            + struct.pack(">I", zlib.crc32(kind + payload) & 0xFFFFFFFF)
        )

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )


def screenshot(qmp: Qmp, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        qmp.cmd("screendump", filename=str(path), format="png")
    except RuntimeError:
        ppm = path.with_suffix(".ppm")
        qmp.cmd("screendump", filename=str(ppm))
        path.write_bytes(ppm_to_png(ppm.read_bytes()))
        ppm.unlink()


def send(qmp: Qmp, key: str) -> None:
    qmp.cmd("send-key", keys=[{"type": "qcode", "data": key}])


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--qmp", required=True)
    parser.add_argument("--serial", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--timeout", type=float, default=150.0)
    args = parser.parse_args()

    serial = Path(args.serial)
    out = Path(args.out)
    qmp = Qmp(args.qmp)
    try:
        wait_marker(serial, "KBL_MENU_READY", args.timeout)
        time.sleep(1)
        screenshot(qmp, out / "01-menu.png")

        send(qmp, "down")
        time.sleep(1)
        screenshot(qmp, out / "02-menu-second-entry.png")

        send(qmp, "ret")
        wait_marker(serial, "KBL: confirm", 10)
        time.sleep(1)
        screenshot(qmp, out / "03-confirm-cancel-default.png")

        send(qmp, "down")  # toggle to Boot
        time.sleep(1)
        screenshot(qmp, out / "04-confirm-boot-selected.png")

        send(qmp, "ret")
        wait_marker(serial, "KBL: boot requested", 10)
        time.sleep(1)
        screenshot(qmp, out / "05-boot-message.png")

        send(qmp, "ret")  # dismiss message
        time.sleep(1)
        screenshot(qmp, out / "06-back-to-menu.png")

        send(qmp, "ret")  # confirm again, Cancel is the default
        wait_marker(serial, "KBL: confirm", 10)
        send(qmp, "ret")
        wait_marker(serial, "KBL: cancel", 10)

        qmp.cmd("quit")
    finally:
        qmp.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
