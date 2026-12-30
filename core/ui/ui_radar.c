// SPDX-License-Identifier: MIT
// Copyright (c) 2026 N2UGS
// Copyright (c) 2026 The sm00Z Authors (changes)
// A radar of distance rings (ui_radar.h), from the APRS Map
#include "config.h"
#if CONFIG_APRS_MAP || CONFIG_AIS
#include "ui_radar.h"
#include "ui_screens.h"
#include "ui_svc.h"

// Ours: the GPS's, else the fixed one (Settings > Location)
bool ui_radar_own(int32_t *lat, int32_t *lon)
{
	return ui_svc_place(lat, lon);
}

// Meters east and north from (lat0, lon0) to (lat, lon): flat earth, fine for the radar's few hundred km
void ui_radar_offset(int32_t lat0, int32_t lon0, int32_t lat, int32_t lon, int32_t *dx, int32_t *dy)
{
	// cos(latitude) from a table of every 5 degrees, x 1024
	static const uint16_t cosq[] = { 1024, 1020, 1008, 989, 962, 928, 887, 839, 784, 724, 658, 587, 512, 433, 350,
		265, 178, 89, 0 };
	int32_t a = lat0 < 0 ? -lat0 : lat0;
	uint32_t i = (uint32_t)(a / 50000000), f = (uint32_t)(a % 50000000);
	if (i >= 18u) {
		i = 17u;
		f = 50000000u;
	}
	int32_t c = (int32_t)(cosq[i] - (int32_t)(((int64_t)(cosq[i] - cosq[i + 1]) * f) / 50000000));
	*dx = (int32_t)(((int64_t)(lon - lon0) * 111320 * c) / (1024 * 10000000LL));
	*dy = (int32_t)(((int64_t)(lat - lat0) * 110574) / 10000000LL);
}

void ui_radar_px(const ui_radar_t *v, int32_t x, int32_t y, int32_t *px, int32_t *py)
{
	*px = (v->x0 + v->x1) / 2 + (x - v->cx) / v->scale;
	*py = (v->y0 + v->y1) / 2 - (y - v->cy) / v->scale;
}

// A segment clipped to the viewport (Liang-Barsky): false when none of it is inside
bool ui_radar_clip(const ui_radar_t *v, int32_t *ax, int32_t *ay, int32_t *bx, int32_t *by)
{
	int64_t x0 = *ax, y0 = *ay, dx = *bx - *ax, dy = *by - *ay;
	int64_t p[4] = { -dx, dx, -dy, dy }, q[4] = { x0 - v->x0, v->x1 - 1 - x0, y0 - v->y0, v->y1 - 1 - y0 };
	int64_t t0n = 0, t0d = 1, t1n = 1, t1d = 1;	// t0 = t0n / t0d, t1 = t1n / t1d
	for (int i = 0; i < 4; i++) {
		if (p[i] == 0) {
			if (q[i] < 0)
				return false;
			continue;
		}
		int64_t n = q[i], d = p[i];
		if (d < 0) {	// entering: t >= n / d
			n = -n;
			d = -d;
			if (n * t0d > t0n * d) {	// n / d > t0
				t0n = n;
				t0d = d;
			}
		} else if (n * t1d < t1n * d) {	// leaving: t <= n / d
			t1n = n;
			t1d = d;
		}
		if (t0n * t1d > t1n * t0d)
			return false;
	}
	*ax = (int32_t)(x0 + dx * t0n / t0d);
	*ay = (int32_t)(y0 + dy * t0n / t0d);
	*bx = (int32_t)(x0 + dx * t1n / t1d);
	*by = (int32_t)(y0 + dy * t1n / t1d);
	return true;
}

// A filled circle
void ui_radar_dot(int x, int y, int r, color_t c)
{
	gfx_round_fill(x - r, y - r, 2 * r + 1, 2 * r + 1, c);
}

const int8_t ui_radar_circle[17][2] = { { 64, 0 }, { 59, 24 }, { 45, 45 }, { 24, 59 }, { 0, 64 }, { -24, 59 }, { -45, 45 },
	{ -59, 24 }, { -64, 0 }, { -59, -24 }, { -45, -45 }, { -24, -59 }, { 0, -64 }, { 24, -59 }, { 45, -45 }, { 59, -24 },
	{ 64, 0 } };

// The radar's rings: the one that fits the view's half width, then two inside it
void ui_radar_rings(const ui_radar_t *v, void (*sb_dist)(sbuf_t *b, uint32_t m))
{
	const font_t *tf = ui_layout.tiny;
	color_t ring = v->bright ? RGB565(190, 190, 196) : RGB565(60, 64, 72);
	int32_t half = (int32_t)((v->x1 - v->x0) / 2) * v->scale;	// meters to the edge
	static const uint32_t nice[] = { 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000 };
	uint32_t step = nice[0];
	for (unsigned i = 0; i < sizeof nice / sizeof nice[0]; i++)
		if (nice[i] * 3u <= (uint32_t)half)
			step = nice[i];
	int32_t ox, oy;
	ui_radar_px(v, 0, 0, &ox, &oy);
	for (int k = 1; k <= 3; k++) {
		int r = (int)(step * (uint32_t)k / (uint32_t)v->scale);
		const int8_t (*cs)[2] = ui_radar_circle;	// a circle of short segments
		for (int i = 0; i < 16; i++) {
			int32_t ax = ox + cs[i][0] * r / 64, ay = oy + cs[i][1] * r / 64;
			int32_t bx = ox + cs[i + 1][0] * r / 64, by = oy + cs[i + 1][1] * r / 64;
			ui_radar_t vv = *v;
			if (ui_radar_clip(&vv, &ax, &ay, &bx, &by))
				gfx_line(ax, ay, bx, by, 1, ring);
		}
		char buf[16];
		sbuf_t b;
		sb_init(&b, buf, sizeof buf);
		sb_dist(&b, step * (uint32_t)k);
		if (oy - r - tf->h >= v->y0 && ox + 2 < v->x1 - gfx_text_width(tf, buf))
			gfx_text(tf, ox + 2, oy - r - tf->h, buf, ui_col.dim);
	}
}

// Whether r misses every box but skip (its own station's symbol)
bool ui_box_free(const ui_box_t *r, const ui_box_t *taken, uint8_t n, uint8_t skip)
{
	for (uint8_t k = 0; k < n; k++)
		if (k != skip && r->x0 < taken[k].x1 && taken[k].x0 < r->x1 && r->y0 < taken[k].y1 && taken[k].y0 < r->y1)
			return false;
	return true;
}
#endif
