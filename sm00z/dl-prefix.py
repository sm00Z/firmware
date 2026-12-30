#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 The sm00Z Authors
# The debug link's formats whose lines share a key prefix get it stored once (core/debuglink/dl_fmt.h, \1; the idea and
# the formatter are RadioFoundry's adce209a). Changes only formats made of plain string literals, and checks that each
# one expands to exactly the text it had. Usage: dl-prefix.py [--check] files...
import re
import sys

LIT = r'"(?:[^"\\]|\\.)*"'
CALL = re.compile(r'\b(dl_text\(\s*[\w&>.\-]+,\s*|dl_fmt\([^"();]*?,\s*)(' + LIT + r'(?:\s*' + LIT + r')*)(?=\s*[,)])')


def expand(fmt):
	if r'\1' not in fmt:
		return fmt
	prefix, rest = fmt.split(r'\1', 1)
	lines = re.split(r'(?<=\\n)', rest)
	return ''.join(prefix + x for x in lines if x)


def convert(group):
	pieces = re.split(r'(' + LIT + r')', group)
	marks, text = [], ''	# where each literal starts in the whole text
	for k, p in enumerate(pieces):
		if k % 2:
			marks.append(len(text))
			text += p[1:-1]
	lines = [x for x in re.split(r'(?<=\\n)', text) if x]
	if len(lines) < 2 or r'\1' in text or '%%' in text:
		return group
	prefix = lines[0]
	for x in lines[1:]:
		while not x.startswith(prefix):
			prefix = prefix[:-1]
	prefix = re.match(r'[A-Za-z_.]*', prefix).group(0)	# plain text only
	while prefix and (prefix[-1] not in '._' or any(re.match(r'[0-7]|$', x[len(prefix):]) for x in lines)):
		prefix = prefix[:-1]
	if len(prefix) * (len(lines) - 1) < 8:
		return group
	gone, at = [], len(lines[0])
	for x in lines[1:]:
		gone += range(at, at + len(prefix))
		at += len(x)
	gone, out, n = set(gone), [''], 0
	for i, c in enumerate(text):
		if i in marks[1:]:
			out.append('')
		if i == len(prefix):
			out[-1] += r'\1'
		if i not in gone:
			out[-1] += c
	assert expand(''.join(out)) == text, (text, out)
	for k in range(1, len(pieces), 2):
		pieces[k] = '"' + out[n] + '"'
		n += 1
	return ''.join(pieces)


check, left, saved = '--check' in sys.argv, 0, 0
for path in [a for a in sys.argv[1:] if a != '--check']:
	src = open(path, encoding='utf-8').read()
	new = CALL.sub(lambda m: m.group(1) + convert(m.group(2)), src)
	if new != src:
		left, saved = left + 1, saved + len(src) - len(new)
		if not check:
			open(path, 'w', encoding='utf-8').write(new)
print(f'{left} files {"could change" if check else "changed"}, {saved} characters')
sys.exit(1 if check and left else 0)
