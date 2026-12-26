// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The radio's start picture: the mark (the radio that listens) and the name, on black, 128 x 128 in 16 colors.
//   node tools/n2ugs/make_boot_sm00z.mjs [folder of sm00z/cps, ../cps]
//   python3 tools/n2ugs/splash_c.py tools/n2ugs/sm00z-boot-128.png core/ui/n2ugs_splash.h
// The mark and the font come from sm00z/cps (sm00z/make-icons.mjs, static/fonts), so a new mark is drawn in one place.
import { createRequire } from "node:module";
import { readFileSync, writeFileSync } from "node:fs";
import { resolve } from "node:path";
const cps = resolve(process.argv[2] || new URL("../../../cps", import.meta.url).pathname);
const { chromium } = createRequire(`${cps}/`)("playwright");
const src = readFileSync(`${cps}/sm00z/make-icons.mjs`, "utf8");
const drawn = new Function(src.slice(src.indexOf("const INK"), src.indexOf("const svg")) + "return mark")();
// on black the headphones are light
const mark = drawn.replace('stroke="#0d3b61" stroke-width="8"', 'stroke="#cfe7f8" stroke-width="8"').replace(/(rx="9" fill=")#0d3b61/g, "$1#cfe7f8");
const font = readFileSync(`${cps}/static/fonts/figtree-latin.woff2`).toString("base64");
const rgb = (h) => [0, 2, 4].map((i) => parseInt(h.slice(i, i + 2), 16)), mix = (a, b, t) => a.map((x, i) => Math.round(x * (1 - t) + b[i] * t));
const BLACK = rgb("000000"), WHITE = rgb("ffffff"), SKY = rgb("cfe7f8"), INK = rgb("0d3b61"), BODY = rgb("1769aa"), FACE = rgb("e8f4fd"), HI = rgb("ffb347");
const NAME = [BLACK, WHITE, mix(BLACK, WHITE, 0.3), mix(BLACK, WHITE, 0.65)];	// the name's edges take grays only
const MARK = [BLACK, SKY, INK, BODY, FACE, HI, mix(BLACK, SKY, 0.33), mix(BLACK, SKY, 0.66), mix(BLACK, BODY, 0.5), mix(FACE, INK, 0.5), mix(FACE, BODY, 0.5), mix(HI, BODY, 0.5), mix(BLACK, HI, 0.5)];
const browser = await chromium.launch({ args: ["--no-sandbox"] }), page = await browser.newPage({ viewport: { width: 128, height: 128 } });
await page.setContent(`<style>@font-face{font-family:F;font-weight:400 800;src:url(data:font/woff2;base64,${font})}*{margin:0}body{background:#000;overflow:hidden}svg{position:absolute;left:21px;top:0}
b{position:absolute;left:0;right:0;top:88px;text-align:center;font:800 34px/36px F;letter-spacing:-.03em;color:#fff}</style><svg width="86" height="86" viewBox="4 6 112 112">${mark}</svg><b>sm00Z</b>`);
await page.evaluate(() => document.fonts.ready);
const shot = (await page.screenshot()).toString("base64");
const out = await page.evaluate(async ({ shot, NAME, MARK }) => {
	const im = new Image(); im.src = `data:image/png;base64,${shot}`; await im.decode();
	const c = document.createElement("canvas"); c.width = c.height = 128; const x = c.getContext("2d"); x.drawImage(im, 0, 0);
	const d = x.getImageData(0, 0, 128, 128), far = (p, i) => p.reduce((s, v, k) => s + (v - d.data[i + k]) ** 2, 0);
	for (let i = 0; i < d.data.length; i += 4) { const best = (i < 128 * 4 * 87 ? MARK : NAME).reduce((a, b) => far(b, i) < far(a, i) ? b : a); best.forEach((v, k) => { d.data[i + k] = v; }); }
	x.putImageData(d, 0, 0); return c.toDataURL("image/png").split(",")[1];
}, { shot, NAME, MARK });
writeFileSync(new URL("sm00z-boot-128.png", import.meta.url), Buffer.from(out, "base64"));
await browser.close();
