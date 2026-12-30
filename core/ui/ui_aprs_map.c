// SPDX-License-Identifier: MIT
// Copyright (c) 2026 N2UGS
// The APRS Map (docs/spec/aprs-map.md): Tools > APRS Map, or a side key. First its mode: APRS tracking (the VFO on the
// APRS frequency, FM, no tones, wide; everything put back on the way out) or My position (the radio stays where it
// is). Then the heard stations, each with its APRS symbol, and our own position, on the street map the CPS wrote to
// the data flash, or on a radar of distance rings without one (or with one that fails its checksum). Each packet heard
// shows its station for 8 seconds.
#include "config.h"
#if CONFIG_APRS_MAP
#include <string.h>
#include "ui_nav.h"
#include "ui_screens.h"
#include "ui_svc.h"
#include "ui_svc_aprs.h"
#include "gfx.h"
#include "fmt.h"
#include "i18n.h"
#include "aprs/aprs_map.h"
#include "ui_radar.h"
#include "radio/radio.h"
#include "codeplug/codeplug.h"

#define WEAK __attribute__((weak))
// The map's bytes: ui_svc_aprs.c on the radio (its area of the data flash), the simulator's file in the tests
WEAK bool ui_svc_map_read(uint32_t off, void *buf, uint32_t len) { (void)off; (void)buf; (void)len; return false; }

#define NOTICE_MS	8000u
#define CHECK_BYTES	16384u	// the checksum read per tick: a 2 MiB map checked in a few seconds
static const uint16_t scales[] = { 512, 256, 128, 64, 32, 16, 8, 4, 2 };	// meters a pixel
#define ZOOMS		(sizeof scales / sizeof scales[0])

enum { MAP_UNKNOWN, MAP_NONE, MAP_CHECKING, MAP_OK, MAP_BAD };
enum { MODE_NONE, MODE_TRACK, MODE_POSITION };

static aprs_map_t mp;
static uint8_t mst = MAP_UNKNOWN;
static uint32_t chk_off, chk_crc;
static int chk_pct;
static uint8_t mode, zoom = 3;
static bool follow = true;		// the view on our position (5 puts it back after a pan)
static int32_t vx, vy;			// the view's center: map meters (radar: meters from our position)
static uint32_t notice_until, frames_seen;
static char notice_text[64];
static uint32_t tick_ms;
// Tracking: what the radio was on, to put back
static struct {
	bool saved, vfo;
	uint16_t zone, pos;
	channel_t vch;
	bool vch_ok, vam, scan, dual;
} back;

// --- The map in the data flash ---

static uint32_t map_serial;	// codeplug_serial() when found: a CPS write (a new map) finds it again

static void map_find(void)
{
	if (mst != MAP_UNKNOWN && codeplug_serial() == map_serial)
		return;
	map_serial = codeplug_serial();
	if (!aprs_map_open(&mp, ui_svc_map_read)) {
		mst = MAP_NONE;
		return;
	}
	mst = MAP_CHECKING;
	chk_off = chk_crc = 0;
	chk_pct = 0;
}

// The CPS wrote a new map: read it again (the codeplug serial changes on every write)
void ui_aprs_map_reset(void)
{
	mst = MAP_UNKNOWN;
}

// --- Drawing ---

