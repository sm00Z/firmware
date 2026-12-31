#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""The commands that build the firmware for any choices of the feature picker (config/picker.json), for a program that
builds without make: the CPS (docs/dev/feature-picker.md).

  tools/picker_recipe.py <out.json> [--mixes 250] [--seed 2] [make variable=value ...]

Learned from make's own commands (make -n) for every feature alone, left out, and random mixes, then the commands the
recipe gives are compared with make's, word for word, for those and as many mixes it hasn't seen. A rule is a list of
conditions that must all hold, each a list of switches of which one is enough: [] always, null never. In the words, @ is
the build directory and % the list of features left out. The headers the build writes itself come along, each with the
texts it can have: the first one whose rule holds. Give the version (RFOUNDRY_VERSION, RFOUNDRY_GIT_TIME, RFOUNDRY_RELEASE).
"""
import json
import os
import random
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from itertools import combinations

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import picker  # noqa: E402

PROGRAMS = ("gcc", "objcopy")


def commands(table, on, more):
    """make's commands for a set of choices: the words of each, the features it says are left out, the headers it wrote"""
    with tempfile.TemporaryDirectory() as d:
        r = subprocess.run(["make", "-n", "BOARD=" + picker.TABLE["board"], "VARIANT=" + picker.TABLE["variant"], "BUILD=" + d, *more,
                            *picker.makeargs(table.switches(on))], cwd=picker.ROOT, capture_output=True, text=True)
        if r.returncode:
            sys.exit(f"make refused a set the table allows: {r.stderr[-500:]}")
        out, off = [], None
        for line in r.stdout.replace("\\\n", " ").split("\n"):
            w = shlex.split(line, comments=True) if line.strip().startswith(("/", "csky", "arm")) else []
            name = os.path.basename(w[0]).rsplit("-", 1)[-1] if w else ""
            if name not in PROGRAMS:
                continue
            w = [name] + [x.replace(d, "@") for x in w[1:]]
            for i, x in enumerate(w):
                if x.startswith("-DRFOUNDRY_FEATURES_OFF="):
                    off = x.split("=", 1)[1].strip('"').split(",")
                    w[i] = '-DRFOUNDRY_FEATURES_OFF="%"'
            out.append(w)
        made = {}
        for name in os.listdir(os.path.join(d, "gen")):
            with open(os.path.join(d, "gen", name), encoding="utf-8") as f:
                made["gen/" + name] = f.read().replace(d, "@")
        return out, off, made


def holds(rule, on):
    return rule is not None and all(any(s in on for s in some) for some in rule)


def learn(what, present, sets, names, needed=True):
    """The simplest rule that says when something is there"""
    yes = [s for s, p in zip(sets, present) if p]
    no = [s for s, p in zip(sets, present) if not p]
    if not yes or not no:
        return [] if yes else None
    must = [n for n in names if all(n in s for s in yes)]
    enough = [n for n in names if not any(n in s for s in no)]
    tries = [[[n]] for n in must] + ([[enough]] if enough else []) + [[[a], [b]] for a in must for b in must if a < b]
    tries += [[[m], some] for m in must for some in [[n for n in names if n != m and not any(m in s and n in s for s in no)]] if some]
    for rule in tries:
        if all(holds(rule, s) for s in yes) and not any(holds(rule, s) for s in no):
            return rule
    if not needed:
        return None
    sys.exit(f"no simple rule for {what}: always with {must}, enough alone {enough}")


def deciding(texts, sets, names):
    """The fewest switches that decide the text: any two sets with other texts differ in one of them. None: more than six"""
    names, first = set(names), {}
    for t, s in zip(texts, sets):
        first.setdefault((t, frozenset(s & names)), None)
    apart = sorted((a ^ b for (t, a), (u, b) in combinations(first, 2) if t != u), key=len)
    best = None

    def look(chosen):
        nonlocal best
        if best is not None and len(chosen) >= len(best) or len(chosen) > 6:
            return
        open_one = next((d for d in apart if not d & chosen), None)
        if open_one is None:
            best = chosen
            return
        for n in sorted(open_one):
            look(chosen | {n})
    look(frozenset())
    return best


