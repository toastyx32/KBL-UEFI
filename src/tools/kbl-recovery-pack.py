#!/usr/bin/env python3
"""Pack the bundled TWRP recovery into a KBL resource blob.

The blob is carried in the boot.img ramdisk. Mu-Silicium's BootShim stashes
the ABL DTB pointer, so the KBL boot manager can find the ramdisk through
/chosen linux,initrd-start/end and read this blob.

Layout (little endian, all offsets relative to the blob start, 4 KiB aligned):

    u32 magic          'KBLR'
    u32 version        1
    u32 total_size
    u32 kernel_off, kernel_size
    u32 initrd_off, initrd_size
    u32 dtb_off, dtb_size
    u32 cmdline_off, cmdline_size
    u32 reserved[5]

Usage: kbl-recovery-pack.py RECOVERY_IMG OUTPUT [--manifest OUTPUT.txt]
"""

import argparse
import struct
import sys
from pathlib import Path

MAGIC = 0x4B424C52  # 'KBLR' as little-endian bytes
VERSION = 1
HEADER = struct.Struct("<11I5I")
ALIGN = 4096


def u32(data, off):
    return struct.unpack_from("<I", data, off)[0]


def cstr(data, off, size):
    raw = data[off:off + size].split(b"\0", 1)[0]
    return raw.decode("ascii", "replace")


def pad(value, align=ALIGN):
    return (value + align - 1) // align * align


def merge_dtbo(dtb, dtbo):
    """Merge the first DTBO entry (the panel overlay ABL would pick) into dtb."""
    import shutil
    import subprocess
    import tempfile

    if not dtbo or not shutil.which("fdtoverlay"):
        return dtb
    try:
        magic, total, hdr, esz, count, eoff, page, ver = struct.unpack_from(">IIIIIIII", dtbo, 0)
        if magic != 0xD7B7AB1E or count == 0:
            return dtb
        size, off, _id, _rev = struct.unpack_from(">IIII", dtbo, eoff)
        with tempfile.TemporaryDirectory() as tmp:
            base = Path(tmp) / "base.dtb"
            over = Path(tmp) / "over.dtbo"
            out = Path(tmp) / "merged.dtb"
            base.write_bytes(dtb)
            over.write_bytes(dtbo[off:off + size])
            if subprocess.run(["fdtoverlay", "-i", str(base), "-o", str(out),
                               str(over)], capture_output=True).returncode != 0:
                print("warning: fdtoverlay failed - using the unmerged DTB",
                      file=sys.stderr)
                return dtb
            return out.read_bytes()
    except (struct.error, OSError) as exc:
        print(f"warning: dtbo merge skipped ({exc})", file=sys.stderr)
        return dtb


def apply_overlay(dtb, overlay):
    """Compile a dtc overlay source and apply it to dtb (None on failure)."""
    import shutil
    import subprocess
    import tempfile

    if not (shutil.which("dtc") and shutil.which("fdtoverlay")):
        print("warning: dtc/fdtoverlay not found - overlay skipped", file=sys.stderr)
        return None

    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "ov.dts").write_text(overlay)
        base = t / "base.dtb"
        base.write_bytes(dtb)
        if subprocess.run(["dtc", "-I", "dts", "-O", "dtb", "-o", str(t / "ov.dtbo"),
                           str(t / "ov.dts")], capture_output=True).returncode != 0:
            print("warning: dtc failed - overlay skipped", file=sys.stderr)
            return None
        if subprocess.run(["fdtoverlay", "-i", str(base), "-o", str(t / "out.dtb"),
                           str(t / "ov.dtbo")], capture_output=True).returncode != 0:
            print("warning: fdtoverlay failed - overlay skipped", file=sys.stderr)
            return None
        return (t / "out.dtb").read_bytes()


HYPERVISOR_OVERLAY = """
/dts-v1/;
/plugin/;
/ {
    fragment@kbl_hypervisor {
        target-path = "/";
        __overlay__ {
            hypervisor {
                #address-cells = <2>;
                #size-cells = <0>;
                compatible = "qcom,haven-hypervisor-1.0", "qcom,haven-hypervisor", "simple-bus";
                qcom,haven-vm {
                    compatible = "qcom,haven-vm-id-1.0", "qcom,haven-vm-id";
                    qcom,vmid = <3>;
                    qcom,vendor = "Qualcomm";
                };
            };
        };
    };
};
"""

# The virtual watchdog bites (resets the phone) when nothing pets it, which
# userspace normally does. Boot-time debugging does not need it.
HH_WDT_OVERLAY = """
/dts-v1/;
/plugin/;
/ {
    fragment@kbl_hh_wdt {
        target-path = "/hypervisor/qcom,hh-watchdog";
        __overlay__ {
            status = "disabled";
        };
    };
};
"""


