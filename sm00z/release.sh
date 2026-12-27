#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# Builds an sm00Z firmware release.  sm00z/release.sh <label> <out dir>
#   <label> is what the radio's About page and start screen show, e.g. v3.6.10 (4+ characters keeps it findable
#   with `strings`). Commit first: the image carries the git hash. The release name is <date>-cp29-sm00Z-<label>.
set -e
export TZ=UTC	# times say nothing about where it was built
LABEL=${1:?label, e.g. v3.6.10}; OUT=${2:?output directory}
cd "$(dirname "$0")/.."
git diff --quiet && git diff --cached --quiet || { echo "commit your changes first"; exit 1; }
export PATH=$HOME/toolchains/csky-elf/bin:$PATH
ARGS="BOARD=dm32 VARIANT=scanner"
make $ARGS RFOUNDRY_RELEASE=$LABEL -j$(nproc)
make $ARGS stack-check | tail -1
# sm00z/features.txt is what the editor offers: it must be what the build has
python3 - <<'PY'
import sys
sys.path.insert(0, "tools")
import release
has = set(release.features("dm32", "scanner").split(","))
says = set(open("sm00z/features.txt").read().strip().split(","))
if has != says:
    sys.exit("sm00z/features.txt: missing %s, not in the build %s" % (sorted(has - says), sorted(says - has)))
PY
mkdir -p "$OUT"
python3 tools/release.py --board dm32 --variant scanner --version "$(date +%Y.%m.%d)-cp29-sm00Z-$LABEL" --out "$OUT" \
  --features "$(cat sm00z/features.txt)"
ls -l "$OUT"
