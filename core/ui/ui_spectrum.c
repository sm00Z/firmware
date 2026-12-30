// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Copyright (c) 2026 lyra XE1POC
// Tools > Spectrum (docs/spec/spectrum.md): the signals around a frequency. Above, the levels as they are measured, one
// frequency after the other (radio/spectrum.h); below, the last whole sweeps, the newest on top. Up and Down move a line
// over them, OK listens to its frequency in Monitor Scan, a long OK in the VFO; 1-5 the width, 0 back to the strongest
#include "config.h"
#if CONFIG_SPECTRUM
#include <string.h>
#include "ui_nav.h"
#include "fmt.h"
#include "radio/radio_bands.h"

#define ROWS		32u
#define RETRY_MS	500u	// the radio is busy (a call, a transmission): asked again this often
#define REDRAW_MS	250u	// the levels being measured
#define LO_DBM		(-125)	// level 1 of 15, and 15
#define HI_DBM		(-50)

static const struct { uint32_t step; uint8_t bins; } spans[] = {
	{ 6250, 21 }, { 6250, 41 }, { 6250, SPECTRUM_BINS }, { 12500, SPECTRUM_BINS }, { 25000, SPECTRUM_BINS } };
#define SPANS		(sizeof spans / sizeof spans[0])

static uint8_t history[ROWS][(SPECTRUM_BINS + 1u) / 2u];	// two levels a byte
static uint8_t next, count;
static uint16_t seen;		// the sweep of the newest row
static uint8_t span = 2, cursor;
static bool follow = true;	// the line stays on the strongest signal
static uint32_t center, tried_ms, drawn_ms;

static uint32_t first_hz(void) { return center - spans[span].bins / 2u * spans[span].step; }
static uint32_t cursor_hz(void) { return first_hz() + cursor * spans[span].step; }

// This page's sweep, not one of another place or width still running
static bool ours(const spectrum_t *s)
{
	return s->first_hz == first_hz() && s->step_hz == spans[span].step && s->bins == spans[span].bins;
}

static uint8_t level(uint8_t minus_dbm)
{
	int dbm = -(int)minus_dbm;

	if (minus_dbm == 0)
		return 0;
	return dbm <= LO_DBM ? 1u : dbm >= HI_DBM ? 15u : (uint8_t)(1 + (dbm - LO_DBM) * 14 / (HI_DBM - LO_DBM));
}

static bool receives(uint32_t hz)
{
#if CONFIG_BCAST_FM
	if (radio_bcast_band(hz))
		return false;
#endif
	return board_in_band(hz, false);
}

static void sweep(void)
{
	tried_ms = ui_st.now_ms;
	(void)radio_req_spectrum(center, spans[span].step, spans[span].bins);
}

// Another place or width: the rows are of the old one
static void range(uint32_t hz, uint8_t s)
{
	center = hz;
	span = s;
	cursor = spans[s].bins / 2u;
	next = count = 0;
	seen = 0;
	sweep();
}

static void append(const spectrum_t *s)
{
	uint8_t row[SPECTRUM_BINS], *h = history[next];
	uint16_t sweeps = s->sweeps;

	memcpy(row, s->row, sizeof row);
	__asm__ volatile("" ::: "memory");
	if (s->sweeps != sweeps)
		return;		// written meanwhile: taken on the next tick
	seen = sweeps;
	if (sweeps == 0)
		return;		// just begun
	uint8_t best = 0;
	memset(h, 0, sizeof history[0]);
	for (uint8_t i = 0; i < s->bins; i++) {
		h[i / 2u] |= (uint8_t)(level(row[i]) << (i & 1u) * 4u);
		if (row[i] != 0 && (best == 0 || row[i] < best)) {
			best = row[i];
			if (follow)
				cursor = i;
		}
	}
	next = (uint8_t)((next + 1u) % ROWS);
	if (count < ROWS)
		count++;
	ui_dirty();
}

void ui_spectrum_tick(const radio_view_t *v, uint32_t now_ms)
{
	const spectrum_t *s = radio_spectrum();

	if (v->monitor_scan.restore_fault)
		return;
	if (v->monitor_scan.state == MC_OFF && now_ms - tried_ms >= RETRY_MS)
		sweep();
	if (ours(s) && s->sweeps != seen)
		append(s);
	if (now_ms - drawn_ms >= REDRAW_MS) {
		drawn_ms = now_ms;
		ui_dirty();
	}
}