def hypervisor_fixes(dtb):
    if b"qcom,haven-hypervisor" not in dtb:
        fixed = apply_overlay(dtb, HYPERVISOR_OVERLAY)
        if fixed:
            dtb = fixed
    # The hh-watchdog node stays enabled: the hypervisor watchdog keeps
    # running regardless, and the driver is what pets it.
    return dtb


def set_memory_node(dtb, memory_dtb):
    """Copy /memory from the stock device DTB (the recovery DTB leaves it empty)."""
    import shutil
    import subprocess
    import tempfile

    if not memory_dtb or not memory_dtb.exists() or not shutil.which("fdtget"):
        print("warning: no memory DTB - /memory stays as-is", file=sys.stderr)
        return dtb
    read = subprocess.run(["fdtget", "-t", "x", str(memory_dtb), "/memory", "reg"],
                          capture_output=True, text=True)
    if read.returncode != 0:
        print("warning: cannot read /memory from the stock DTB", file=sys.stderr)
        return dtb
    cells = read.stdout.split()
    with tempfile.NamedTemporaryFile(suffix=".dtb", delete=False) as tmp:
        tmp.write(dtb)
        path = tmp.name
    try:
        subprocess.run(["fdtput", "-t", "x", path, "/memory", "reg", *cells],
                       check=True)
        return Path(path).read_bytes()
    finally:
        Path(path).unlink(missing_ok=True)


def prepare_dtb(dtb, cmdline):
    """Create /chosen placeholders (bootargs, initrd range) with fdtput.

    The runtime handoff only overwrites these in place, so they must exist
    with at least the final size.
    """
    import shutil
    import subprocess
    import tempfile

    if not dtb or not shutil.which("fdtput"):
        print("warning: fdtput not found - bootargs/initrd cannot be set at boot",
              file=sys.stderr)
        return dtb

    with tempfile.NamedTemporaryFile(suffix=".dtb", delete=False) as tmp:
        tmp.write(dtb)
        path = tmp.name
    try:
        subprocess.run(["fdtput", "-c", path, "/chosen"], check=False,
                       capture_output=True)
        subprocess.run(["fdtput", "-t", "x", path, "/chosen",
                        "linux,initrd-start", "0", "0"], check=True)
        subprocess.run(["fdtput", "-t", "x", path, "/chosen",
                        "linux,initrd-end", "0", "0"], check=True)
        subprocess.run(["fdtput", "-t", "s", path, "/chosen", "bootargs",
                        "x" * 8192], check=True)
        return Path(path).read_bytes()
    finally:
        Path(path).unlink(missing_ok=True)


def parse_boot_v2(data):
    """Return (kernel, ramdisk, dtb, cmdline) from a v0-v2 boot image."""
    if data[:8] != b"ANDROID!":
        raise ValueError("not an Android boot image")
    page = u32(data, 36)
    kernel_size = u32(data, 8)
    ramdisk_size = u32(data, 16)
    second_size = u32(data, 24)
    dtbo_size = u32(data, 1632)
    dtb_size = u32(data, 1648)
    cmdline = (cstr(data, 64, 512) + cstr(data, 608, 1024)).strip()

    off = page
    kernel = data[off:off + kernel_size]
    off += pad(kernel_size)
    ramdisk = data[off:off + ramdisk_size]
    off += pad(ramdisk_size)
    off += pad(second_size)
    dtbo = data[off:off + dtbo_size]
    off += pad(dtbo_size)
    dtb = data[off:off + dtb_size]
    return kernel, ramdisk, dtb, cmdline, dtbo


