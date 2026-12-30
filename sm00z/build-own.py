#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""Builds the firmware a build code of the CPS says, as the CPS would (docs/dev/feature-picker.md): the same bytes.

  sm00z/build-own.py "<build code>" <label> <out folder>

Writes sm00z-<label>-custom.bin and the .json beside it, which the CPS's flasher takes together. .github/workflows/ has the
workflow that runs it. Commit first: the firmware carries the git hash.
"""
import datetime
import hashlib
import json
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
sys.path.insert(0, "tools")
import picker  # noqa: E402


def main():
    if len(sys.argv) != 4:
        print(__doc__)
        return 2
    code, label, out = sys.argv[1:]
    git = lambda *a: subprocess.run(["git", *a], capture_output=True, text=True, check=True).stdout.strip()
    head, when = git("rev-parse", "HEAD"), git("log", "-1", "--format=%ct", "HEAD")
    os.environ["SOURCE_DATE_EPOCH"] = when
    table = picker.Table()
    on = table.coded(code)
    os.makedirs(out, exist_ok=True)
    build = os.path.join(out, "build")
    r = picker.built(build, on, more=[f"RFOUNDRY_VERSION={head[:8]}", f"RFOUNDRY_GIT_TIME={when}", f"RFOUNDRY_RELEASE={label}-custom"])
    room = picker.TABLE["room"]
    if "error" not in r:
        short = {n: room[k] - (r["size"][n] - r[n]) for n, k in (("FLASH", "flash"), ("RAM", "ram"))}
        if max(short.values()) > 0:
            r["error"] = "too big: " + ", ".join(f"{n} by {b} bytes" for n, b in short.items() if b > 0) + ". Leave something out"
    if "error" in r:
        print(r["error"])
        return 1
    with open(os.path.join(build, "rfoundry_dm32.bin"), "rb") as f:
        image = f.read()
    features = [s for s, v in table.switches(on).items() if v == "y"] + sorted(table.always)
    day = datetime.datetime.fromtimestamp(int(when), datetime.timezone.utc).strftime("%Y.%m.%d")
    sha, name = hashlib.sha256(image).hexdigest(), f"sm00z-{label}-custom"
    manifest = {
        "format": "rfoundry-release/1", "board": "dm32", "board_name": "Baofeng DM-32UV", "version": f"{day}-cp29-sm00Z-{label}-custom",
        "git": head[:8], "git_time": int(when), "variant": "scanner", "image": {"file": name + ".bin", "size": len(image), "sha256": sha},
        "ranges": [{"addr": "0x0300C000", "size": len(image)}], "codec": {"included": False, "profile": "dm32-049", "keep_supported": False},
        "features": ",".join(features)}
    with open(os.path.join(out, name + ".bin"), "wb") as f:
        f.write(image)
    with open(os.path.join(out, name + ".json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    print(f"{len(image)} bytes, SHA-256 {sha}; {r['size']['FLASH'] - r['FLASH']} bytes of flash and {r['size']['RAM'] - r['RAM']} of RAM free")
    return 0


if __name__ == "__main__":
    sys.exit(main())
