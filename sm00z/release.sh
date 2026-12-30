#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# Builds an sm00Z firmware release.  sm00z/release.sh <label> <out dir> [SWITCH ...]
#   SWITCH: a feature the ready-made firmware leaves out, for a test build of our own (TRACE_LOG); never for a published one
#   <label> is what the radio's About page and start screen show, e.g. v3.7.0 (4+ characters keeps it findable
#   with `strings`). Commit first: the image carries the git hash. The release name is <date>-cp29-sm00Z-<label>.
set -e
export TZ=UTC	# times say nothing about where it was built
LABEL=${1:?label, e.g. v3.7.0}; OUT=${2:?output directory}; shift 2; MORE=$*
cd "$(dirname "$0")/.."
git diff --quiet && git diff --cached --quiet || { echo "commit your changes first"; exit 1; }
export PATH=$HOME/toolchains/csky-elf/bin:$PATH
ARGS="BOARD=dm32 VARIANT=scanner"
for m in $MORE; do ARGS="$ARGS CONFIG_$m=y"; done
FEATURES=$(cat sm00z/features.txt; for m in $MORE; do echo "$m"; done); FEATURES=$(echo $FEATURES | tr " " ,)
export FEATURES ARGS
make $ARGS RFOUNDRY_RELEASE=$LABEL -j$(nproc)
make $ARGS RFOUNDRY_RELEASE=$LABEL stack-check | tail -1	# (with the label: else it links the .elf again, unlike the .bin)
# sm00z/features.txt is what the editor offers: it must be what the build has
python3 - <<'PY'
import os, sys
sys.path.insert(0, "tools")
import release
has = set(release.features("dm32", "scanner", [a.split("=") for a in os.environ["ARGS"].split()[2:]]).split(","))
says = set(os.environ["FEATURES"].split(",")) - {"PAGERS_OWN", "PAGER_SOUND", "KEY_QUIET", "ALERT_SCREENS", "REPLY_WAIT"}	# in build_info.c with PAGERS and KEY_SOUND, no switch
if has != says:
    sys.exit("sm00z/features.txt: missing %s, not in the build %s" % (sorted(has - says), sorted(says - has)))
PY
mkdir -p "$OUT"
python3 tools/release.py --board dm32 --variant scanner --version "$(date +%Y.%m.%d)-cp29-sm00Z-$LABEL" --out "$OUT" \
  --features "$FEATURES"
ls -l "$OUT"
