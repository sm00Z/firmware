// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A picture in true color on a 16-color panel (gfx_picture, docs/spec/sstv.md 6): the panel gets it in its place, whatever is drawn
// over it stays on top, only rows with news are sent again, and nothing of it is left once a page without it is drawn. The
// panel is kept as it would look: every pixel compared after each frame. With a frame buffer of the safe area and of the whole
// panel; with AddressSanitizer
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui/gfx.h"

static int fails;
static long checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

#define PW	240
#define PH	320
static color_t panel[PH][PW];
static bool seen[PH][PW];
static int row_calls, rows_sent, indexed_sent, bad;
static hal_display_t d;
static int L, T, W, H;		// the frame buffer's place on the panel

static void d_init(void) {}
static void d_backlight(uint8_t p) { (void)p; }
static void d_insets(uint16_t c)
{
	for (int y = 0; y < PH; y++)
		for (int x = 0; x < PW; x++)
			if (x < d.inset_left || x >= PW - d.inset_right || y < d.inset_top || y >= PH - d.inset_bottom)
				panel[y][x] = c, seen[y][x] = true;
}
static void d_indexed(const void *fb, const uint16_t *pal, uint16_t y0, uint16_t y1)
{
	int stride = (W + 1) / 2;
	bad += y0 >= y1 || y1 > H;
	for (int y = y0; y < y1 && y < H; y++, indexed_sent++)
		for (int x = 0; x < W; x++)
			panel[T + y][L + x] = pal[((const uint8_t *)fb)[y * stride + x / 2] >> (x & 1 ? 0 : 4) & 15], seen[T + y][L + x] = true;
}
static void d_row(uint16_t y, const uint16_t *px)
{
	bad += y >= H;
	rows_sent++;
	for (int x = 0; x < W && y < H; x++)
		panel[T + y][L + x] = px[x], seen[T + y][L + x] = true;
}

static uint32_t version[PH];	// of each of the picture's rows
static bool gone;
static int pic_w;
static uint16_t work[GFX_PICTURE_BUF / 2u];
static color_t point(int x, int y) { return (color_t)((x * 257 + y * 1031 + version[y] * 7919) & 0xFFFF); }
static bool row(uint16_t y, uint16_t *buf)
{
	row_calls++;
	memset(buf, 0xA5, GFX_PICTURE_BUF);	// all of it may be used
	for (int x = 0; x < pic_w; x++)
		buf[x] = point(x, y);
	return !gone;
}
static bool other_row(uint16_t y, uint16_t *buf)
{
	(void)y;
	for (int x = 0; x < pic_w; x++)
		buf[x] = 0x1234;
	return true;
}

typedef struct { int x, y, w, h; color_t c; } box_t;

// What every pixel must be: the page's color, the picture, the boxes drawn over it
static void compare(const char *what, int px, int py, int pw, int ph, const box_t *b, int n, uint8_t night, color_t page)
{
	int wrong = 0;
	for (int y = 0; y < PH; y++)
		for (int x = 0; x < PW; x++) {
			int vx = x - d.inset_left, vy = y - d.inset_top;
			bool in = vx >= 0 && vy >= 0 && x < PW - d.inset_right && y < PH - d.inset_bottom;
			color_t c = page;
			if (in && pw > 0 && vx >= px && vx < px + pw && vy >= py && vy < py + ph)
				c = gone ? 0 : point(vx - px, vy - py);
			for (int i = 0; i < n && in; i++)
				if (vx >= b[i].x && vx < b[i].x + b[i].w && vy >= b[i].y && vy < b[i].y + b[i].h)
					c = b[i].c;
			(void)night;
			if (!seen[y][x] || panel[y][x] != gfx_shown(c))
				if (wrong++ < 3)
					printf("  %s: %d,%d is %04X, not %04X\n", what, x, y, panel[y][x], gfx_shown(c));
		}
	checks++;
	if (wrong != 0) {
		printf("FAIL %s: %d pixels\n", what, wrong);
		fails++;
	}
}

static void frame(color_t page, int px, int py, int pw, int ph, const box_t *b, int n)
{
	gfx_frame_begin();
	gfx_clear(page);
	if (pw > 0) {
		pic_w = pw;
		CHECK(gfx_picture(px, py, pw, ph, row, work));
	}
	for (int i = 0; i < n; i++)
		gfx_fill(b[i].x, b[i].y, b[i].w, b[i].h, b[i].c);
	gfx_flush();
}

