#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 The sm00Z Authors
"""The listing the emulator runs from: every halfword of the image decoded by itself, so nothing depends on where data sits between the
code. Symbols come from the build's ELF file.

  tests/emulator/listing.py image.bin image.elf out.dis
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

BASE = 0x300C000	# where the bootloader puts the image
BRANCH = {"br", "bt", "bf", "bsr"}
BRANCH_ZERO = {"bez", "bnez", "bhsz", "bhz", "blsz", "blz"}


def tool(name):
    """a program of the C-SKY toolchain"""
    return shutil.which("csky-elf-" + name) or os.path.expanduser("~/toolchains/csky-elf/bin/csky-elf-" + name)


def listing(image, elf, out):
    with open(image, "rb") as f:
        b = f.read()
    # a make goal after the build can link the .elf again and leave the .bin: its names are then at other addresses
    subprocess.run([tool("objcopy"), "-O", "binary", elf, out + ".elf.bin"], check=True)
    with open(out + ".elf.bin", "rb") as f:
        if f.read() != b:
            raise SystemExit(f"{image} and {elf} are not of the same build: make it again")
    b += b"\0" * (8 + (-len(b)) % 4)
    count = (len(b) - 6) // 2
    stream = bytearray()
    for h in range(count):	# each one with "mov r0, r0" around it, so that it can't be taken for the second half of another
        w = b[h * 2:h * 2 + 4]
        stream += (b"\x03\x6c" + w + b"\x03\x6c") if h & 1 else (w + b"\x03\x6c\x03\x6c")
    sections = subprocess.run([tool("objdump"), "-h", elf], capture_output=True, text=True, check=True).stdout
    ram = next(line.split() for line in sections.splitlines() if " .ramfunc " in line)
    ram_size, ram_at = int(ram[2], 16), int(ram[3], 16)
    ram_from = struct.unpack_from("<I", b, 0x60)[0]	# the reset code's literal: where it copies the RAM code from
    names = subprocess.run([tool("nm"), "-n", elf], capture_output=True, text=True, check=True).stdout
    done = 0
    with tempfile.TemporaryDirectory(prefix="listing-") as d, open(out, "w", encoding="ascii") as f:
        with open(d + "/s.bin", "wb") as g:
            g.write(stream)
        with open(d + "/t.s", "w", encoding="ascii") as g:
            g.write(".text\n nop\n")
        subprocess.run([tool("gcc"), "-mcpu=ck803s", "-c", d + "/t.s", "-o", d + "/t.o"], check=True)
        subprocess.run([tool("objcopy"), "--update-section", ".text=" + d + "/s.bin", "--strip-all", d + "/t.o", d + "/u.o"], check=True,
                       capture_output=True)
        for line in names.splitlines():
            p = line.split()
            if len(p) > 2 and p[1] in "tTdDbBrR":
                f.write(f"{p[0]} <{p[2]}>:\n")
        dump = subprocess.Popen([tool("objdump"), "-D", "-z", "-j", ".text", "--adjust-vma=0x3000000", d + "/u.o"],
                                stdout=subprocess.PIPE, text=True)
        for line in dump.stdout:
            q = line.rstrip("\n").split("\t")
            if len(q) < 3 or not q[0].endswith(":"):
                continue
            a = int(q[0][:-1], 16) - 0x3000000
            h = a // 8
            if h >= count or a % 8 != (2 if h & 1 else 0):
                continue
            code, mnemonic, ops = q[1].replace(" ", ""), q[2].strip(), q[3] if len(q) > 3 else ""
            note = ops.split("//")[1] if "//" in ops else (q[4] if len(q) > 4 else "")
            ops = ops.split("//")[0].strip()

            def put(at):
                o = ops
                if mnemonic in BRANCH or mnemonic in BRANCH_ZERO:
                    i = o.rfind("0x")
                    o = o[:i] + hex((int(o[i:].split()[0], 16) - 0x3000000 - a + at) & 0xffffffff)
                elif mnemonic == "lrw":	# a constant from the pool behind the code: its value instead of its place
                    m = re.search(r"([0-9a-f]{7,8})\b", note)
                    if not m:
                        return
                    t = int(m.group(1), 16) - 0x3000000 - a + (at - BASE if at >= BASE else ram_from - BASE + at - ram_at)
                    o = o.split(",")[0] + ", " + hex(struct.unpack_from("<I", b, t)[0] if 0 <= t <= len(b) - 4 else 0)
                f.write(f" {at:x}:\t{code}\t{mnemonic}\t{o}\n")

            at = BASE + h * 2
            put(at)
            if ram_from <= at < ram_from + ram_size:
                put(at - ram_from + ram_at)
            done += 1
        dump.wait()
    if done != count:
        sys.exit(f"{image}: {done} of {count} halfwords decoded")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    listing(*sys.argv[1:])
