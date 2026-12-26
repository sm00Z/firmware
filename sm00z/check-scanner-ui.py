#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# Runs uiFlowTestScanner and compares its failures with sm00z/scanner-ui-expected.txt (the flows sm00Z removed on
# purpose). Exit 0 when nothing new fails.
import re, subprocess, sys, os
here = os.path.dirname(os.path.abspath(__file__))
host = os.path.join(here, '..', 'tests', 'host')
subprocess.run(['make', '-s', 'uiFlowTestScanner'], cwd=host, check=True)
out = subprocess.run(['./uiFlowTestScanner'], cwd=host, capture_output=True, encoding='utf-8', errors='replace').stdout.splitlines()
norm = lambda l: re.sub(r'\d+', '#', l.strip())
got = {norm(l) for l in out if ('FAIL' in l or 'fail' in l) and not l.startswith('# FAILED')}
want = {l.rstrip('\n') for l in open(os.path.join(here, 'scanner-ui-expected.txt')) if l.strip() and not l.startswith('#')}
new, gone = sorted(got - want), sorted(want - got)
print(out[-1] if out else '(no output)')
print(f'new failures: {len(new)}   expected failures no longer seen: {len(gone)}')
for l in new: print('  NEW ', l[:200])
for l in gone[:20]: print('  GONE', l[:200])
sys.exit(1 if new else 0)