// A road's color and width: the major roads warm and wider, streets plain, water blue, rail gray
static void line_style(const ui_radar_t *v, uint8_t cls, color_t *c, int *t)
{
	bool b = v->bright;
	*t = 1;
	switch (cls) {
	case APRS_MAP_MOTORWAY: *c = RGB565(232, 128, 52); *t = v->scale <= 64 ? 3 : 2; break;
	case APRS_MAP_TRUNK: *c = RGB565(236, 156, 64); *t = v->scale <= 64 ? 3 : 2; break;
	case APRS_MAP_PRIMARY: *c = b ? RGB565(226, 178, 40) : RGB565(240, 196, 80); *t = v->scale <= 32 ? 2 : 1; break;
	case APRS_MAP_SECONDARY: *c = b ? RGB565(200, 170, 90) : RGB565(205, 185, 120); *t = v->scale <= 16 ? 2 : 1; break;
	case APRS_MAP_TERTIARY: *c = b ? RGB565(150, 150, 156) : RGB565(150, 150, 156); break;
	case APRS_MAP_STREET: *c = b ? RGB565(178, 178, 184) : RGB565(96, 98, 104); break;
	case APRS_MAP_MINOR: *c = b ? RGB565(206, 206, 210) : RGB565(70, 72, 78); break;
	case APRS_MAP_RAIL: *c = b ? RGB565(120, 120, 124) : RGB565(140, 140, 146); break;
	case APRS_MAP_RIVER: *c = RGB565(64, 140, 230); *t = v->scale <= 16 ? 2 : 1; break;
	case APRS_MAP_STREAM: case APRS_MAP_WATER: *c = RGB565(90, 160, 235); break;
	case APRS_MAP_PARK: *c = RGB565(70, 160, 90); break;
	default: *c = RGB565(128, 128, 128); break;
	}
}

static void seg(void *ctx, uint8_t cls, int32_t ax, int32_t ay, int32_t bx, int32_t by)
{
	const ui_radar_t *v = ctx;
	int32_t x0, y0, x1, y1;
	ui_radar_px(v, ax, ay, &x0, &y0);
	ui_radar_px(v, bx, by, &x1, &y1);
	if (!ui_radar_clip(v, &x0, &y0, &x1, &y1))
		return;
	color_t c;
	int t;
	line_style(v, cls, &c, &t);
	gfx_line(x0, y0, x1, y1, t, c);
}

// --- APRS symbols: this firmware's own small drawings of the common ones (14 px), the rest a colored disc with the
// symbol's character (an overlay's character for an overlaid symbol) ---
#define K	RGB565(20, 20, 20)
#define W	RGB565(255, 255, 255)
#define R	RGB565(220, 40, 40)
#define B	RGB565(30, 100, 220)
#define G	RGB565(40, 160, 70)
#define Y	RGB565(245, 190, 30)

static void sym_vehicle(int x, int y, color_t body, bool tall)
{
	int h = tall ? 7 : 5;
	gfx_round_fill(x - 6, y - h + 1, 13, h, body);
	gfx_fill(x + (tall ? 1 : -2), y - h + 2, 4, 2, RGB565(200, 230, 255));	// a window
	ui_radar_dot(x - 4, y + 2, 2, K);
	ui_radar_dot(x + 4, y + 2, 2, K);
}

