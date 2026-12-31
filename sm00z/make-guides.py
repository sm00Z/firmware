#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 The sm00Z Authors
"""The sm00Z guides (docs/sm00z/*.md) as web pages that open with a double click: one file each, no other files needed.

    python3 sm00z/make-guides.py <folder>            the guides and the feature list into a folder (a release)
    python3 sm00z/make-guides.py --editor            into the editor's guides/ (../cps), which its Guides page links, and its
                                                     credits/ from the manual's last chapter
    python3 sm00z/make-guides.py --book <chapters> <name> <folder>    another manual, made the same way, from its own chapters

The manual is docs/sm00z/manual/: its chapters (*.md, in name order) become one page with a list of chapters, a search and
its pictures (img/). In a folder that page holds the pictures itself, and a PDF is made too when Playwright is in the editor's
node_modules.

It reads the Markdown the guides use: headings, paragraphs, lists, tables, quotes, rules, pictures, bold, code and links."""
import base64
import glob
import html
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUIDES = [('install.md', 'START HERE - Install and update guide.html', 'sm00z-upgrade'), ('guide.md', 'sm00Z Guide.html', 'sm00z-guide'),
	('features.md', 'sm00Z Features.html', 'sm00z-features')]
CSS = """:root{color-scheme:light dark;--bg:#fff;--fg:#12303f;--mut:#486272;--line:#c3d5e2;--soft:#eaf3fa;--acc:#1769aa}
@media(prefers-color-scheme:dark){:root{--bg:#0f1c27;--fg:#e8f1f8;--mut:#a9bfce;--line:#3a566b;--soft:#1b2d3c;--acc:#7cc4f2}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:17px/1.6 "Segoe UI",system-ui,sans-serif}
main{max-width:52rem;margin:0 auto;padding:2rem 1.25rem 5rem}h1{font-size:2rem;line-height:1.2}h2{margin-top:2.6rem;border-bottom:2px solid var(--acc);padding-bottom:.25rem}
h3{margin-top:2rem}a{color:var(--acc)}li{margin:.35rem 0}hr{border:0;border-top:1px solid var(--line);margin:2.5rem 0}
code{background:var(--soft);border:1px solid var(--line);border-radius:4px;padding:.05em .3em;font-size:.9em;overflow-wrap:anywhere}
.t{overflow-x:auto;margin:1rem 0}table{border-collapse:collapse;width:100%}th,td{border:1px solid var(--line);padding:.5rem .7rem;text-align:left;vertical-align:top}
th{background:var(--soft)}blockquote{margin:1.25rem 0;padding:.6rem 1rem;border-left:4px solid var(--acc);background:var(--soft)}
@media print{body{font-size:11pt}h2,h3{break-after:avoid}tr,li{break-inside:avoid}}"""


