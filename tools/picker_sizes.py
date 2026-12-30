#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""What each feature of the picker takes, from many real builds (docs/dev/feature-picker.md): the bars of the CPS.

  tools/picker_sizes.py <build folder> <out.json> [--mixes 240] [--seed 21] [--jobs 8]

Builds each choice alone, everything without it, and random sets (each in the build folder, kept: one that is there and built isn't built again), task stacks
enlarged where they need it, and finds the sizes that explain all of them best. A feature's size depends on what it is
built with, so the sum of them is off by a little: "usual_error" is how much for the middle one of the sets, "error" for
the worst, each guessed from the others. The compiler has the last word.
"""
import json
import os
import random
import sys
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picker  # noqa: E402


def solve(a, b):
    """a x = b by elimination"""
    n = len(b)
    m = [r[:] + [v] for r, v in zip(a, b)]
    for i in range(n):
        p = max(range(i, n), key=lambda r: abs(m[r][i]))
        m[i], m[p] = m[p], m[i]
        for r in range(i + 1, n):
            f = m[r][i] / m[i][i]
            if f:
                m[r] = [x - f * y for x, y in zip(m[r], m[i])]
    x = [0.0] * n
    for i in reversed(range(n)):
        x[i] = (m[i][n] - sum(m[i][j] * x[j] for j in range(i + 1, n))) / m[i][i]
    return x


def fit(rows, y, soft=0.6):
    """The sizes, held a little towards 0, so one that always comes with another doesn't run away"""
    n = len(rows[0])
    a = [[sum(r[i] * r[j] for r in rows) + (soft if i == j and i else 0) for j in range(n)] for i in range(n)]
    return solve(a, [sum(r[i] * v for r, v in zip(rows, y)) for i in range(n)])


def main():
    a = sys.argv[1:]
    if len(a) < 2:
        print(__doc__)
        return 2
    opt = lambda n, d: int(a[a.index(n) + 1]) if n in a else d
    t, rnd = picker.Table(), random.Random(opt("--seed", 21))
    sets = {f"preset-{p}": t.preset(p) for p in picker.TABLE["presets"]}
    sets["everything"] = t.closed(t.placed)
    for n, i in t.items.items():		# each choice alone, and left out of everything
        sets[f"only-{n}"] = t.closed(i["main"] + i["parts"])
        sets[f"without-{n}"] = t.trimmed(sets["everything"] - set(i["main"] + i["parts"]))
    for i in range(opt("--mixes", 240)):
        share = rnd.choice([.3, .6, .8, .9, .95])		# more of the large ones: near the limit the guess matters
        pick = [s for s in t.placed if rnd.random() < share]
        sets[f"mix-{i}"] = t.closed(pick) if rnd.random() < .5 else t.trimmed(pick)

    def one(item):
        name, on = item
        keep = os.path.join(a[0], name + ".json")
        if os.path.exists(keep):
            with open(keep, encoding="utf-8") as f:
                r = json.load(f)
            if r["on"] == sorted(on) and "FLASH" in r:
                return r
        r = {"on": sorted(on), **picker.built(os.path.join(a[0], name), on, 4)}
        with open(keep, "w", encoding="utf-8") as f:
            json.dump(r, f)
        return r

    os.makedirs(a[0], exist_ok=True)
    with ThreadPoolExecutor(opt("--jobs", 8)) as ex:
        got = list(ex.map(one, sets.items()))
    bad = [n for n, r in zip(sets, got) if "FLASH" not in r]
    if bad:
        sys.exit(f"didn't build: {bad}")
    warned = {n: r["warnings"] for n, r in zip(sets, got) if r["warnings"]}
    for n, w in warned.items():
        print(n, *w, sep="\n  ")
    out = {"about": "Made by tools/picker_sizes.py from real builds: not edited by hand", "builds": len(got),
           "size": {k.lower(): got[0]["size"][k] for k in ("FLASH", "RAM")}, "sizes": {s: [0, 0] for s in t.placed}, "error": [0, 0], "usual_error": [0, 0], "base": [0, 0]}
    rows = [[1.0] + [float(s in r["on"]) for s in t.placed] for r in got]
    for k, mem in enumerate(("FLASH", "RAM")):
        y = [float(r[mem]) for r in got]
        x = fit(rows, y)
        out["base"][k] = round(x[0])
        for s, v in zip(t.placed, x[1:]):
            out["sizes"][s][k] = round(v)
        off = []
        for part in range(10):
            w = fit([r for i, r in enumerate(rows) if i % 10 != part], [v for i, v in enumerate(y) if i % 10 != part])
            for i in range(part, len(rows), 10):
                off.append(abs(sum(p * q for p, q in zip(rows[i], w)) - y[i]))
        off.sort()
        out["error"][k], out["usual_error"][k] = round(off[-1]), round(off[len(off) // 2])
    out["presets"] = {p: [got[i]["FLASH"], got[i]["RAM"]] for i, p in enumerate(picker.TABLE["presets"])}
    with open(a[1], "w", encoding="utf-8") as f:
        json.dump(out, f, indent=1)
        f.write("\n")
    print(f"{len(got)} builds; the worst guess is off by {out['error'][0]} bytes of flash, {out['error'][1]} of RAM")
    return 1 if warned else 0


if __name__ == "__main__":
    sys.exit(main())