void ui_aprs_symbol(int x, int y, char table, char code)
{
	const font_t *tf = ui_layout.tiny;
	bool primary = table == '/';
	if (primary || table == '\\') {
		switch (code) {
		case '>': sym_vehicle(x, y, R, false); return;			// car
		case 'j': sym_vehicle(x, y, G, false); return;			// jeep
		case 'k': case 'u': sym_vehicle(x, y, B, true); return;		// truck, 18-wheeler
		case 'v': case 'R': sym_vehicle(x, y, RGB565(236, 236, 240), true); return;	// van, RV
		case 'U': sym_vehicle(x, y, Y, true); return;			// bus
		case 'f': sym_vehicle(x, y, R, true); gfx_fill(x - 5, y - 7, 10, 1, W); return;	// fire truck
		case 'a':							// ambulance
			sym_vehicle(x, y, W, true);
			gfx_fill(x - 1, y - 5, 3, 1, R);
			gfx_fill(x, y - 6, 1, 3, R);
			return;
		case '[': case 'p': case 'e':					// a person
			ui_radar_dot(x, y - 5, 2, primary ? R : B);
			gfx_line(x, y - 3, x, y + 2, 2, primary ? R : B);
			gfx_line(x, y + 2, x - 3, y + 6, 2, primary ? R : B);
			gfx_line(x, y + 2, x + 3, y + 6, 2, primary ? R : B);
			gfx_line(x - 3, y - 1, x + 3, y - 1, 2, primary ? R : B);
			return;
		case 'b':							// bicycle
			gfx_round_fill(x - 7, y - 1, 6, 6, K);
			gfx_round_fill(x - 6, y, 4, 4, W);
			gfx_round_fill(x + 1, y - 1, 6, 6, K);
			gfx_round_fill(x + 2, y, 4, 4, W);
			gfx_line(x - 4, y + 2, x, y - 3, 1, B);
			gfx_line(x, y - 3, x + 4, y + 2, 1, B);
			return;
		case '<':							// motorcycle
			ui_radar_dot(x - 5, y + 2, 2, K);
			ui_radar_dot(x + 5, y + 2, 2, K);
			gfx_line(x - 5, y + 1, x + 5, y - 2, 3, R);
			return;
		case '-': case 'y': case 'h':					// house (with a yagi)
			gfx_fill(x - 5, y - 1, 11, 7, primary ? B : G);
			for (int k = 0; k < 6; k++)
				gfx_hline(x - k, y - 2 - (5 - k), 2 * k + 1, R);
			if (code == 'y')
				gfx_line(x + 4, y - 8, x + 4, y - 2, 1, K);
			return;
		case '#':							// digipeater
			ui_radar_dot(x, y, 7, G);
			gfx_text(tf, x - tf->w / 2, y - tf->h / 2, "D", W);
			return;
		case '&':							// gateway (iGate in the alternate table)
			for (int k = 0; k < 7; k++)
				gfx_hline(x - k, y - 6 + k, 2 * k + 1, K), gfx_hline(x - k, y + 6 - k, 2 * k + 1, K);
			gfx_text(tf, x - tf->w / 2, y - tf->h / 2, primary ? "G" : "I", W);
			return;
		case '_':							// weather station
			ui_radar_dot(x, y, 7, B);
			gfx_text(tf, x - tf->w / 2, y - tf->h / 2, "W", W);
			return;
		case 'O':							// balloon
			ui_radar_dot(x, y - 3, 5, R);
			gfx_line(x, y + 2, x, y + 7, 1, K);
			return;
		case '\'': case '^': case 'X':					// aircraft, helicopter
			gfx_line(x, y - 7, x, y + 6, 3, primary ? B : R);
			gfx_line(x - 7, y - 1, x + 7, y - 1, 3, primary ? B : R);
			gfx_line(x - 3, y + 5, x + 3, y + 5, 2, primary ? B : R);
			return;
		case 's': case 'Y': case 'C':					// ship, yacht, canoe
			for (int k = 0; k < 4; k++)
				gfx_hline(x - 7 + k, y + 2 + k, 15 - 2 * k, B);
			gfx_line(x, y + 2, x, y - 7, 1, K);
			if (code == 'Y')
				for (int k = 0; k < 7; k++)
					gfx_hline(x + 1, y - 7 + k, k + 1, W);
			return;
		case '!':							// police
			ui_radar_dot(x, y, 7, B);
			gfx_text(tf, x - tf->w / 2, y - tf->h / 2, "P", W);
			return;
		case '+':							// Red Cross
			gfx_fill(x - 6, y - 6, 13, 13, W);
			gfx_fill(x - 4, y - 1, 9, 3, R);
			gfx_fill(x - 1, y - 4, 3, 9, R);
			return;
		case 'r':							// antenna, tower
			gfx_line(x, y - 7, x - 5, y + 6, 1, R);
			gfx_line(x, y - 7, x + 5, y + 6, 1, R);
			gfx_line(x - 3, y, x + 3, y, 1, R);
			ui_radar_dot(x, y - 7, 1, R);
			return;
		case '=':							// train
			gfx_round_fill(x - 6, y - 6, 13, 10, K);
			gfx_fill(x - 4, y - 4, 9, 3, W);
			ui_radar_dot(x - 3, y + 5, 1, K);
			ui_radar_dot(x + 3, y + 5, 1, K);
			return;
		case '$':							// phone
			gfx_line(x - 4, y - 4, x + 4, y + 4, 3, K);
			ui_radar_dot(x - 5, y - 4, 2, K);
			ui_radar_dot(x + 4, y + 5, 2, K);
			return;
		case 'l':							// laptop
			gfx_fill(x - 5, y - 6, 11, 8, K);
			gfx_fill(x - 4, y - 5, 9, 6, B);
			gfx_fill(x - 7, y + 2, 15, 3, K);
			return;
		default:
			break;
		}
	}
	// Anything else: a disc, blue for the primary table, green for the alternate, the symbol's character in it (an
	// overlay's for an overlaid symbol)
	char ch[2] = { primary || table == '\\' ? code : table, 0 };
	ui_radar_dot(x, y, 6, primary ? B : G);
	if ((unsigned char)ch[0] > ' ' && (unsigned char)ch[0] < 127)
		gfx_text(tf, x - gfx_text_width(tf, ch) / 2, y - tf->h / 2, ch, W);
}
#undef K
#undef W
#undef R
#undef B
#undef G
#undef Y