static void run(bool safe, int inset_x, int inset_y)
{
	const color_t page = RGB565(0, 48, 40);
	d = (hal_display_t){ .width = PW, .height = PH, .bpp = 4, .inset_left = (uint8_t)inset_x, .inset_right = (uint8_t)inset_x, .inset_top = (uint8_t)inset_y,
		.inset_bottom = (uint8_t)inset_y, .fb_safe_area = safe, .fill_insets = d_insets, .init = d_init, .flush_indexed = d_indexed,
		.flush_row = d_row, .set_backlight = d_backlight };
	L = safe ? inset_x : 0;
	T = safe ? inset_y : 0;
	W = PW - 2 * L;
	H = PH - 2 * T;
	memset(seen, 0, sizeof seen);
	memset(version, 0, sizeof version);
	gone = false;
	row_calls = rows_sent = indexed_sent = 0;
	CHECK(gfx_init(&d));
	gfx_night(0);
	int vw = gfx_width(), vh = gfx_height();
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("the picture", 0, 40, vw, 165, NULL, 0, 0, page);
	CHECK(row_calls >= 165 && rows_sent == 165);
	// Nothing new: nothing sent
	rows_sent = indexed_sent = 0;
	frame(page, 0, 40, vw, 165, NULL, 0);
	CHECK(rows_sent == 0 && indexed_sent == 0);
	// Two rows came in: they and their group's are sent, no more
	version[20]++;
	version[21]++;
	gfx_picture_rows(20, 22);
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("two rows", 0, 40, vw, 165, NULL, 0, 0, page);
	CHECK(rows_sent >= 2 && rows_sent <= 8 && indexed_sent <= 4);
	// A box over it and over its edge, one smaller; then it is gone again
	const box_t box[] = { { 10, 100, vw - 20, 60, RGB565(200, 0, 0) }, { 30, 30, 50, 20, RGB565(0, 0, 200) } };
	frame(page, 0, 40, vw, 165, box, 2);
	compare("boxes over it", 0, 40, vw, 165, box, 2, 0, page);
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("boxes gone", 0, 40, vw, 165, NULL, 0, 0, page);
	// Night, another page color, it isn't there any more
	gfx_night(1);
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("night", 0, 40, vw, 165, NULL, 0, 1, page);
	gfx_night(0);
	frame(RGB565(255, 255, 255), 0, 40, vw, 165, NULL, 0);
	compare("a light page", 0, 40, vw, 165, NULL, 0, 0, RGB565(255, 255, 255));
	gone = true;
	gfx_picture_rows(0, 165);
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("no longer there", 0, 40, vw, 165, NULL, 0, 0, page);
	gone = false;
	// A page without it, and back: whole again
	frame(page, 0, 0, 0, 0, NULL, 0);
	compare("another page", 0, 0, 0, 0, NULL, 0, 0, page);
	rows_sent = 0;
	frame(page, 0, 40, vw, 165, NULL, 0);
	compare("back", 0, 40, vw, 165, NULL, 0, 0, page);
	// Another picture in the same place: all of it
	rows_sent = 0;
	gfx_frame_begin();
	gfx_clear(page);
	CHECK(gfx_picture(0, 40, vw, 165, other_row, work));
	gfx_flush();
	CHECK(rows_sent == 165);
	frame(page, 0, 40, vw, 165, NULL, 0);
	// Anywhere, any size, with boxes, rows changing: what was sent makes the whole
	for (int i = 0; i < 400; i++) {
		box_t b[3];
		int w = 1 + rand() % vw, h = 1 + rand() % vh, x = rand() % (vw - w + 1), y = rand() % (vh - h + 1), n = rand() % 4;
		for (int k = 0; k < n; k++)
			b[k] = (box_t){ rand() % vw, rand() % vh, 1 + rand() % 90, 1 + rand() % 90, (color_t)(0x0841u * (unsigned)(1 + rand() % 9)) };
		for (int again = 0; again < 3; again++) {
			frame(page, x, y, w, h, b, n);
			compare("anywhere", x, y, w, h, b, n, 0, page);
			int r = rand() % h, r1 = r + 1 + rand() % (h - r);
			for (int k = r; k < r1; k++)
				version[k]++;
			gfx_picture_rows(r, r1);
		}
		if (i % 50 == 0)
			gfx_invalidate();
		frame(page, x, y, w, h, b, n);
		compare("rows new", x, y, w, h, b, n, 0, page);
	}
	CHECK(bad == 0);
	// A panel that can't: the page can go on without
	d.flush_row = NULL;
	gfx_frame_begin();
	gfx_clear(page);
	CHECK(!gfx_picture(0, 0, 10, 10, row, work));
	gfx_flush();
	compare("a panel without", 0, 0, 0, 0, NULL, 0, 0, page);
}

// Capitals (Tactical's menus): every letter that has one, the accented ones too, and nothing else
static void capitals(void)
{
	for (int c = 0; c < 256; c++) {
		int want = (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? c - 0x20 : c;
		CHECK((uint8_t)gfx_upper((char)c) == want);
	}
}

int main(void)
{
	capitals();
	run(true, 10, 5);
	run(false, 10, 5);
	run(false, 0, 0);
	printf("%ld checks\n%s\n", checks, fails ? "FAILED" : "PASSED");
	return fails != 0;
}
