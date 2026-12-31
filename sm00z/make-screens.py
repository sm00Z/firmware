#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 The sm00Z Authors
"""The radio's screens as pictures, drawn by the firmware's own code with the scanner build's switches (sm00z/screens.txt; a line's fourth part names features only a firmware of one's own has).

  sm00z/make-screens.py                 the manual's: docs/sm00z/manual/img/radio-*.webp
  sm00z/make-screens.py --folder <dir>  a release's, as PNG with readable names
Needs the C-SKY compiler's PATH (README.md) and Pillow. The names, talk groups and frequencies in them are made up."""
import os
import re
import shlex
import subprocess
import sys
import tempfile
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HOST = os.path.join(ROOT, 'tests/host')
# what the host build sets itself, or the simulator can't have: the display's memory, the chip's memory sections
OWN = re.compile(r'-D(GFX_|FONT_BOTH|RFOUNDRY_(RELEASE|GIT|HWOPTS)|\w*SECTION|CODEPLUG_OPENFW|HAL_|CFG_TUSB|BOARD_|PLATFORM)')

EXTRA = {'../../core/dstar/dstar_codeplug.c'}	# in the scanner build, not in sim-build.sh's


def sh(cmd, **kw):
	r = subprocess.run(cmd, capture_output=True, text=True, **kw)
	if r.returncode:
		sys.exit(f'{cmd[0]} failed:\n{(r.stdout + r.stderr)[-3000:]}')
	return r.stdout


def defines(tmp, more):
	out = sh(['make', '-n', '-B', 'BOARD=dm32', 'VARIANT=scanner', *(f'CONFIG_{m}=y' for m in more), f'BUILD={tmp}/build'], cwd=ROOT)
	line = next(l for l in out.replace('\\\n', ' ').split('\n') if 'core/ui/ui_app.c' in l and ' -c ' in l)
	return sorted({w for w in shlex.split(line) if w.startswith('-D') and not OWN.match(w)})


def build(tmp, more):
	defs = defines(tmp, more)
	version = re.search(r'^## (v[\d.]+)', open(os.path.join(ROOT, 'CHANGELOG.md'), encoding='utf-8').read(), re.M)[1]
	sh(['make', '-s', 'uiFlowTest'], cwd=HOST)	# makes out/gen, the texts' keys
	script = open(os.path.join(ROOT, 'sm00z/sim-build.sh'), encoding='utf-8').read()
	src = sorted(set(re.findall(r'(?:\.\./\.\./core/|sim/|uiSim)[\w/]*\.c', script)) | EXTRA)
	exe = os.path.join(tmp, '-'.join(['sim', *more]))
	sh(['cc', *defs, '-DRFOUNDRY_HWOPTS=1', f'-DRFOUNDRY_RELEASE="sm00Z-{version}"', '-DRFOUNDRY_GIT=""', '-std=gnu99', '-w',
		'-I../../core', '-I../../hal', '-I.', '-Iout/gen', '-DGFX_FB_BYTES=(320u*320u*2u)', '-DGFX_MAX_ROWS=320', '-DFONT_BOTH',
		'-DGFX_INDEXED=1', '-DGFX_FIT_TRACE', '-o', exe, *src, '-lz', '-lm'], cwd=HOST)
	return exe


def main():
	folder = sys.argv[2] if len(sys.argv) == 3 and sys.argv[1] == '--folder' else None
	if len(sys.argv) > 1 and not folder:
		sys.exit(__doc__)
	rows = [l.rstrip('\n').split('|') for l in open(os.path.join(ROOT, 'sm00z/screens.txt'), encoding='utf-8') if l.strip() and l[0] != '#']
	with tempfile.TemporaryDirectory(prefix='sm00z-screens-') as tmp:
		exes, shot = {}, os.path.join(tmp, 'shot.png')
		for key, name, script, *more in rows:
			more = tuple(more[0].split()) if more else ()	# features the ready-made firmware hasn't
			exe = exes[more] = exes.get(more) or build(tmp, more)
			sh([exe, '--geom', '240x320i10x5', '--script', script, '--out', shot, '--scale', '3'])	# as large as on the radio, inside its frame
			im = Image.open(shot).convert('RGB')
			if folder:
				im.save(os.path.join(folder, f'{name}.png'), optimize=True)
			else:
				im.save(os.path.join(ROOT, 'docs/sm00z/manual/img', f'radio-{key}.webp'), lossless=True, method=6)
	print(f'{len(rows)} pictures')


main()