// Miles or kilometers: Settings > Display > Units; without that setting miles in North America (the APRS region)
static bool miles(void)
{
#if CONFIG_UNITS
	return fmt_imperial;
#else
	aprs_cfg_t c;
	ui_svc_aprs_cfg(&c);
	return c.region == APRS_REGION_NA;
#endif
}

static void sb_dist(sbuf_t *b, uint32_t m)
{
	if (miles()) {
		uint32_t ft = m * 3281u / 1000u;
		if (ft < 1000u) {
			sb_u32(b, ft, 1);
			sb_str(b, " ft");
		} else {
			uint32_t t = (m * 10u + 804u) / 1609u;	// tenths of a mile
			sb_u32(b, t / 10u, 1);
			if (t < 100u) {
				sb_chr(b, '.');
				sb_u32(b, t % 10u, 1);
			}
			sb_str(b, " mi");
		}
	} else if (m < 1000u) {
		sb_u32(b, m, 1);
		sb_str(b, " m");
	} else {
		sb_u32(b, m / 1000u, 1);
		if (m < 100000u) {
			sb_chr(b, '.');
			sb_u32(b, (m % 1000u) / 100u, 1);
		}
		sb_str(b, " km");
	}
}

static const char *compass(uint16_t deg)
{
	static const char *const n[] = { "N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE", "S", "SSW", "SW", "WSW", "W",
		"WNW", "NW", "NNW" };
	return n[((deg % 360u) * 16u + 180u) / 360u % 16u];
}

static const char *map_title(void)
{
	if (mode == MODE_TRACK)
		return TR(APRS_MAP_TITLE_TRACK, "APRS Track");
	return mst == MAP_OK || mst == MAP_CHECKING ? TR(APRS_MAP_TITLE_MAP, "APRS Map") : TR(APRS_MAP_TITLE_RADAR, "APRS Radar");
}

