#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""Every screen the UI can open is in the build: opening one that isn't reads address 0 (ui_push).

  tools/check_screens.py [--mixes 60] [--seed 3]

Preprocesses core/ui for many sets of the feature picker (each choice alone, everything without it, random ones) and compares
the screens named (SCR_*, other than in a comparison) with the rows of the screen table. No compiler run: about a minute.
"""
import glob
import os
import random
import re
import shlex
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picker  # noqa: E402

ROW = re.compile(r"\[\s*(SCR_\w+)\s*\]\s*=\s*&")
SEEN = re.compile(r"(?:[=!]=\s*|case\s+|\[\s*)SCR_\w+|SCR_\w+\s*[=!]=")	# asked about, not opened
NAME = re.compile(r"\bSCR_\w+")
# Named without its feature, and never opened then: the row that leads there isn't listed, or the code asks for the feature first
ASKED = {"SCR_CRASH_TO": "crash_rows(): with CONFIG_CRASH_REPORT only", "SCR_OFFER": "tool_shown(): with CONFIG_ZONE_SHARE only",
	 "SCR_GPS": "CONFIG_GPS_SKY ? SCR_GPS : SCR_INFO", "SCR_CHANNELS": "hub_select() says so without CONFIG_CHANNEL_LIST"}


def flags(t, on):
    # a folder for each thread: the headers made for one set (the texts) are read while the next set's would be written
    build = f"build/t-screens/{threading.current_thread().name}"
    code, out, err = picker.make([f"BUILD={build}"] + picker.makeargs(t.switches(on)), "-nB")
    line = next((x for x in out.splitlines() if " -c " in x and "ui_menus.c" in x), None)
    if line is None:
        sys.exit(f"no compile command: {err[-600:]}")
    a, keep = shlex.split(line), []
    for i, w in enumerate(a[1:], 1):
        if w[:2] in ("-D", "-I") or a[i - 1] in ("-D", "-I", "-include", "-isystem") or w in ("-include", "-isystem"):
            keep.append(w)
    return a[0], keep


def missing(t, on):
    cc, keep = flags(t, on)
    files = sorted(glob.glob("core/ui/*.c"))
    r = subprocess.run([cc, "-E", "-P", "-std=gnu11", *keep, *files], capture_output=True, text=True)
    if r.returncode:
        return [f"doesn't preprocess: {r.stderr[-300:]}"]
    text = re.sub(r"enum\s*\w*\s*\{[^}]*\bSCR_HOME\b[^}]*\}", "", r.stdout)
    rows = set(ROW.findall(text))
    return sorted(set(NAME.findall(SEEN.sub("", text))) - rows - set(ASKED) - {"SCR_COUNT", "SCR_NONE"})


def main():
    a = sys.argv[1:]
    opt = lambda n, d: int(a[a.index(n) + 1]) if n in a else d
    t, rnd = picker.Table(), random.Random(opt("--seed", 3))
    everything = t.closed(t.placed)
    sets = {f"preset {p}": t.preset(p) for p in picker.TABLE["presets"]} | {"nothing": set(), "everything": everything}
    for s in t.placed:
        sets[f"only {s}"], sets[f"all but {s}"] = t.closed([s]), t.trimmed(everything - {s})
    for i in range(opt("--mixes", 60)):
        share = rnd.choice([.2, .4, .6, .8])
        sets[f"mix {i}"] = t.closed(s for s in t.placed if rnd.random() < share)
    with ThreadPoolExecutor(os.cpu_count() * 3 // 4 or 1) as ex:
        got = dict(zip(sets, ex.map(lambda on: missing(t, on), sets.values())))
    bad = {}
    for n, m in got.items():
        for s in m:
            bad.setdefault(s, []).append(n)
    for s, n in bad.items():
        print(f"FAIL {s}: opened and not built in {len(n)} sets: {', '.join(n[:4])}")
    print(f"{len(sets)} sets, " + (f"{len(bad)} screens missing" if bad else "every screen that can be opened is there"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