MANUAL = os.path.join(ROOT, 'docs/sm00z/manual')
MANUAL_NAME = ('sm00Z Manual', 'sm00z-manual')
MANUAL_CSS = """figure{margin:1.25rem 0}figure img{max-width:100%;height:auto;border:1px solid var(--line);border-radius:8px}
figure img.radio{width:240px}figure img.phone{width:260px}figcaption{color:var(--mut);font-size:.9em;margin-top:.35rem}
.row{display:flex;flex-wrap:wrap;gap:1rem 1.25rem;margin:1.25rem 0}.row figure{margin:0;flex:0 1 auto}.row figcaption{max-width:260px}
nav{position:fixed;inset:0 auto 0 0;width:19rem;overflow:auto;border-right:1px solid var(--line);background:var(--soft);padding:1.25rem 1rem 3rem;font-size:.92rem;line-height:1.4}
nav b{display:block;font-size:1.15rem;margin-bottom:.6rem}nav input{width:100%;font:inherit;padding:.45rem .6rem;border:1px solid var(--line);border-radius:6px;background:var(--bg);color:var(--fg)}
nav ol{list-style:none;padding:0;margin:1rem 0}nav li{margin:.1rem 0}nav a{display:block;padding:.25rem .4rem;border-radius:4px;color:var(--fg);text-decoration:none}
nav a:hover,nav a:focus{background:var(--line)}nav .sub a{padding-left:1.4rem;color:var(--mut)}nav a.on{color:var(--acc);font-weight:600}
body.manual main{margin-left:19rem;max-width:62rem;padding:2rem 2.5rem 6rem}section.ch{border-top:3px solid var(--acc);margin-top:4rem;padding-top:.5rem}
section.ch>h1{font-size:1.75rem}.hidden{display:none}#none{color:var(--mut)}h1,h2,h3{scroll-margin-top:1rem}
@media(max-width:900px){nav{position:static;width:auto;border:0;border-bottom:1px solid var(--line);max-height:60vh}body.manual main{margin-left:0;padding:1.25rem 1rem 4rem}}
@media print{nav{position:static;width:auto;border:0;background:none;max-height:none;overflow:visible;page-break-after:always}nav input,#none{display:none}nav .sub{display:none}
body.manual main{margin:0;padding:0;max-width:none}section.ch{page-break-before:always;border:0;margin:0}figure{break-inside:avoid}figure img{max-height:15cm;width:auto;max-width:100%}
figure img.radio{width:5.2cm}figure img.phone{width:5cm}a{color:inherit;text-decoration:none}}"""
MANUAL_JS = """const q=document.getElementById('q'),none=document.getElementById('none'),links=[...document.querySelectorAll('nav li')];
const text=new Map(links.map(l=>{const h=document.getElementById(l.firstChild.getAttribute('href').slice(1));let t=h.textContent;
for(let e=h.nextElementSibling;e&&!/^H[12]$/.test(e.tagName);e=e.nextElementSibling)t+=' '+e.textContent;return[l,t.toLowerCase()]}));
q.addEventListener('input',()=>{const w=q.value.trim().toLowerCase().split(/\\s+/).filter(Boolean);let n=0;
for(const[l,t]of text){const on=!w.length||w.every(x=>t.includes(x));l.classList.toggle('hidden',!on);n+=on}none.classList.toggle('hidden',!!n)});
none.classList.add('hidden');
const seen=new IntersectionObserver(es=>{for(const e of es)if(e.isIntersecting){links.forEach(l=>l.firstChild.classList.toggle('on',l.firstChild.getAttribute('href')==='#'+e.target.id))}},{rootMargin:'0px 0px -75% 0px'});
document.querySelectorAll('main h1[id],main h2[id]').forEach(h=>seen.observe(h));"""


def slug(t):
	return re.sub(r'\s', '-', re.sub(r'[^\w\s-]', '', re.sub(r'[*`]', '', t).lower()))


def inline(t, editor):
	keep = []
	def hold(x):
		keep.append(x)
		return f'\0{len(keep) - 1}\0'
	t = re.sub(r'`([^`]+)`', lambda m: hold(f'<code>{html.escape(m[1])}</code>'), t)
	t = html.escape(re.sub(r'\\\*', '\1', t), quote=False)
	def link(m):
		to = m[2].removeprefix('../')	# the manual is one folder down
		to = re.sub(r'^(\d\d)-[\w-]+\.md(#?)', lambda c: f'#c{c[1]}' + ('-' if c[2] else ''), to)	# another chapter
		for md, page, name in GUIDES + [('manual/', MANUAL_NAME[0] + '.html', MANUAL_NAME[1])]:
			if to.split('#')[0] == md:
				to = to.replace(md, f'../{name}/' if editor else page.replace(' ', '%20'))
		if '.md' in to:
			sys.exit(f'make-guides.py: no page for {to}')
		return f'<a href="{to}">{m[1]}</a>'
	t = re.sub(r'\[([^\]]+)\]\(([^)]+)\)', link, t)
	t = re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', t).replace('\1', '*')
	t = re.sub(r'(?<!\w)\*([^*]+)\*(?!\w)', r'<em>\1</em>', t)
	return re.sub(r'\0(\d+)\0', lambda m: keep[int(m[1])], t)