static void map_draw(void)
{
	const radio_view_t *rv = ui_view();
	const ui_layout_t *L = &ui_layout;
	const font_t *tf = L->tiny;
	int w = gfx_width();
	bool bright = ui_theme_get() == UI_THEME_LIGHT;
	map_find();
	gfx_clear(ui_col.bg);
	int top = ui_draw_top(rv, &ui_st, map_title(), NULL) + 2;
	int bottom = (ui_st.hints || ui_st.toast) ? L->hint_y - 2 : gfx_height() - 2;
	ui_radar_t v = { 4, top, w - 4, bottom, 0, 0, scales[zoom], bright };
	color_t paper = bright ? RGB565(244, 241, 234) : RGB565(22, 24, 28);
	gfx_round_fill(v.x0, v.y0, v.x1 - v.x0, v.y1 - v.y0, paper);
	int32_t lat, lon;
	bool own = ui_radar_own(&lat, &lon);
	bool on_map = mst == MAP_OK || mst == MAP_CHECKING;
	int32_t ox = 0, oy = 0;	// our position in the view's meters
	if (on_map && own)
		aprs_map_xy(&mp, lat, lon, &ox, &oy);
	if (follow) {
		if (on_map && own) {
			vx = ox;
			vy = oy;
		} else if (on_map) {
			vx = (int32_t)mp.width / 2;
			vy = (int32_t)mp.height / 2;
		} else {
			vx = vy = 0;
		}
	}
	v.cx = vx;
	v.cy = vy;
	gfx_clip(v.x0 + 1, v.y0 + 1, v.x1 - 1, v.y1 - 1);
	if (on_map) {
		uint8_t k = v.scale >= 64 ? 0 : v.scale >= 16 ? 1 : 2;
		int32_t hw = (v.x1 - v.x0) / 2 * v.scale, hh = (v.y1 - v.y0) / 2 * v.scale;
		if (k >= mp.levels)
			k = (uint8_t)(mp.levels - 1u);
		if (!aprs_map_walk(&mp, ui_svc_map_read, k, v.cx - hw, v.cy - hh, v.cx + hw, v.cy + hh, seg, &v))
			mst = MAP_BAD;
	} else {
		ui_radar_rings(&v, sb_dist);
	}
	// The stations heard, with their symbols and calls
	// Stations: the symbols first, then the calls where they fit (right of the symbol, else left, else none: the
	// newest stations first, so a crowd keeps their calls). Nothing covers our own mark.
	int32_t mx = 0, my = 0;
	if (own)
		ui_radar_px(&v, on_map ? ox : 0, on_map ? oy : 0, &mx, &my);
	ui_box_t taken[APRS_STATIONS * 2 + 1];
	uint8_t nt = 0;
	if (own)
		taken[nt++] = (ui_box_t){ (int16_t)(mx - 9), (int16_t)(my - 9), (int16_t)(mx + 9), (int16_t)(my + 9) };
	struct { int16_t x, y; char call[12]; } at[APRS_STATIONS];	// KB2ABCD-15 and its end
	uint8_t na = 0;
	uint8_t n = ui_svc_aprs_station_count();
	for (uint8_t i = 0; i < n && na < APRS_STATIONS; i++) {
		aprs_station_t st;
		if (!ui_svc_aprs_station(i, &st) || !st.has_pos)
			continue;
		int32_t sx, sy, px, py;
		if (on_map)
			aprs_map_xy(&mp, st.lat, st.lon, &sx, &sy);
		else if (own)
			ui_radar_offset(lat, lon, st.lat, st.lon, &sx, &sy);
		else
			continue;
		ui_radar_px(&v, sx, sy, &px, &py);
		if (px < v.x0 - 8 || px > v.x1 + 8 || py < v.y0 - 8 || py > v.y1 + 8)
			continue;
		ui_aprs_symbol(px, py, st.sym_table, st.sym_code);
		taken[nt++] = (ui_box_t){ (int16_t)(px - 7), (int16_t)(py - 7), (int16_t)(px + 7), (int16_t)(py + 7) };
		at[na].x = (int16_t)px;
		at[na].y = (int16_t)py;
		str_copy(at[na].call, sizeof at[na].call, st.call);
		na++;
	}
	for (uint8_t i = 0; i < na; i++) {
		int tw = gfx_text_width(tf, at[i].call);
		int ty = at[i].y - tf->h / 2;
		ui_box_t r = { (int16_t)(at[i].x + 9), (int16_t)ty, (int16_t)(at[i].x + 9 + tw), (int16_t)(ty + tf->h) };
		ui_box_t l = { (int16_t)(at[i].x - 9 - tw), (int16_t)ty, (int16_t)(at[i].x - 9), (int16_t)(ty + tf->h) };
		const ui_box_t *pick = NULL;
		if (r.x1 <= v.x1 && ui_box_free(&r, taken, nt, i + (own ? 1 : 0)))
			pick = &r;
		else if (l.x0 >= v.x0 && ui_box_free(&l, taken, nt, i + (own ? 1 : 0)))
			pick = &l;
		if (pick == NULL)
			continue;
		gfx_fill(pick->x0 - 1, pick->y0, pick->x1 - pick->x0 + 2, pick->y1 - pick->y0, paper);	// over the roads
		gfx_text(tf, pick->x0, pick->y0, at[i].call, RGB565(200, 40, 160));
		if (nt < sizeof taken / sizeof taken[0])
			taken[nt++] = *pick;
	}
	// Us: a red dot with a white rim and a cross
	if (own) {
		gfx_line(mx - 9, my, mx + 9, my, 1, RGB565(220, 40, 40));
		gfx_line(mx, my - 9, mx, my + 9, 1, RGB565(220, 40, 40));
		ui_radar_dot(mx, my, 5, RGB565(255, 255, 255));
		ui_radar_dot(mx, my, 3, RGB565(220, 40, 40));
	}
	gfx_clip_off();
	// The scale, the map's name or its state, and the last packet
	char buf[64];
	sbuf_t b;
	sb_init(&b, buf, sizeof buf);
	sb_dist(&b, (uint32_t)v.scale * 40u);
	int sy = v.y1 - tf->h - 6;
	gfx_fill(v.x0 + 6, sy - 1, (gfx_text_width(tf, buf) > 40 ? gfx_text_width(tf, buf) : 40) + 4, tf->h + 5, paper);
	gfx_fill(v.x0 + 8, sy + tf->h + 1, 40, 2, ui_col.fg);
	gfx_text(tf, v.x0 + 8, sy, buf, ui_col.fg);
	sb_init(&b, buf, sizeof buf);
	if (mst == MAP_CHECKING) {
		sb_str(&b, TR(APRS_MAP_CHECKING, "Checking map "));
		sb_u32(&b, (uint32_t)chk_pct, 1);
		sb_chr(&b, '%');
	} else if (mst == MAP_OK) {
		sb_str(&b, mp.name);
	} else if (mst == MAP_BAD) {
		sb_str(&b, TR(APRS_MAP_DAMAGED, "Map damaged: radar"));
	}
	if (!own) {
		if (buf[0])
			sb_str(&b, "  ");
		sb_str(&b, TR(APRS_MAP_NO_FIX, "No GPS fix"));
	}
	if (buf[0]) {
		gfx_fill(v.x0 + 6, v.y0 + 3, gfx_text_width(tf, buf) + 4, tf->h + 2, paper);
		gfx_text(tf, v.x0 + 8, v.y0 + 4, buf, mst == MAP_BAD || !own ? ui_col.warn : ui_col.dim);
	}
	if (ui_st.now_ms < notice_until && notice_text[0]) {
		int nh = L->small->h + 8;
		gfx_round_fill(v.x0 + 4, v.y1 - nh - 4, v.x1 - v.x0 - 8, nh, bright ? RGB565(255, 255, 255) : RGB565(44, 44, 48));
		char fit[64];
		gfx_text_fit(L->small, notice_text, v.x1 - v.x0 - 20, fit, sizeof fit);
		gfx_text(L->small, v.x0 + 10, v.y1 - nh, fit, ui_col.fg);
	}
	// Panned away: how to come back; else how to move
	ui_draw_bottom(&ui_st, follow ? TR(APRS_MAP_HINT, "Up/Dn zoom  2468 move") : TR(APRS_MAP_HINT_BACK, "Up/Dn zoom  5 back"));
	ui_draw_banner(&ui_st);
}