def by_switches(what, texts, sets, names):
    """The texts of something that several switches decide together, the one for the most of them first"""
    which = deciding(texts, sets, names) or sys.exit(f"no simple rules for the texts of {what}")
    seen = {frozenset(s & which): t for t, s in zip(texts, sets)}
    if len(seen) != 1 << len(which):
        sys.exit(f"{what}: {len(seen)} of the {1 << len(which)} mixes of {sorted(which)} seen: more sets are needed (--mixes)")
    return [[t, [[n] for n in sorted(on)]] for on, t in sorted(seen.items(), key=lambda x: (-len(x[0]), sorted(x[0])))]


def one_of(what, texts, sets, names):
    """[text, rule] for each text something can have, to be tried in this order"""
    out, left = [], list(range(len(sets)))
    while left:
        for x in sorted({texts[i] for i in left}):
            rule = learn(what, [texts[i] == x for i in left], [sets[i] for i in left], names, False)
            if rule is not None:
                break
        else:
            return by_switches(what, texts, sets, names)
        out.append([x, rule])
        left = [i for i in left if texts[i] != x]
    return out


def one_order(what, rows):
    """The one order all rows agree with: in the link it decides the image"""
    before, first = {}, {}
    for r in rows:
        for i, x in enumerate(r):
            before.setdefault(x, set()).update(r[max(0, i - 1):i])
            first[x] = max(first.get(x, 0), i)
    order, done = [], set()
    while len(order) < len(before):
        ready = [x for x in before if x not in done and before[x] <= done]
        if not ready:
            sys.exit(f"{what}: no one order for all choices")
        x = min(ready, key=lambda x: (first[x], x))
        order.append(x)
        done.add(x)
    return order


def is_switch(w):
    return w.startswith("-DCONFIG_") and w.endswith(("=0", "=1"))


def build(recipe, on):
    """The commands for a set of switches that are on, as the CPS makes them (electron/builder/build.js)"""
    def words(line):
        out = []
        for w, rule in line:
            if rule == "switch":
                out.append(f"-DCONFIG_{w}={int(holds(recipe['switches'][w], on))}")
            elif holds(rule, on):
                out.append(w)
        return out
    kinds = {k: words(v) for k, v in recipe["kinds"].items()}
    units = [u for u in recipe["units"] if holds(u["when"], on)]
    made = [kinds[u["kind"]] + words(u["more"]) + ["-c", u["source"], "-o", u["object"]] for u in units]
    link = [x for w in recipe["link"] for x in ([u["object"] for u in units] if w == "*" else [w])]
    texts = {k: next(x for x, rule in v if holds(rule, on)) for k, v in recipe["headers"].items()}
    return made + [link, recipe["image"]], [x for x in recipe["off"] if x not in on], texts


