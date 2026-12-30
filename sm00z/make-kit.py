#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""What the CPS needs to build this firmware with someone's own choice of features, in one file (docs/dev/feature-picker.md):
the sources, the commands, the table of choices. Beside it goes picker.json, what the CPS's page needs of it (its
data/picker.json): the table with the sizes of config/picker-sizes.json (tools/picker_sizes.py).

  sm00z/make-kit.py <label> <out.json.gz> [--mixes 250] [--uncommitted]

Commit first: the built firmware carries the git hash. <label> is the release's (v3.7.0): the radio shows it with "-custom".
"""
import gzip
import hashlib
import json
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
sys.path.insert(0, "tools")
import picker  # noqa: E402

SOURCE = (".c", ".h", ".S", ".ld", ".inc")


def git(*a):
    return subprocess.run(["git", *a], capture_output=True, text=True, check=True).stdout.strip()


def main():
    a = sys.argv[1:]
    if len(a) < 2:
        print(__doc__)
        return 2
    label, out = a[0], a[1]
    if "--uncommitted" not in a and git("status", "--porcelain", "--untracked-files=no", "--", "core", "config", "hal", "drivers", "boards", "platform", "tools", "Makefile"):
        sys.exit("commit your changes first")
    head, when = git("rev-parse", "HEAD"), int(git("log", "-1", "--format=%ct", "HEAD"))
    with tempfile.NamedTemporaryFile(suffix=".json") as f:
        mixes = a[a.index("--mixes") + 1] if "--mixes" in a else "250"
        if subprocess.run([sys.executable, "tools/picker.py", "check"]).returncode or subprocess.run(
                [sys.executable, "tools/picker_recipe.py", f.name, "--mixes", mixes, f"RFOUNDRY_VERSION={head[:8]}", f"RFOUNDRY_GIT_TIME={when}",
                 f"RFOUNDRY_RELEASE={label}-custom"]).returncode:
            return 1
        recipe = json.load(open(f.name, encoding="utf-8"))
    board, platform = picker.TABLE["board"], picker.make([], "print-vars", "VARS=PLATFORM")[1].strip().split("=")[1]
    dirs = ["core", "hal", "drivers", "boards/" + board, "platform/" + platform]
    files = [x for x in git("ls-files", *dirs).split("\n") if x.endswith(SOURCE)]
    units = {u["source"] for u in recipe["units"]}
    files = [x for x in files if x in units or not x.endswith((".c", ".S"))]		# every header, the sources that are built
    kernel = "third_party/FreeRTOS-Kernel"
    files += sorted(x for x in units if x.startswith("third_party/"))
    files += sorted(f"{kernel}/include/{n}" for n in os.listdir(kernel + "/include") if n.endswith(".h"))
    # sources that take in another .c by name
    text = {x: open(x, encoding="utf-8").read() for x in files + ["LICENSE", "NOTICE", "tools/stack_check_edges.txt", kernel + "/LICENSE.md"] if os.path.exists(x)}
    if units - set(text):
        sys.exit(f"not in the kit: {sorted(units - set(text))[:5]}")
    kit = {"format": 1, "label": label, "git": head[:8], "git_time": when, "board": board, "variant": picker.TABLE["variant"],
           "table": picker.TABLE, "recipe": recipe, "files": text}
    raw = json.dumps(kit, ensure_ascii=False, separators=(",", ":"), sort_keys=True).encode()
    kit["id"] = hashlib.sha256(raw).hexdigest()[:16]
    raw = json.dumps(kit, ensure_ascii=False, separators=(",", ":"), sort_keys=True).encode()
    with open(out, "wb") as f:
        f.write(gzip.compress(raw, 9, mtime=0))
    with open("config/picker-sizes.json", encoding="utf-8") as f:
        sizes = json.load(f)
    region, sizes = sizes["size"], {k: sizes[k] for k in ("base", "sizes", "error", "usual_error", "presets")}
    table = {k: v for k, v in picker.TABLE.items() if k in ("core", "follows", "needs", "instead", "presets", "groups", "room", "github")}
    if set(sizes["sizes"]) != {s for g in table["groups"] for i in g["items"] for s in i["main"] + i["parts"]}:
        sys.exit("config/picker-sizes.json is of another table: run tools/picker_sizes.py")
    page = {"id": kit["id"], "label": label, "git": kit["git"], "git_time": when, "table": {**table, "size": region, "sizes": sizes}}
    with open(os.path.join(os.path.dirname(out) or ".", "picker.json"), "w", encoding="utf-8") as f:
        json.dump(page, f, separators=(",", ":"))
        f.write("\n")
    print(f"kit {kit['id']}: {len(text)} files, {len(raw)} bytes, {os.path.getsize(out)} packed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