def blocks(lines, editor):
	out, i = [], 0
	item = re.compile(r'(\d+\.|-) (.*)')
	while i < len(lines):
		l = lines[i]
		if not l.strip():
			i += 1
		elif m := re.match(r'(#+) (.*)', l):
			n = len(m[1])
			out.append(f'<h{n} id="{slug(m[2])}">{inline(m[2], editor)}</h{n}>')
			i += 1
		elif l.startswith('!['):
			figs = []
			while i < len(lines) and (m := re.match(r'!\[([^\]]*)\]\((img/([\w-]+)\.webp)\)$', lines[i].strip())):
				kind = m[3].split('-')[0]	# radio-, phone- or another: how large it is shown
				cls = f' class="{kind}"' if kind in ('radio', 'phone') else ''
				figs.append(f'<figure><img{cls} src="{m[2]}" alt="{html.escape(m[1])}" loading="lazy"><figcaption>{inline(m[1], editor)}</figcaption></figure>')
				i += 1
			if not figs:
				sys.exit(f'make-guides.py: a picture it cannot read: {l}')
			out.append('<div class="row">' + ''.join(figs) + '</div>' if len(figs) > 1 else figs[0])
		elif l.strip() == '---':
			out.append('<hr>')
			i += 1
		elif l.startswith('|'):
			rows = []
			while i < len(lines) and lines[i].startswith('|'):
				rows.append([inline(c.strip(), editor) for c in lines[i].strip().strip('|').split(' |')])
				i += 1
			cells = lambda r, tag: '<tr>' + ''.join(f'<{tag}>{c.lstrip("| ")}</{tag}>' for c in r) + '</tr>'
			if any(len(r) != len(rows[0]) for r in rows[2:]):
				sys.exit(f'make-guides.py: a table row of another width near {rows[0]}')
			out.append('<div class="t"><table><thead>' + cells(rows[0], 'th') + '</thead><tbody>' + ''.join(cells(r, 'td') for r in rows[2:]) + '</tbody></table></div>')
		elif l.startswith('>'):
			q = []
			while i < len(lines) and lines[i].startswith('>'):
				q.append(inline(lines[i][1:].strip(), editor))
				i += 1
			out.append('<blockquote>' + '<br>'.join(q) + '</blockquote>')
		elif m := item.match(l):
			tag, items = 'ol' if m[1] != '-' else 'ul', []
			while i < len(lines):
				if (m := item.match(lines[i])) and (m[1] != '-') == (tag == 'ol'):
					items.append([m[2]])
				elif not lines[i].strip() and i + 1 < len(lines) and re.match(r' +\|', lines[i + 1]):
					pass	# a table of this item's own
				elif lines[i].startswith('  ') and lines[i].strip():
					items[-1].append(re.sub(r'^ {2,3}', '', lines[i]))
				else:
					break
				i += 1
			li = []
			for x in items:
				sub = next((k for k, y in enumerate(x) if k and (item.match(y) or y.startswith('|'))), len(x))
				li.append('<li>' + inline(' '.join(y.strip() for y in x[:sub]), editor) + (blocks(x[sub:], editor) if sub < len(x) else '') + '</li>')
			out.append(f'<{tag}>' + ''.join(li) + f'</{tag}>')
		else:
			p = []
			while i < len(lines) and lines[i].strip() and not re.match(r'#|\||>|---|!\[|(\d+\.|-) ', lines[i]):
				p.append(lines[i].strip())
				i += 1
			out.append('<p>' + inline(' '.join(p), editor) + '</p>')
	return '\n'.join(out)


def page(md, editor):
	text = re.sub(r'<!--.*?-->\n?', '', open(os.path.join(ROOT, 'docs/sm00z', md), encoding='utf-8').read(), flags=re.S)
	body = blocks(text.split('\n'), editor)
	ids = set(re.findall(r'id="([^"]+)"', body))
	for a in re.findall(r'href="#([^"]+)"', body):
		if a not in ids:
			sys.exit(f'make-guides.py: {md}: no heading #{a}')
	title = re.search(r'^# (.*)$', text, re.M)[1]
	back = '<p><a href="../">&larr; Guides</a></p>' if editor else ''
	return f'<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>{html.escape(title)}</title><style>{CSS}</style></head><body><main>{back}\n{body}\n</main></body></html>\n'


