#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 The sm00Z Authors
"""The emulator's own test (arith.c): the same sums on this computer and, compiled for the radio's processor, in the emulator.

  tests/emulator/arith.py [the ELF file of a firmware build]

With one it also names each instruction form that build uses and this test doesn't.
"""
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from listing import listing, tool  # noqa: E402

NAMES = ("64-bit sums", "64-bit differences", "64-bit signs", "64-bit sums in three registers", "64-bit products", "32 x 32 to 64 bits",
         "64-bit divisions", "64-bit divisions by a constant", "64-bit shifts", "64-bit comparisons", "bits and shifts", "bit fields",
         "comparisons and branches", "32-bit divisions", "memory", "floating point",
         "rarely used forms")
START = """.section .start,"ax"
.globl _start
_start: lrw r14, 0x0004f000
 lrw r0, main
 jmp r0
.org 0x60
.long __ram_from
.section .ramfunc,"ax"
 rts
"""
MAP = """SECTIONS { . = 0x300C000; .text : { *(.start) *(.text*) *(.rodata*) } __ram_from = .;
.ramfunc 0x10000 : AT(__ram_from) { *(.ramfunc) . = ALIGN(4); }
.data : { *(.data*) } .bss : { *(.bss*) *(COMMON) } }"""


def forms(elf):
    """each instruction of a program with its operands' kinds, and where it is first"""
    out = {}
    for line in subprocess.run([tool("objdump"), "-d", elf], capture_output=True, text=True, check=True).stdout.splitlines():
        p = line.split("\t")
        if not line.startswith(" ") or len(p) < 3 or p[2].strip() in ("push", "pop", "ldm", "stm"):
            continue
        o = re.sub(r"\br\d+", "R", p[3].split("//")[0].strip()) if len(p) > 3 else ""
        out.setdefault((p[2].strip(), re.sub(r"0x[0-9a-f]+|(?<!\w)-?\d+", "#", o)), p[0].strip())
    return out


def main():
    with tempfile.TemporaryDirectory(prefix="arith-") as d:
        for name, text in (("start.s", START), ("map.ld", MAP)):
            with open(f"{d}/{name}", "w", encoding="ascii") as f:
                f.write(text)
        with open(d + "/memory.bin", "wb") as f:
            f.truncate(1 << 24)
        cc = ["gcc", "-O2", "-Wall", "-Wextra", "-ffp-contract=off"]
        subprocess.run([*cc, "-o", d + "/emu", HERE + "/emu.c", "-lm"], check=True)
        subprocess.run([*cc, "-o", d + "/here", HERE + "/arith.c"], check=True)
        right = subprocess.run([d + "/here"], capture_output=True, text=True, check=True).stdout.split()

        def one(level):
            b = f"{d}/{level}"
            flags = [level, "-mcpu=ck803s", "-mlittle-endian", "-mno-high-registers", "-msoft-float", "-ffreestanding"]
            subprocess.run([tool("gcc"), *flags, "-nostartfiles", "-Wl,--no-warn-rwx-segments", "-T", d + "/map.ld", "-o", b + ".elf", d + "/start.s", HERE + "/arith.c",
                            ROOT + "/core/support/div64.c", "-lgcc", "-lc", "-lm", "-lgcc"], check=True)
            subprocess.run([tool("objcopy"), "-O", "binary", b + ".elf", b + ".bin"], check=True)
            listing(b + ".bin", b + ".elf", b + ".dis")
            text = subprocess.run([d + "/emu", b + ".dis", b + ".bin", d + "/memory.bin", "4", "miss=0", "watch=result,64", "watch=result+64,4", "watch=done,4"],
                                  capture_output=True, text=True).stdout
            v = []
            for at in ("result", r"result\+64"):
                seen = re.findall(rf"watch {at} ([0-9a-f ]+)\n", text)
                v += seen[-1].split() if seen else []
            return level, "watch done 01000000" in text, [bytes.fromhex(x)[::-1].hex() for x in v], forms(b + ".elf"), text

        bad, known = 0, {}
        with ThreadPoolExecutor() as ex:
            runs = list(ex.map(one, ("-Os", "-O1", "-O2", "-O3")))
    for level, done, got, f, text in runs:
        known.update(f)
        wrong = [NAMES[i] for i, x in enumerate(right) if i >= len(got) or got[i] != x]
        if not done or wrong:
            bad += 1
            print(f"{level}: {'' if done else 'did not end; '}wrong: {', '.join(wrong)}")
            print("\n".join(x for x in text.splitlines() if "watch" not in x)[-600:])
    if len(sys.argv) > 1:
        for (op, o), at in sorted(forms(sys.argv[1]).items()):
            if (op, o) not in known and not op.startswith("."):
                print(f"not in this test: {op} {o} (at {at})")
    print(f"{len(runs)} builds of {len(NAMES)} groups of sums, {bad} with a wrong one")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