def main():
    a = sys.argv[1:]
    if not a or a[0].startswith("-"):
        print(__doc__)
        return 2
    opt = lambda n, d: int(a[a.index(n) + 1]) if n in a else d
    t, rnd, mixes, more = picker.Table(), random.Random(opt("--seed", 2)), opt("--mixes", 250), [x for x in a[1:] if "=" in x]

    def mix():
        share = rnd.choice([.1, .3, .5, .7, .9])
        pick = [s for s in t.placed if rnd.random() < share]
        return t.closed(pick) if rnd.random() < .5 else t.trimmed(pick)

    known = [set(), t.closed(t.placed)] + [t.closed([s]) for s in t.placed] + [t.trimmed(set(t.placed) - {s}) for s in t.placed] + [mix() for _ in range(mixes)]
    known += [t.closed(need) for need in t.follows.values() if len(need) > 1]		# what comes with two choices, with nothing else on
    with open(os.path.join(picker.ROOT, "Makefile"), encoding="utf-8") as f:	# the features whose texts can be left out: every mix of them
        texts = re.findall(r"\$\(filter y,\$\(CONFIG_(\w+)\)\),,--without-", f.read())
    known += [t.trimmed(set(t.placed) - set(off)) for n in range(2, len(texts) + 1) for off in combinations(texts, n)]
    fresh = [mix() for _ in range(mixes)]
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        said = list(ex.map(lambda on: commands(t, on, more), known + fresh))
    sets, n = [{k for k, v in t.switches(on).items() if v == "y"} for on in known + fresh], len(known)
    names = t.placed + list(t.follows)

    # each compile command, by its source: its kind (what it shares with its likes), and the words of its own
    by = [{c[c.index("-c") + 1]: c for c in s[0] if "-c" in c} for s in said[:n]]
    order = one_order("the link", [[x[:-1] + "o" for x in s[0][-2] if x.endswith(".o")] for s in said[:n]])
    source = {c[c.index("-o") + 1]: x for b in by for x, c in b.items()}
    recipe = {"about": "Made by tools/picker_recipe.py: not edited by hand", "format": 2, "kinds": {}, "switches": {}, "units": [], "off": []}

    def kind(c):
        return "asm" if not any(w.startswith("-std=") for w in c) else "third" if "-w" in c else "app"

    def flags(c):
        return [w[9:-2] if is_switch(w) else w for w in c[:c.index("-c")]]

    plain = {}
    for k in ("app", "third", "asm"):
        like = [{x: flags(c) for x, c in b.items() if kind(c) == k} for b in by]
        # what all of a kind have, in each set: the shortest command of the kind
        shared = [min(v.values(), key=len) for v in like]
        plain[k] = shared
        have = [set(v) for v in shared]
        recipe["kinds"][k] = [[w, "switch" if any(is_switch(x) and x[9:-2] == w for x in next(iter(by[0].values()))) else learn(w, [w in h for h in have], sets[:n], names)]
                              for w in one_order(k, shared)]
    for w in [w for w, rule in recipe["kinds"]["app"] if rule == "switch"]:
        on = [any(x == f"-DCONFIG_{w}=1" for x in next(iter(b.values()))) for b in by]
        recipe["switches"][w] = learn(w, on, sets[:n], names)
    for o in order:
        x = source[o]
        have = [x in b for b in by]
        k = kind(next(b[x] for b in by if x in b))
        extra = [flags(b[x])[len(plain[k][i]):] if x in b else None for i, b in enumerate(by)]
        seen = [(i, e) for i, e in enumerate(extra) if e is not None]
        recipe["units"].append({"source": x, "object": o, "kind": k, "when": learn(x, have, sets[:n], names),
                                "more": [[w, learn(f"{x} {w}", [w in e for _, e in seen], [sets[i] for i, _ in seen], names)]
                                         for w in one_order(x, [e for _, e in seen])]})
    link = said[0][0][-2]
    objects = [i for i, w in enumerate(link) if w.endswith(".o")]
    recipe["link"] = link[:objects[0]] + ["*"] + link[objects[-1] + 1:]
    recipe["image"] = said[0][0][-1]
    recipe["off"] = one_order("the features left out", [s[1] for s in said[:n]])

    # the stack check's figures (make stack-check), and the time every build carries
    code, out, _ = picker.make([], "print-vars", "VARS=STACK_OVERHEAD STACK_MARGIN STACK_IRQ")
    v = dict(x.split("=", 1) for x in out.strip().split("\n"))
    irq = shlex.split(v["STACK_IRQ"])
    recipe["stack_check"] = {"overhead": int(v["STACK_OVERHEAD"]), "margin": int(v["STACK_MARGIN"]),
                             "irqSymbols": irq[irq.index("--irq-stack-symbols") + 1].split(","), "irqRegister": irq[irq.index("--irq-register") + 1]}

    recipe["headers"] = {k: one_of(k, [s[2][k] for s in said[:n]], sets[:n], names) for k in said[0][2]}

    wrong = 0
    for i, (want, off, made) in enumerate(said):
        got, left, texts = build(recipe, sets[i])
        key = lambda c: c[c.index("-c") + 1] if "-c" in c else ""
        if sorted(got[:-2], key=key) != sorted(want[:-2], key=key) or got[-2:] != want[-2:] or left != off or texts != made:
            wrong += 1
            if wrong < 4:
                print("headers:", [k for k in made if made[k] != texts[k]])
                bad = [(x, y) for x, y in zip(sorted(got, key=key), sorted(want, key=key)) if x != y]
                print(f"FAIL {'a known' if i < n else 'a new'} set:", *[[w for w in p if w not in q][:5] for p, q in (bad[0], bad[0][::-1])] if bad else [])
    with open(a[0], "w", encoding="utf-8") as f:
        json.dump(recipe, f, separators=(",", ":"))
        f.write("\n")
    print(f"{len(recipe['units'])} files; every command for {len(said)} sets, {len(fresh)} of them new, compared with make's: "
          + (f"{wrong} differ" if wrong else "all the same"))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