def manual(editor):
	"""The manual's page, and the pictures it shows"""
	chapters, nav, used = [], [], set()
	for path in sorted(glob.glob(os.path.join(MANUAL, '*.md'))):
		text = re.sub(r'<!--.*?-->\n?', '', open(path, encoding='utf-8').read(), flags=re.S)
		n = os.path.basename(path)[:2]
		title = re.search(r'^# (.*)$', text, re.M)[1]
		body = blocks(text.split('\n'), editor)
		# each chapter's headings have the chapter's number in front, so two chapters may use the same one
		body = re.sub(r'(<h[1-6] id=")', rf'\g<1>c{n}-', body)
		body = re.sub(r'href="#(?!c\d\d)', f'href="#c{n}-', body)
		nav.append(f'<li><a href="#c{n}-{slug(title)}">{html.escape(title)}</a></li>')
		nav += [f'<li class="sub"><a href="#{a}">{re.sub("<[^>]+>", "", t)}</a></li>' for a, t in re.findall(r'<h2 id="([^"]+)">(.*?)</h2>', body)]
		chapters.append(f'<section class="ch">{body}</section>')
		used |= set(re.findall(r'src="(img/[^"]+)"', body))
	body = '\n'.join(chapters)
	# another chapter's link is #c07 here, or #c07-name for a heading in it (inline())
	first = {m[1]: m[0] for m in re.finditer(r'(c\d\d)-[^"]+', ' '.join(re.findall(r'<h1 id="([^"]+)"', body)).replace(' ', '"'))}
	body = re.sub(r'href="#(c\d\d)"', lambda m: f'href="#{first.get(m[1], m[1])}"', body)
	ids = re.findall(r'id="([^"]+)"', body)
	if len(ids) != len(set(ids)):
		sys.exit(f'make-guides.py: a heading twice in one chapter: {sorted(x for x in set(ids) if ids.count(x) > 1)}')
	for a in re.findall(r'href="#([^"]+)"', body):
		if a not in ids:
			sys.exit(f'make-guides.py: the manual has no heading #{a}')
	have = {'img/' + os.path.basename(p) for p in glob.glob(os.path.join(MANUAL, 'img/*'))}
	if used != have:
		sys.exit(f'make-guides.py: pictures missing {sorted(used - have)}, not used {sorted(have - used)}')
	back = '<p><a href="../">&larr; Guides</a></p>' if editor else ''
	page = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>{MANUAL_NAME[0]}</title><style>{CSS}{MANUAL_CSS}</style></head>
<body class="manual"><nav aria-label="Chapters">{back}<b>{MANUAL_NAME[0]}</b><input id="q" type="search" placeholder="Search the manual" aria-label="Search the manual"><ol>{''.join(nav)}</ol><p id="none">Nothing found.</p></nav>
<main>
{body}
</main><script>{MANUAL_JS}</script></body></html>
"""
	return page, sorted(used)


def credits_page():
	"""The editor's credits page: its frame is the editor's (tools/guides.py), its text the manual's last chapter"""
	src = sorted(glob.glob(os.path.join(MANUAL, '*-credits.md')))[0]
	text = re.sub(r'<!--.*?-->\n?', '', open(src, encoding='utf-8').read(), flags=re.S)
	body = blocks(re.sub(r'^# \d+\. ', '# ', text, count=1, flags=re.M).split('\n'), True).replace('<div class="t">', '').replace('</table></div>', '</table>')
	to = os.path.join(os.path.dirname(ROOT), 'cps/credits/index.html')
	page = open(to, encoding='utf-8').read()
	main = '<main id="main">\n<!-- credits: written by sm00z/firmware sm00z/make-guides.py -->\n<div class="wrap" style="padding-block:var(--space-5)">\n<article class="prose">\n' + body + '\n</article>\n</div>\n</main>'
	page, n = re.subn(r'<main id="main">.*?</main>', lambda m: main, page, flags=re.S)
	if n != 1:
		sys.exit('make-guides.py: the credits page has no <main id="main">')
	open(to, 'w', encoding='utf-8', newline='\n').write(page)
	print(to)


