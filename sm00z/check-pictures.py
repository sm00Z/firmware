#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
# Reads the text in pictures and looks for the private words (~/.config/sm00z/private-words.txt), which the check of the
# texts can't see:
#   sm00z/check-pictures.py [--texts <file>] <folder or picture> …
# Needs Tesseract (in the path, or unpacked in ~/toolchains/tesseract) and Pillow. A word it finds is not printed, only
# the picture. --texts writes everything it read, to look through. It can miss small or odd letters: look at new pictures too.
import concurrent.futures
import hashlib
import io
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageOps

HOME, SKIP = Path.home(), {".git", "node_modules", "build"}
OWN = HOME / "toolchains/tesseract/usr"
ENV = {**os.environ, "OMP_THREAD_LIMIT": "1"}
TOOL = shutil.which("tesseract")
if not TOOL and (OWN / "bin/tesseract").exists():
	TOOL = str(OWN / "bin/tesseract")
	ENV |= {"LD_LIBRARY_PATH": str(OWN / "lib/x86_64-linux-gnu"), "TESSDATA_PREFIX": str(OWN / "share/tesseract-ocr/5/tessdata")}


def read(data):
	im = Image.open(io.BytesIO(data)).convert("RGB")
	k = max(1, min(4, round(2400 / max(im.size))))
	im = ImageOps.grayscale(im.resize((im.width * k, im.height * k), Image.LANCZOS))
	out = []
	for y in range(0, im.height, 1500):	# a large one in strips, each with some of the next
		part = im.crop((0, y, im.width, min(im.height, y + 1600)))
		for x in (part, ImageOps.invert(part)):
			b = io.BytesIO()
			x.save(b, "PNG")
			out.append(subprocess.run([TOOL, "-", "-", "--psm", "11"], input=b.getvalue(), env=ENV, capture_output=True, check=True).stdout.decode("utf-8", "replace"))
	return " ".join("\n".join(out).split())


def main(args):
	texts = None
	if args[:1] == ["--texts"]:
		texts, args = open(args[1], "w", encoding="utf-8"), args[2:]
	if not TOOL or not args:
		sys.exit("sm00z/check-pictures.py [--texts <file>] <folder or picture> … (needs tesseract)")
	words = [w.strip().lower() for w in (HOME / ".config/sm00z/private-words.txt").read_text(encoding="utf-8").splitlines() if w.strip() and not w.startswith("#")]
	want = re.compile("|".join(re.escape(w) for w in words))
	pictures = {}
	for a in map(Path, args):
		for p in [a] if a.is_file() else sorted(a.rglob("*")):
			if p.suffix.lower() in (".png", ".webp", ".jpg", ".jpeg", ".gif") and p.is_file() and not SKIP & set(p.parts[len(a.parts):]):
				data = p.read_bytes()
				pictures.setdefault(hashlib.sha256(data).digest(), (p, data))
	found = 0
	with concurrent.futures.ThreadPoolExecutor(max(1, (os.cpu_count() or 4) - 2)) as pool:
		for (p, _), text in zip(pictures.values(), pool.map(lambda x: read(x[1]), pictures.values())):
			if texts:
				texts.write(f"{p}\t{text}\n")
			if want.search(text.lower()):
				found += 1
				print(f"PRIVATE WORD in {p}")
	print(f"{len(pictures)} pictures read, {found} with a private word")
	return found > 0


if __name__ == "__main__":
	sys.exit(main(sys.argv[1:]))
