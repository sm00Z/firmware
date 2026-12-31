#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 The sm00Z Authors
"""Plays a made-up P25 site to a built firmware image and says how many calls it missed or joined late (README.md here).

  tests/emulator/run.py --memory radio.bin [--build build/dm32-scanner] [--runs 4] [--seconds 71] [--scenario 4]
                        [--lead 200] [--pre 0] [--snr 28] [--rolloff 0.25] [--echo 0] [--packets 0] [--jobs 8] [--keep FOLDER] [emulator option ...]

--memory is a radio's whole 16 MB data memory. The editor's tools/data_memory.mjs makes one of a codeplug file; its first channel must follow
the site's talk groups, as the example codeplug's does. What else is on the line goes to the emulator, e.g. monkey=1:5:0.35 or shot=20:home.ppm.
Leaves with 1 when the firmware restarted, stopped or crashed in a run.

--fusion dn, vw or both plays System Fusion calls on one channel instead (the memory from data_memory.mjs --fusion); --tone 127.3 puts a
CTCSS tone under them. A DN call is silent here (its decoder isn't in this project): what counts is that the speaker is turned on for it.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from listing import listing  # noqa: E402

AIR_RX = [ROOT + "/core/" + f for f in ("p25/p25_rx.c", "air/air_softmodem.c", "air/air_framer.c")]	# a recording's receiver
SITE = ["core/p25/p25_unit.c", "core/p25/p25_tsbk.c", "core/fec/*.c", "core/dmr/fec/*.c"]
CONTROL, VOICE = 151002500, (151700000, 151850000)	# the example's Cedar site
FUSION = 446525000	# the channel of data_memory.mjs --fusion
YSF = ["core/ysf/ysf_frame.c", "core/ysf/ysf_call.c", "core/ysf/ysf_pos.c", "core/ysf/ysf_rx.c", "core/air/air_framer.c", "core/fec/*.c",
       "core/dmr/fec/*.c", "core/dmr/ambe/ambeFec.c"]
YSF_ON = ["-D" + x + "=1" for x in ("YSF_HOST_TEST", "CONFIG_YSF", "CONFIG_P25", "CONFIG_DMR", "CONFIG_SUBTONE", "CONFIG_AIR")]
AIR = 0.083	# a call's first voice frame is this long after its start
LATE = 0.7


def programs(out):
    import glob
    cc = ["gcc", "-O2", "-Wall", "-Wextra", "-I" + ROOT + "/core", "-I" + ROOT + "/hal"]
    more = ["-DCONFIG_P25=1", "-DCONFIG_P25_TRUNK=1", *(f for p in SITE for f in glob.glob(ROOT + "/" + p))]
    jobs = [("emu", []), ("picture", [ROOT + "/core/sstv/sstv_rx.c", "-lm"]), ("signal", ["-lm"]), ("site", more), ("air", [*more, *AIR_RX, "-lm"]),
            ("fusion", [*YSF_ON, *(f for p in YSF for f in glob.glob(ROOT + "/" + p))])]
    for name, extra in jobs:
        subprocess.run([*cc, "-o", f"{out}/{name}", f"{HERE}/{name}.c", *extra], check=True)


def sounds(text):
    return [tuple(map(float, x.split()[1:3])) for x in text.splitlines() if x.startswith("snd ")]


def speaker(text, end):
    """when the speaker's amplifier was on"""
    out, on = [], None
    for x in text.splitlines():
        p = x.split()
        if len(p) == 3 and p[1] == "amp":
            if p[2] == "1" and on is None:
                on = float(p[0])
            elif p[2] == "0" and on is not None:
                out.append((on, float(p[0])))
                on = None
    return out + ([(on, end)] if on is not None else [])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--memory", required=True)
    ap.add_argument("--build", default=ROOT + "/build/dm32-scanner")
    ap.add_argument("--runs", type=int, default=4)
    ap.add_argument("--seconds", type=int, default=71)
    ap.add_argument("--scenario", type=int, default=4)
    ap.add_argument("--lead", type=int, default=200)
    ap.add_argument("--pre", type=int, default=0)
    ap.add_argument("--snr", type=float, default=28)
    ap.add_argument("--rolloff", type=float, default=0.25)
    ap.add_argument("--echo", type=float, default=0)
    ap.add_argument("--packets", type=int, default=0)
    ap.add_argument("--fusion", choices=("dn", "vw", "both"))
    ap.add_argument("--tone", type=float, default=0)
    ap.add_argument("--dgid", default="-1")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--keep")
    a, options = ap.parse_known_args()
    d = a.keep or tempfile.mkdtemp(prefix="sm00z-emulator-")
    os.makedirs(d, exist_ok=True)
    programs(d)
    image = a.build + "/rfoundry_dm32"
    listing(image + ".bin", image + ".elf", d + "/image.dis")
    if os.path.getsize(a.memory) != 1 << 24:
        sys.exit(f"{a.memory} is not a 16 MB data memory: node tools/data_memory.mjs in the editor makes one of a codeplug")
    env = {**os.environ, "LEAD": str(a.lead), "PRE": str(a.pre), "MBT": str(a.packets), "IDEN0": str(int(a.packets > 0))}

    def one(seed):
        name = f"{d}/run{seed}"
        if a.fusion:
            subprocess.run([d + "/fusion", name, str(seed), str(a.seconds + 1), a.fusion, a.dgid], check=True)
            subprocess.run([d + "/signal", f"{name}.s16", "1", str(a.snr), str(a.echo), "60", "60", str(seed), "0", "6250", f"{name}.sym"],
                           env={**env, "PULSE": "ysf", "TONE": str(a.tone)}, check=True)
            return play(name, [f"{FUSION}:{name}.s16"])
        subprocess.run([d + "/site", name, str(seed), str(a.seconds + 1), str(a.scenario)], env=env, check=True, stderr=subprocess.DEVNULL)
        for c in range(3):
            subprocess.run([d + "/signal", f"{name}.{c}.s16", str(a.rolloff), str(a.snr), str(a.echo), "60", "60", str(seed * 10 + c), "0",
                            "6250", f"{name}.{c}.sym"], check=True)
        return play(name, [f"{hz}:{name}.{c}.s16" for c, hz in enumerate((CONTROL, *VOICE))])

    def play(name, files):
        r = subprocess.run([d + "/emu", d + "/image.dis", image + ".bin", a.memory, str(a.seconds), "trace=7", *options, *files],
                           env={**os.environ, **({"SAVE": name + ".bin"} if a.keep else {})}, capture_output=True, text=True, errors="replace")
        with open(name + ".txt", "w", encoding="utf-8") as f:
            f.write(r.stdout + r.stderr)
        return r.stdout

    with ThreadPoolExecutor(a.jobs) as ex:
        texts = list(ex.map(one, range(1, a.runs + 1)))
    waits, missed, bad, aired, played = [], 0, 0, 0, 0
    for seed, text in enumerate(texts, 1):
        trouble = [x for x in text.splitlines() if any(w in x for w in ("RESTART", "STOP", "CRASH", "DIVISION BY ZERO")) and "power cut" not in x]
        if trouble or "\nend " not in text:
            bad += 1
            print(f"run {seed}: {trouble[0] if trouble else 'did not end'}")
        heard = speaker(text, a.seconds) if a.fusion else sounds(text)
        with open(f"{d}/run{seed}.calls", encoding="ascii") as f:
            calls = [tuple(map(float, x.split()[:2])) for x in f]
        for start, end in calls:
            if start < 11 or end > a.seconds - 1:	# the radio finds the site first; the last call may be cut off
                continue
            voice = start + AIR
            first = [max(x, voice) - voice for x, y in heard if min(y, end + 0.1) - max(x, voice) > 0.03]
            if first:	# how much of the call after its start was heard: a sound that comes and goes shows here
                waits.append(first[0])
                aired += end - voice - first[0]
                played += sum(max(0, min(y, end) - max(x, voice)) for x, y in heard)
            else:
                missed += 1
    waits.sort()
    n = len(waits) + missed
    print(f"{n} calls: {missed} missed, {sum(w > LATE for w in waits)} joined over {LATE} s late"
          + (f", half within {waits[len(waits) // 2]:.2f} s, the last after {waits[-1]:.2f} s; {100 * played / aired:.1f} % of the "
             "rest heard" if waits else ""))
    print(f"{a.runs} runs, {bad} with a restart or a crash; the files are in {d}")
    return 1 if bad or not n else 0


if __name__ == "__main__":
    sys.exit(main())