def write_direct_boot(out, data, kernel, ramdisk, dtb, cmdline):
    """Pack the untouched recovery components as a plain boot image.

    ABL boots this exactly like the recovery partition: no Mu, no KBL.
    Used to check that the recovery kernel/ramdisk themselves boot.
    """
    import shutil
    import subprocess
    import tempfile

    if not shutil.which("mkbootimg"):
        print("warning: mkbootimg not found - no direct boot image", file=sys.stderr)
        return

    ka = u32(data, 12)
    ra = u32(data, 20)
    sa = u32(data, 28)
    ta = u32(data, 32)
    pg = u32(data, 36)
    name = data[48:64].split(b"\0")[0].decode("ascii", "replace")

    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        (t / "kernel").write_bytes(kernel)
        (t / "ramdisk").write_bytes(ramdisk)
        (t / "dtb").write_bytes(dtb)
        (t / "out.img").unlink(missing_ok=True)
        cmd = ["mkbootimg", "--kernel", str(t / "kernel"),
               "--ramdisk", str(t / "ramdisk"), "--dtb", str(t / "dtb"),
               "--cmdline", cmdline, "--header_version", "2",
               "--pagesize", str(pg), "--base", "0",
               "--kernel_offset", hex(ka), "--ramdisk_offset", hex(ra),
               "--second_offset", hex(sa), "--tags_offset", hex(ta),
               "--board", name, "-o", str(t / "out.img")]
        if subprocess.run(cmd, capture_output=True).returncode != 0:
            print("warning: mkbootimg failed - no direct boot image", file=sys.stderr)
            return
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_bytes((t / "out.img").read_bytes() + b"SEANDROIDENFORCE")
    print(f"direct boot image: {out}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("recovery", type=Path, help="TWRP recovery.img (boot v2)")
    ap.add_argument("output", type=Path, help="resource blob to write")
    ap.add_argument("--manifest", type=Path, help="optional text manifest")
    ap.add_argument("--direct-boot", type=Path, metavar="IMG",
                    help="also write the untouched recovery as a plain boot image")
    ap.add_argument("--extra-cmdline",
                    default="earlycon=efifb keep_bootcon loglevel=7 initcall_debug "
                            "clk_ignore_unused pd_ignore_unused "
                            "androidboot.bootdevice=1d84000.ufshc "
                            "androidboot.boot_devices=soc/1d84000.ufshc "
                            "androidboot.fstab_suffix=default "
                            "androidboot.baseband=msm "
                            "androidboot.dtbo_idx=2 androidboot.dtb_idx=0 "
                            "androidboot.verifiedbootstate=orange "
                            "androidboot.keymaster=1 "
                            "msm_drm.dsi_display0=ss_dsi_panel_S6E3FC3_AMS646YD01_LO_FHD: "
                            "msm_drm.lcd_id=80000A "
                            "kpti=off rcu_nocbs=0-7 rcupdate.rcu_expedited=1 "
                            "deferred_probe_timeout=10",
                    help="appended to the recovery cmdline (default: %(default)s)")
    ap.add_argument("--base-dtb", type=Path,
                    help="use this DT as the base (e.g. ABL's runtime DT) instead of the recovery DTB")
    ap.add_argument("--cmdline-file", type=Path,
                    help="replace the recovery cmdline with this file's contents")
    ap.add_argument("--no-merge-dtbo", action="store_true",
                    help="do not merge the first recovery DTBO overlay")
    ap.add_argument("--memory-dtb", type=Path,
                    default=Path(__file__).resolve().parents[2] /
                            "external/Mu-Silicium/Resources/DTBs/a52sxq.dtb",
                    help="DTB whose /memory node is copied (the device's real DRAM map)")
    args = ap.parse_args()

    data = args.recovery.read_bytes()
    kernel, ramdisk, dtb, cmdline, dtbo = parse_boot_v2(data)
    if args.direct_boot:
        write_direct_boot(args.direct_boot, data, kernel, ramdisk, dtb, cmdline)
    have_base = args.base_dtb is not None and args.base_dtb.exists()
    if have_base:
        dtb = args.base_dtb.read_bytes()
    if args.cmdline_file is not None and args.cmdline_file.exists():
        cmdline = args.cmdline_file.read_text().strip()
    if args.extra_cmdline:
        cmdline = (cmdline + " " + args.extra_cmdline).strip()
    if not have_base and not args.no_merge_dtbo:
        dtb = merge_dtbo(dtb, dtbo)
    if not have_base:
        dtb = set_memory_node(dtb, args.memory_dtb)
    dtb = hypervisor_fixes(dtb)
    dtb = prepare_dtb(dtb, cmdline)
    if not kernel or not ramdisk:
        sys.exit("recovery image has no kernel/ramdisk")

    payloads = [kernel, ramdisk, dtb, cmdline.encode("ascii") + b"\0"]
    sizes = [len(p) for p in payloads]
    offsets = []
    off = HEADER.size
    for size in sizes:
        offsets.append(off)
        off += pad(size)

    total = off
    header = HEADER.pack(
        MAGIC, VERSION, total,
        offsets[0], sizes[0],
        offsets[1], sizes[1],
        offsets[2], sizes[2],
        offsets[3], sizes[3],
        0, 0, 0, 0, 0,
    )

    blob = bytearray(total)
    blob[:HEADER.size] = header
    for start, payload in zip(offsets, payloads):
        blob[start:start + len(payload)] = payload

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(blob)

    text = (
        f"resource blob: {total} bytes\n"
        f"  kernel  off=0x{offsets[0]:x} size={sizes[0]}\n"
        f"  initrd  off=0x{offsets[1]:x} size={sizes[1]}\n"
        f"  dtb     off=0x{offsets[2]:x} size={sizes[2]}\n"
        f"  cmdline off=0x{offsets[3]:x} size={sizes[3]}: {cmdline}\n"
    )
    print(text, end="")
    if args.manifest:
        args.manifest.write_text(text)


if __name__ == "__main__":
    main()
