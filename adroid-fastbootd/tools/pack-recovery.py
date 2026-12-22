#!/usr/bin/env python3
"""Pack an (A)droid Bootloader fastbootd recovery image as an m1n1 boot.bin.

Produces a file that paulsmir/windows-on-m1's `scripts/install-esp.sh`
installs verbatim (it is format-agnostic: backup -> sibling -> rename):

    install-esp.sh install --disk diskXsY --image adroid-recovery-boot.bin
    install-esp.sh restore --disk diskXsY      # rolls back to their boot.bin

Format — the standard upstream m1n1 stage-2 payload sequence (the same one
Asahi Linux boots with), NOT the ASIWINGU wrapper (that is windows-on-m1's
own manifest for their m1n1_windows fork loading the Mu FD). Payloads are
byte-contiguous; m1n1's payload.c scanner recognises each by magic:

    m1n1 macho
    FDT blob                      (Linux dtb; optional, m1n1 keeps its own)
    "m1n1_initramfs" + u32le size + cpio data
    var lines                     (name=value\n — chosen.*, boot=, etc.)
    kernel Image                  ("ARM\\x64" at +0x38) — MUST be last

Order matters: the kernel terminates the scan, so everything else goes
before it. The kernel payload does not need 2 MiB alignment in the file —
payload.c relocates it to a KERNEL_ALIGN boundary itself.

Example:

    pack-recovery.py \
        --m1n1 m1n1-stage2.macho \
        --dtb j313.dtb \
        --initramfs fastbootd-initramfs.cpio \
        --kernel Image \
        --var 'chosen.bootargs=console=tty0 panic=30' \
        -o adroid-recovery-boot.bin
"""

import argparse
import struct
import sys

INITRAMFS_MAGIC = b"m1n1_initramfs"
KERNEL_MAGIC_OFF = 0x38
KERNEL_MAGIC = b"ARM\x64"
FDT_MAGIC = b"\xd0\x0d\xfe\xed"


def die(msg):
    sys.exit(f"pack-recovery: error: {msg}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--m1n1", required=True, help="stage-2 m1n1 macho binary")
    ap.add_argument("--dtb", action="append", default=[],
                    help="FDT blob to append (repeatable)")
    ap.add_argument("--initramfs", action="append", default=[],
                    help="cpio archive; wrapped in m1n1_initramfs header (repeatable)")
    ap.add_argument("--var", action="append", default=[], metavar="NAME=VALUE",
                    help="payload variable line, e.g. chosen.bootargs=... (repeatable)")
    ap.add_argument("--kernel", required=True, help="kernel Image (must end the image)")
    ap.add_argument("--compress", action="store_true",
                    help="gzip the kernel payload (m1n1 decompresses in place)")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()

    out = bytearray()

    m1n1 = open(args.m1n1, "rb").read()
    out += m1n1

    for path in args.dtb:
        blob = open(path, "rb").read()
        if not blob.startswith(FDT_MAGIC):
            die(f"{path}: not an FDT blob (bad magic)")
        out += blob

    for path in args.initramfs:
        blob = open(path, "rb").read()
        # bare cpio starts with "07070[12]"; gzipped cpio is also fine since
        # m1n1 decompresses then re-scans — but the initramfs wrapper header
        # is what marks the region, so keep it uncompressed on the outside.
        out += INITRAMFS_MAGIC + struct.pack("<I", len(blob)) + blob

    for var in args.var:
        if "=" not in var or "\n" in var:
            die(f"--var must be NAME=VALUE without newline: {var!r}")
        out += var.encode() + b"\n"

    kernel = open(args.kernel, "rb").read()
    if len(kernel) < KERNEL_MAGIC_OFF + len(KERNEL_MAGIC):
        die(f"{args.kernel}: too short for a kernel Image ({len(kernel)} bytes)")
    if kernel[KERNEL_MAGIC_OFF:KERNEL_MAGIC_OFF + 4] != KERNEL_MAGIC:
        die(f"{args.kernel}: no ARM64 kernel magic at +0x38")
    if args.compress:
        import gzip
        kernel = gzip.compress(kernel)
    out += kernel

    with open(args.output, "wb") as f:
        f.write(out)

    import hashlib
    print(f"wrote {args.output}: {len(out)} bytes")
    print(f"sha256 {hashlib.sha256(out).hexdigest()}")


if __name__ == "__main__":
    main()