static bool map_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_REPEAT)
		return false;
	int32_t step = scales[zoom] * 40;
	int8_t d = -1;
	switch (ev->action) {
	case ACT_NAV_UP: if (zoom + 1u < ZOOMS) zoom++; break;
	case ACT_NAV_DOWN: if (zoom > 0) zoom--; break;
	case ACT_NAV_LEFT: d = 4; break;
	case ACT_NAV_RIGHT: d = 6; break;
	case ACT_APRS_MAP: ui_pop(); return true;
	default:
		if (ev->action >= ACT_DIGIT_0 && ev->action <= ACT_DIGIT_9)
			d = (int8_t)(ev->action - ACT_DIGIT_0);
		else
			return false;
	}
	if (d >= 0) {
		if (d == 1 && zoom > 0) zoom--;
		else if (d == 3 && zoom + 1u < ZOOMS) zoom++;
		else if (d == 5) follow = true;
		else if (d == 2 || d == 4 || d == 6 || d == 8) {
			if (follow) {
				follow = false;
				// vx, vy hold the last drawn center
			}
			if (d == 2) vy += step;
			if (d == 8) vy -= step;
			if (d == 4) vx -= step;
			if (d == 6) vx += step;
		}
	}
	ui_dirty();
	return true;
}

// --- Tracking: the VFO on the APRS frequency ---

