#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""The feature picker's table (config/picker.json, docs/dev/feature-picker.md) against the build.

  tools/picker.py check [--mixes 400] [--seed 1]    every switch is placed once, and what the table says a feature needs
                                                    is what the build's rules say: each need alone, and random mixes
  tools/picker.py args <item or SWITCH> ...         the make arguments for these choices, with all they need
  tools/picker.py preset <name>                     the same for a preset
  tools/picker.py build <BUILD dir> <item or SWITCH>... | preset <name> | code <a build code of the CPS>
                                                    builds that firmware, its task stacks measured and enlarged where
                                                    this set needs it, and says how full it is (0: it can be used)

A rule is a $(error) in config/features.mk or an #error in core/config.h. Nothing is compiled for the radio here.
"""
import json
import os
import random
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


with open(os.path.join(ROOT, "config/picker.json"), encoding="utf-8") as f:
    TABLE = json.load(f)


class Table:
    def __init__(self):
        self.t = TABLE
        self.core = set(self.t["core"])
        self.always = self.core - set(self.t["follows"])	# in every build; the other core switches follow a choice
        self.needs, self.follows = self.t["needs"], self.t["follows"]
        self.instead = self.t["instead"]	# a switch only for builds without the other
        self.items = {i["id"]: i for g in self.t["groups"] for i in g["items"]}
        self.placed = [s for i in self.items.values() for s in i["main"] + i["parts"]]	# in the page's order

    def unmet(self, on, s):
        """What switch s still lacks in the set on: names, or a list for any one of several"""
        have = on | self.always
        return [n for n in self.needs.get(s, []) if (n not in have if isinstance(n, str) else not set(n) & have)]

    def closed(self, want):
        """want and everything it needs; of several that would do, the first the page lists"""
        on = set(want)
        while True:
            more = {n if isinstance(n, str) else min(n, key=self.placed.index) for s in on for n in self.unmet(on, s)}
            if not more:
                return on - {s for s, other in self.instead.items() if other in on}
            on |= more

    def trimmed(self, want):
        """want without what lacks something it needs"""
        on = set(want)
        while True:
            bad = {s for s in on if self.unmet(on, s) or self.instead.get(s) in on}
            if not bad:
                return on
            on -= bad

    def coded(self, code):
        """The set a build code of the CPS says: choices by name, -SWITCH a part left out"""
        words = code.split()
        ids = {w for w in words if w in self.items}
        off = {w[1:] for w in words if w[0] == "-"}
        wrong = [w for w in words if w not in ids and w != "none" and w[1:] not in self.placed]
        if wrong or not words:
            sys.exit(f"not in this version's table: {' '.join(wrong) or 'an empty code'}")
        owner = {s: i for i, it in self.items.items() for s in it["main"] + it["parts"]}
        while True:
            main = self.closed(s for i in ids for s in self.items[i]["main"])
            more = {owner[s] for s in main} - ids
            if not more:
                return self.trimmed(main | {p for i in ids for p in self.items[i]["parts"]} - off)
            ids |= more

    def preset(self, name):
        return self.closed(s for i in self.items.values() if name in i["presets"] for s in i["main"] + i["parts"])

    def switches(self, on):
        """Every switch the choices settle: name -> y or n"""
        out = {s: "y" if s in on else "n" for s in self.placed}
        out.update({s: "y" if all(n in on for n in need) else "n" for s, need in self.follows.items()})		# (on choices only)
        return out


def make(args, *goals):
    r = subprocess.run(["make", "-s", "BOARD=" + TABLE["board"], "VARIANT=" + TABLE["variant"], *args, *goals], cwd=ROOT, capture_output=True, text=True)
    return r.returncode, r.stdout, r.stderr


def makeargs(sw):
    return [f"CONFIG_{k}={v}" for k, v in sw.items()]


def refused(sw):
    """The build's own word on a set of switches: None when it takes them, else its message"""
    code, out, err = make(makeargs(sw), "print-vars", "VARS=FEATURE_DEFS")
    if code:
        m = re.search(r"\*\*\* (.*)", err)
        return m[1] if m else err[-300:]
    defs = out.split("=", 1)[1].split()
    r = subprocess.run(["cc", "-fsyntax-only", "-xc", "-", "-Icore", *defs], input='#include "config.h"\n', cwd=ROOT,
                       capture_output=True, text=True)
    m = re.search(r"#error (.*)", r.stderr)
    return None if r.returncode == 0 else m[1] if m else r.stderr[-300:]