def write_manual(to, editor):
	page, pictures = manual(editor)
	src = MANUAL
	if editor:
		os.makedirs(os.path.join(to, 'img'), exist_ok=True)
		for old in glob.glob(os.path.join(glob.escape(to), 'img', '*.webp')):
			if 'img/' + os.path.basename(old) not in pictures:
				os.remove(old)
		for p in pictures:
			shutil.copyfile(os.path.join(src, p), os.path.join(to, p))
		out = os.path.join(to, 'index.html')
	else:
		for p in pictures:
			page = page.replace(f'src="{p}"', 'src="data:image/webp;base64,' + base64.b64encode(open(os.path.join(src, p), 'rb').read()).decode() + '"')
		out = os.path.join(to, MANUAL_NAME[0] + '.html')
	open(out, 'w', encoding='utf-8', newline='\n').write(page)
	print(out)
	pw = os.path.join(os.path.dirname(ROOT), 'cps/node_modules/playwright/index.mjs')
	if not editor and os.path.exists(pw):
		pdf = out[:-5] + '.pdf'
		js = f"""import {{ chromium }} from {pw!r}; const b = await chromium.launch({{ args: ["--no-sandbox"] }}), p = await b.newPage();
p.setDefaultTimeout(120000); await p.goto("file://" + encodeURI(process.argv[1]), {{ waitUntil: "load" }}); await p.emulateMedia({{ media: "print", colorScheme: "light" }});
await p.evaluate(() => document.querySelectorAll("a[href]").forEach((x) => {{ if (x.protocol === "file:" && x.pathname !== location.pathname) x.removeAttribute("href"); }}));	// no path of this computer in the PDF
await p.evaluate(async () => {{ for (const i of document.images) {{ i.loading = "eager"; await i.decode(); }} }});
await p.pdf({{ path: process.argv[2], format: "Letter", printBackground: true, outline: true, tagged: true, displayHeaderFooter: true, headerTemplate: "<span></span>",
footerTemplate: '<div style="font-size:8px;width:100%;text-align:center;color:#666">{html.escape(MANUAL_NAME[0])} &middot; <span class="pageNumber"></span> / <span class="totalPages"></span></div>',
margin: {{ top: "1.6cm", bottom: "1.6cm", left: "1.6cm", right: "1.6cm" }} }}); await b.close();"""
		subprocess.run(['node', '--input-type=module', '-e', js, os.path.abspath(out), os.path.abspath(pdf)], check=True)
		if b'file:' in open(pdf, 'rb').read():
			sys.exit(f'{pdf}: holds a path of this computer')
		print(pdf)


if len(sys.argv) == 5 and sys.argv[1] == '--book':
	MANUAL, MANUAL_NAME = sys.argv[2], (sys.argv[3], '')
	write_manual(sys.argv[4], False)
	sys.exit()
if len(sys.argv) != 2:
	sys.exit(__doc__)
editor = sys.argv[1] == '--editor'
if sys.argv[1].startswith('-') and not editor:
	sys.exit(__doc__)
for md, name, short in GUIDES:
	to = os.path.join(os.path.dirname(ROOT), 'cps/guides', short, 'index.html') if editor else os.path.join(sys.argv[1], name)
	os.makedirs(os.path.dirname(to), exist_ok=True)
	open(to, 'w', encoding='utf-8', newline='\n').write(page(md, editor))
	print(to)
write_manual(os.path.join(os.path.dirname(ROOT), 'cps/guides', MANUAL_NAME[1]) if editor else sys.argv[1], editor)
if editor:
	credits_page()