static void track_start(void)
{
	const radio_view_t *rv = ui_view();
	aprs_view_t av;
	uint32_t hz = ui_svc_aprs_view(&av) ? av.freq_hz : 0;	// the APRS frequency in use (Tools > APRS)
	if (hz == 0 || rv->state == RS_TX) {
		ui_toast(TR(APRS_MAP_NO_FREQ, "No APRS frequency: Tools > APRS"));
		mode = MODE_POSITION;
		return;
	}
	back.saved = true;
	back.vfo = rv->vfo;
	back.zone = rv->zone_index;
	back.pos = rv->zone_pos;
	back.vch_ok = ui_svc_vfo_get(rv->vfo_index, &back.vch);
	back.vam = rv->vfo_am_kept;
	back.scan = rv->scan;
#if CONFIG_DUAL_WATCH
	back.dual = ui_dual_hold();
	if (!back.dual)		// (its two channels are a scan of the radio core's)
#endif
	if (rv->scan)
		(void)ui_svc_scan(false);
	radio_req_vfo_set(hz);		// opens the VFO there
	(void)ui_svc_vfo_mode(RADIO_MODE_FM, 0);
	subtone_t none = { TONE_NONE, 0 };
	radio_req_tone(RADIO_TONE_BOTH, none);
	radio_req_bandwidth(RADIO_BW_25K);
}

static void track_end(void)
{
	if (!back.saved)
		return;
	back.saved = false;
	if (back.vch_ok) {	// the VFO as it was
		radio_req_vfo_set(back.vch.rx_hz);
		(void)ui_svc_vfo_mode(back.vch.mode, back.vam ? VFO_VARIANT_AM : VFO_VARIANT_DEFAULT);
		radio_req_tone(RADIO_TONE_RX, back.vch.rx_tone);
		radio_req_tone(RADIO_TONE_TX, back.vch.tx_tone);
		radio_req_bandwidth((radio_bw_t)back.vch.bw);
	}
	if (!back.vfo) {
		radio_req_vfo(false);
		radio_req_zone(back.zone);
		radio_req_zone_pos(back.pos);
	}
#if CONFIG_DUAL_WATCH
	if (back.dual) {
		ui_dual_resume();
		return;
	}
#endif
	if (back.scan)
		(void)ui_svc_scan(true);
}

static void map_enter(void)
{
	follow = true;
	map_find();
	if (mode == MODE_TRACK)
		track_start();
}

static void map_leave(void)
{
	if (mode == MODE_TRACK)
		track_end();
	mode = MODE_NONE;
}