def check(mixes, seed):
    t, bad = Table(), []
    code, out, _ = make([], "print-config")
    built = {k for k, v in (l.split("=") for l in out.split()) if v == "y"}
    names = {l.split("=")[0] for l in out.split()}
    if len(set(t.placed)) != len(t.placed):
        bad.append(f"placed twice: {sorted(s for s in set(t.placed) if t.placed.count(s) > 1)}")
    if t.core & set(t.placed):
        bad.append(f"both core and a choice: {sorted(t.core & set(t.placed))}")
    if built - t.core - set(t.placed):
        bad.append(f"in the build and not in the table: {sorted(built - t.core - set(t.placed))}")
    if (t.core | set(t.placed)) - names:
        bad.append(f"no such switch: {sorted((t.core | set(t.placed)) - names)}")
    if t.core - built:
        bad.append(f"core, and not in the build: {sorted(t.core - built)}")
    if t.preset("all") != built - t.core:
        bad.append(f"the first preset is not the released firmware: {sorted(t.preset('all') ^ (built - t.core))}")
    odd = {n for need in t.follows.values() for n in need} - set(t.placed)
    if odd or set(t.follows) - t.core:
        bad.append(f"follows: only core switches, and only choices: {sorted(odd | set(t.follows) - t.core)}")
    # each need alone: with everything else on, what lacks it must be refused, core switches too
    everything, cases = t.closed(t.placed), []
    whole = Table()
    whole.always = set()
    every = whole.trimmed(everything | t.core)
    for s in t.needs:
        for n in t.needs[s]:
            gone = {n} if isinstance(n, str) else set(n)
            left = whole.trimmed(every - gone) | {s}
            cases.append((f"{s} without {n}", {x: "y" if x in left else "n" for x in t.placed + sorted(t.core)}, s not in t.t["unruled"]))
    rnd = random.Random(seed)
    for i in range(mixes):
        share = rnd.choice([.2, .4, .6, .8, .95])
        pick = {s for s in t.placed if rnd.random() < share}
        cases.append((f"mix {i}", t.trimmed(pick) if i % 2 else t.closed(pick), False))
    for s in t.placed:
        cases.append((f"only {s}", t.closed([s]), False))
        cases.append((f"all but {s}", t.trimmed(everything - {s}), False))
    cases += [(f"preset {p}", t.preset(p), False) for p in t.t["presets"]] + [("nothing", set(), False), ("everything", everything, False)]
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for (name, on, want), said in zip(cases, ex.map(lambda c: refused(c[1] if isinstance(c[1], dict) else t.switches(c[1])), cases)):
            if want and said is None:
                bad.append(f"{name}: the build takes it, so the table asks for too much")
            elif not want and said:
                bad.append(f"{name}: refused: {said}")
    for b in bad:
        print("FAIL", b)
    print(f"{len(t.items)} choices of {len(t.placed)} switches, {len(t.always)} always there, {len(t.follows)} with a choice; {len(cases)} sets tried; "
          + (f"{len(bad)} problems" if bad else "all passed"))
    return 1 if bad else 0


