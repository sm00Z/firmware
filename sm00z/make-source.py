#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""The complete source of a release, as the GPL asks:  python3 sm00z/make-source.py <version> <out dir>
Git leaves submodules out of its archives, so the kernel this firmware is built with (third_party/FreeRTOS-Kernel) is added.
The other submodules belong to other radios and aren't in the DM-32UV image; .gitmodules says where they are."""
import gzip, io, os, subprocess, sys, tarfile

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
version, out = sys.argv[1:]
name = f'sm00z-firmware-{version}'
if subprocess.run(['git', 'diff', '--quiet', 'HEAD'], cwd=root).returncode:
	sys.exit('commit your changes first')


def archive(repo, prefix):
	data = subprocess.run(['git', 'archive', f'--prefix={prefix}/', 'HEAD'], cwd=repo, capture_output=True, check=True).stdout
	return tarfile.open(fileobj=io.BytesIO(data))


kernel = 'third_party/FreeRTOS-Kernel'
if not os.path.exists(os.path.join(root, kernel, 'tasks.c')):
	sys.exit(f'{kernel} is missing: run git submodule update --init')
path = os.path.join(out, name + '-src.tar.gz')
with open(path, 'wb') as raw, gzip.GzipFile(fileobj=raw, mode='wb', mtime=0) as gz, tarfile.open(fileobj=gz, mode='w') as to:
	for src in (archive(root, name), archive(os.path.join(root, kernel), f'{name}/{kernel}')):
		for m in src:
			to.addfile(m, src.extractfile(m) if m.isfile() else None)
print(path, os.path.getsize(path))
