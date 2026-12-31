#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""No name on the radio's screen is cut in the middle: some 800 pages in every display style, and the settings with their values stepped
through, in both languages (the simulator's --ellipsis-list; build it first: sm00z/sim-build.sh). Names from the codeplug may be cut, and
the texts of lists that open whole. A name that doesn't fit gets a shorter choice: docs/dev/translating.md.   sm00z/check-cut-names.py"""
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIM = os.path.join(ROOT, "tests/host/out/uiSimW")
STYLES = ("wavex", "tactical", "small", "standard", "modern")
BASE = "chname:Cedar_All zonename:Cedar gpson p25 p25t:2,0,1,1 wait:300 "
# What the scanner's firmware doesn't have (the simulator does), and rows that hold a code's text or a name of the codeplug
NOT_THERE = {"SFR receive", "Recep. SFR"}
CONTENT = re.compile(r"^(Code \d|\d\d?-\d+ |\d\d:\d\d |Patch \d|Enlace \d|XB\d|HARBOR QUEEN$|Local repeaters$|ValleyNet Cedar$)")


def pages():
    with open(os.path.join(ROOT, "sm00z/screens.txt"), encoding="utf-8") as f:
        rows = [(r[0], re.sub(r"style:\w+ ?", "", r[-1])) for r in (l.rstrip("\n").split("|") for l in f if l.strip() and l[0] != "#")]
    rows += [(f"menu{k}", f"{BASE}ok {k} wait:200") for k in range(10)]
    for menu in (6, 7, 8, 9):
        for row in range(24):
            at = f"{BASE}ok {menu} " + "down " * row
            rows.append((f"{menu}-{row}", at + "wait:200"))
            rows += [(f"{menu}-{row}-{r}", at + "ok " + "down " * r + "ok wait:200") for r in range(6)]
            if menu in (6, 7):
                rows += [(f"{menu}-{row}-{r}x{n}", at + "ok " + "down " * r + "ok " * n + "wait:200") for r in range(14) for n in (1, 2, 3, 4, 6)]
    rows += [(s.split(" ", 1)[1], s + " wait:200") for s in ("calls:3 calllog", "calls:3 calllog ok", "calls:3 calllog ctx", "calls:3 recordings", "calls:3 recordings ctx",
                                                             "calls:3 ok 3", "calls:3 ok 3 ok")]
    return rows


def run(lang, style, rows):
    with tempfile.NamedTemporaryFile("w", suffix=".txt") as f:
        f.write("".join(f"{name}|x|style:{style} {script}\n" for name, script in rows))
        f.flush()
        env = dict(os.environ, UI_LANG=lang)
        out = subprocess.run([SIM, "--ellipsis-list", f.name, "240x320i10x5"], capture_output=True, env=env).stdout.decode("latin-1")
    if "texts shortened" not in out:
        return {("the simulator stopped", lang, style): ""}
    cut = {}
    for line in out.splitlines():
        m = re.match(r'\S+ +(\S+) +"(.*)" -> "(.*)"', line)
        if m and m[2] not in NOT_THERE and not CONTENT.match(m[2]):
            cut.setdefault((m[2], lang, style), m[1])
    return cut


def main():
    if not os.path.exists(SIM):
        sys.exit("build the simulator first: sm00z/sim-build.sh")
    rows, cut = pages(), {}
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for c in ex.map(lambda a: run(*a, rows), [(l, s) for l in ("en", "es") for s in STYLES]):
            cut.update(c)
    for (text, lang, style), page in sorted(cut.items()):
        print(f"FAIL {lang}, {style}, page {page}: {text}")
    print(f"{len(rows)} pages in {len(STYLES)} styles and 2 languages: " + (f"{len(cut)} names cut" if cut else "no name is cut"))
    return 1 if cut else 0


if __name__ == "__main__":
    sys.exit(main())