const ui_scr_def_t ui_aprs_map_screen = {
	.name = "aprs-map", .flags = SF_FIELD, .draw = map_draw, .key = map_key, .enter = map_enter, .leave = map_leave,
};

// --- The mode, first ---

static uint16_t mode_count(void) { return 2; }

static void mode_item(uint16_t i, ui_item_t *it)
{
	str_copy(it->label, sizeof it->label, i == 0 ? TR(APRS_MAP_MODE_TRACK, "Tracking") :
		 TR(APRS_MAP_MODE_POSITION, "My position"));
	str_copy(it->value, sizeof it->value, i == 0 ? TR(APRS_MAP_MODE_TRACK_NOTE, "tunes APRS") : "");
	it->num = (char)('1' + i);
	it->icon = UI_ICON_MAP;
}

static void mode_select(uint16_t i, bool hold)
{
	(void)hold;
	ui_pop();
	mode = i == 0 ? MODE_TRACK : MODE_POSITION;
	ui_push(SCR_APRS_MAP, 0);
}

const ui_scr_def_t ui_aprs_map_mode_screen = {
	.name = "aprs-map-mode", .flags = SF_LIST | SF_NUMBERED, .prefix = TRN(APRS_MAP_TITLE_MAP, "APRS Map"),
	.hint = TRN(APRS_MAP_MODE_HINT, "1-2 open  Back"), .count = mode_count, .item = mode_item, .select = mode_select,
};

// The side key's APRS Map: the mode screen, or out of the map when it's open
void ui_aprs_map_key(void)
{
	uint8_t scr = ui_frame()->scr;
	if (scr == SCR_APRS_MAP) {
		ui_pop();
		return;
	}
	if (scr != SCR_APRS_MAP_MODE)
		ui_push(SCR_APRS_MAP_MODE, 0);
}

// --- Each tick: the checksum a part at a time, a packet's notice, the map redrawn ---
void ui_aprs_map_tick(uint32_t now_ms)
{
	aprs_view_t av;
	bool aprs = ui_svc_aprs_view(&av);
	bool on = ui_frame()->scr == SCR_APRS_MAP;
	if (aprs && av.rx_frames != frames_seen) {
		bool first = frames_seen == 0 && av.rx_frames > 1u;
		frames_seen = av.rx_frames;
		// the station heard last: its call, how far and which way, its comment
		aprs_station_t st, best;
		bool found = false;
		for (uint8_t i = 0; i < ui_svc_aprs_station_count(); i++)
			if (ui_svc_aprs_station(i, &st) && (!found || st.heard_ms > best.heard_ms)) {
				best = st;
				found = true;
			}
		if (found && !first) {
			sbuf_t b;
			sb_init(&b, notice_text, sizeof notice_text);
			sb_str(&b, best.call);
			uint32_t m;
			uint16_t deg;
			if (ui_svc_aprs_range(&best, &m, &deg)) {
				sb_chr(&b, ' ');
				sb_dist(&b, m);
				sb_chr(&b, ' ');
				sb_str(&b, compass(deg));
			}
			if (best.text[0]) {
				sb_str(&b, "  ");
				sb_str(&b, best.text);
			}
			notice_until = now_ms + NOTICE_MS;
			if (on)
				ui_dirty();
			else
				ui_toast(notice_text);
		}
	}
	if (!on)
		return;
	if (mst == MAP_CHECKING) {
		int r = aprs_map_check(&mp, ui_svc_map_read, &chk_off, &chk_crc, CHECK_BYTES);
		if (r < 0)
			mst = MAP_BAD;
		else if (r == 100)
			mst = MAP_OK;
		if (r != chk_pct || mst != MAP_CHECKING)
			ui_dirty();
		chk_pct = r;
	}
	if (now_ms - tick_ms >= 1000u || (notice_until && now_ms >= notice_until && now_ms - notice_until < 200u)) {
		tick_ms = now_ms;
		ui_dirty();	// the stations move, the notice ends
	}
}
#endif