static void spectrum_enter(void)
{
	uint32_t hz = ui_view()->ch.rx_hz;

	if (!receives(hz))
		hz = board.bands[0].lo_hz + (board.bands[0].hi_hz - board.bands[0].lo_hz) / 2u;
	follow = true;
	range(hz, span);
}

static void spectrum_leave(void)
{
	radio_req_monitor_scan(RADIO_MONITOR_STOP);
}

static void listen(bool vfo)
{
	uint32_t hz = cursor_hz();

	if (!receives(hz))
		return;
	// Monitor Scan names the mode; it covers the bands it scans
	if (!vfo && board_tx_band(hz) >= 0 && !board_manual_fm_tx_only(hz) && !radio_listen_band(hz)) {
		if (radio_req_monitor_scan_list(&hz, 1, 0))
			ui_push(SCR_MONITOR_SCAN, 0);
		return;
	}
	radio_req_monitor_scan(RADIO_MONITOR_STOP);
	radio_req_vfo_set(hz);
	ui_go_home();
}

static bool spectrum_key(const input_event_t *ev)
{
	bool press = ev->gesture == GESTURE_PRESS;

	if ((press || ev->gesture == GESTURE_REPEAT) && (ev->action == ACT_NAV_UP || ev->action == ACT_NAV_DOWN)) {
		bool up = ev->action == ACT_NAV_UP;
		uint8_t bins = spans[span].bins;
		follow = false;
		if (up ? cursor + 1u < bins : cursor > 0) {
			cursor = (uint8_t)(up ? cursor + 1u : cursor - 1u);
		} else {	// over the edge: half a width on, the line one step further
			uint32_t half = bins / 2u * spans[span].step, to = up ? center + half : center - half;
			if (receives(to)) {
				range(to, span);
				cursor = (uint8_t)(up ? bins / 2u + 1u : bins / 2u - 1u);
			}
		}
	} else if (press && ev->action >= ACT_DIGIT_1 && ev->action < ACT_DIGIT_1 + (int)SPANS) {
		range(follow ? center : cursor_hz(), (uint8_t)(ev->action - ACT_DIGIT_1));
	} else if (press && ev->action == ACT_DIGIT_0) {
		follow = true;
		seen = seen == 0 ? 0 : (uint16_t)(seen - 1u);	// the last row again, for its strongest
		if (count != 0) {
			count--;
			next = (uint8_t)((next + ROWS - 1u) % ROWS);
		}
	} else if (ev->action == ACT_SELECT && (press || ev->gesture == GESTURE_LONG)) {
		listen(!press);
		return true;
	} else {
		return false;
	}
	ui_dirty();
	return true;
}

// The color of a level: cold to hot, or its brightness where the screen has one color (the red theme, night mode)
static bool one_color;

static color_t heat(uint8_t lvl)
{
	static const color_t hot[8] = { 0, RGB565(0, 0, 72), RGB565(0, 40, 160), RGB565(0, 132, 164), RGB565(40, 192, 64),
					RGB565(248, 204, 0), RGB565(248, 120, 0), RGB565(248, 32, 0) };
	uint8_t i = lvl / 2u;

	if (gfx_bpp() == 1)
		return i >= 3u ? ui_col.fg : ui_col.bg;
	if (one_color)
		return RGB565(i * 36u, i * 36u, i * 36u);
	return hot[i];
}

static void freq_text(const font_t *f, int x, int y, uint32_t hz, bool right, color_t c)
{
	char t[16];
	sbuf_t b;

	sb_init(&b, t, sizeof t);
	sb_freq(&b, hz);
	gfx_text(f, right ? x - gfx_text_width(f, t) : x, y, t, c);
}