def stack_defines(figures):
    """The defines for larger stacks that a build's figures (stack_check.py --json) ask for: empty when all are fine.
    None when one is over that has no define"""
    s, out, extra = TABLE["stacks"], [], 0
    for t in figures["tasks"] + [figures["irq"]]:
        if t["free"] is None:
            return None
        if t["free"] >= (s["free"] if t["name"] in s["tasks"] else 0):
            continue
        if t["name"] not in s["tasks"]:
            return None
        define, words = s["tasks"][t["name"]]
        more = -(-(s["free"] - t["free"]) // (4 * s["step"])) * s["step"]
        out.append(f"-D{define}={words + more}")
        extra += 4 * more
    return out + [f"-D{s['heap']}={extra}"] if out else []


def built(folder, on, jobs=0, more=()):
    """Builds a set, its stacks enlarged where needed: {FLASH, RAM (bytes used), size, stacks, warnings}, or {error}"""
    args, stacks = [f"BUILD={folder}", f"-j{jobs or os.cpu_count()}"] + makeargs(Table().switches(on)) + list(more), []
    said = set()		# the compiler's warnings: any is a fault of the source
    figures = os.path.join(folder, "stacks.json")
    for turn in range(2):
        a = args + (["STACK_DEFS=" + " ".join(stacks)] if stacks else [])
        code, out, err = make(a)
        if code:
            over = re.findall(r"region .(\w+). overflowed by (\d+) bytes", err)
            return {"error": "\n".join(f"too big: {n} by {b} bytes" for n, b in over) or err[-2000:]}
        said |= set(re.findall(r"^\S+:\d+:\d+: (?:warning: .*)", err, re.M))
        code, out2, err = make(a, "stack-check", f"STACK_CHECK_ARGS=--json {figures}")
        if not os.path.exists(figures):
            return {"error": f"no stack check: {(out2 + err)[-600:]}"}
        with open(figures, encoding="utf-8") as f:
            want = stack_defines(json.load(f))
        if want == []:
            break
        if want is None or turn:
            return {"error": "a task's stack doesn't fit"}
        stacks = want
    unit = lambda v, u: int(v) * (1024 if u == "KB" else 1)
    lines = re.findall(r"(\w+):\s+(\d+) (B|KB)\s+(\d+) (B|KB)", out)
    return {**{n: unit(v, u) for n, v, u, _, _ in lines}, "size": {n: unit(v, u) for n, _, _, v, u in lines}, "stacks": stacks,
            "warnings": sorted(said)}


def build(folder, on):
    r = built(folder, on)
    if "error" in r:
        print(r["error"])
        return 1
    short = 0
    for n, least in (("FLASH", TABLE["room"]["flash"]), ("RAM", TABLE["room"]["ram"])):
        free = r["size"][n] - r[n]
        short += free < least
        print(f"{n}: {r[n]} bytes used, {free} free" + (f", {least - free} too few" if free < least else
                                                        ", little room left" if n == "FLASH" and free < TABLE["room"]["flash_note"] else ""))
    print("larger stacks: " + (" ".join(r["stacks"]) or "none"))
    return 1 if short else 0


def main():
    a = sys.argv[1:]
    opt = lambda n, d: int(a[a.index(n) + 1]) if n in a else d
    if a[:1] == ["check"]:
        return check(opt("--mixes", 400), opt("--seed", 1))
    t = Table()
    if a[:1] == ["codes"]:		# the sets of many codes, one a line: for the editor's tools/check_choices.mjs
        print("\n".join(",".join(sorted(t.coded(line))) for line in sys.stdin.read().splitlines()))
        return 0
    chosen = lambda x: t.preset(x[1]) if x[0] == "preset" else t.coded(" ".join(x[1:])) if x[0] == "code" else t.closed(s for n in x for s in (t.items[n]["main"] + t.items[n]["parts"] if n in t.items else [n]))
    if a[:1] == ["build"] and len(a) > 2:
        return build(a[1], chosen(a[2:]))
    if a[:1] == ["preset"] and len(a) == 2:
        print(" ".join(makeargs(t.switches(t.preset(a[1])))))
    elif a[:1] == ["args"] and len(a) > 1:
        print(" ".join(makeargs(t.switches(chosen(a[1:])))))
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