static void spectrum_draw(void)
{
	const radio_view_t *v = ui_view();
	const spectrum_t *s = radio_spectrum();
	const font_t *f = ui_layout.small, *tick = ui_layout.tiny;
	bool on = ours(s) && v->monitor_scan.state != MC_OFF;
	uint8_t bins = spans[span].bins;
	uint32_t khz = (bins - 1u) * (spans[span].step / 10u) / 100u;
	char t[24];
	sbuf_t b;

	sb_init(&b, t, sizeof t);
	if (khz >= 1000u) {
		sb_u32(&b, khz / 1000u, 1);
		sb_chr(&b, '.');
		sb_u32(&b, khz % 1000u / 100u, 1);
		sb_str(&b, " MHz");
	} else {
		sb_u32(&b, khz, 1);
		sb_str(&b, " kHz");
	}
	one_color = gfx_night_mode() != 0 || ui_svc_setting_get(UI_SET_THEME) == UI_THEME_NIGHT;
	gfx_clear(ui_col.bg);
	int w = gfx_width(), y = ui_draw_top(v, &ui_st, TR(SPECTRUM_TITLE, "Spectrum"), t) + 2;

	freq_text(f, 0, y, cursor_hz(), false, ui_col.fg);
	uint8_t here = on ? s->live[cursor] : 0;
	sb_init(&b, t, sizeof t);
	if (here != 0)
		sb_i32(&b, -(int)here);
	else
		sb_str(&b, "--");
	sb_str(&b, " dBm");
	gfx_text(f, w - gfx_text_width(f, t), y, t, ui_col.fg);

	int top = y + f->h + 2, bottom = ui_layout.hint_y - tick->h - 2, h = bottom - top;
	if (v->monitor_scan.restore_fault || !on) {
		gfx_text(f, 0, top, v->monitor_scan.restore_fault ? TR(MSCAN_RESTORE_FAULT_RX, "Restore failed") :
			 TR(SPECTRUM_WAITING, "Waiting for a quiet channel"), ui_col.dim);
	} else if (h >= 24) {
		int bars = h * 2 / 5, base = top + bars, wh = bottom - base - 2;
		gfx_fill(0, top, w, h, gfx_bpp() == 1 ? ui_col.bg : 0);
		for (uint8_t i = 0; i < bins; i++) {
			int x0 = i * w / bins, x1 = (i + 1) * w / bins;
			uint8_t lvl = level(s->live[i]);
			int bh = lvl * (bars - 1) / 15;
			if (bh != 0)
				gfx_fill(x0, base - bh, x1 - x0, bh, gfx_bpp() == 1 ? ui_col.fg : heat(lvl < 2u ? 2u : lvl));
			if (i == s->at)
				gfx_fill(x0, base, x1 - x0, 2, ui_col.fg);	// measured now
		}
		for (uint8_t age = 0; age < count; age++) {
			const uint8_t *row = history[(next + ROWS - 1u - age) % ROWS];
			int y0 = base + 2 + age * wh / (int)ROWS, y1 = base + 2 + (age + 1) * wh / (int)ROWS;
			uint8_t from = 0;
			color_t c = heat(row[0] & 15u);
			for (uint8_t i = 1; i <= bins && y1 > y0; i++) {	// neighbors of one color in one go
				color_t n = i < bins ? heat((row[i / 2u] >> (i & 1u) * 4u) & 15u) : (color_t)~c;
				if (n == c)
					continue;
				if (c != 0)
					gfx_fill(from * w / bins, y0, i * w / bins - from * w / bins, y1 - y0, c);
				from = i;
				c = n;
			}
		}
		int x = (2 * cursor + 1) * w / (2 * bins);
		for (int yy = top; yy < bottom; yy += 4)
			gfx_vline(x, yy, 2, gfx_bpp() == 1 ? ui_col.fg : RGB565(248, 252, 248));
	}
	freq_text(tick, 0, bottom + 1, first_hz(), false, ui_col.dim);
	freq_text(tick, w, bottom + 1, first_hz() + (bins - 1u) * spans[span].step, true, ui_col.dim);
	ui_draw_bottom(&ui_st, TR(SPECTRUM_HINT, "OK listen  1-5 width"));
	ui_draw_banner(&ui_st);
}

const ui_scr_def_t ui_spectrum_screen = {
	.name = "spectrum", .flags = SF_FIELD, .prefix = TRN(SPECTRUM_TITLE, "Spectrum"),
	.draw = spectrum_draw, .key = spectrum_key, .enter = spectrum_enter, .leave = spectrum_leave,
};
#endif
