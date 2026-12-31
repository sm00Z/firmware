// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Satellites (docs/spec/satellites.md): the passes of the next 24 hours, one of them on the sky with its frequency
// followed, and the reminder of a pass before it. The list and the orbit data come with the codeplug
#include "config.h"
#if CONFIG_SATELLITES
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "ui_radar.h"
#include "fmt.h"
#include "font.h"
#include "gfx.h"
#include "i18n.h"
#include "satellite/satellites.h"
#include "radio/alert_sound.h"

#define SAME_PASS_S	600u	// its rise may move so far when it is worked out again
#define SOUND_LATE_MS	60000u	// a reminder's sound waits so long for a call to end

static uint32_t utc;			// this tick's, 0 unknown
static struct {
	satellite_pass_t pass;
	satellite_t sat;
	uint8_t n;			// of its frequencies
	bool armed;			// follow it as it rises
	bool over;
} one;
static struct {
	uint32_t rise[SATELLITES_MAX];	// the pass told last, of each
	satellite_pass_t pass;		// the last of all
	bool any, sound;
	uint32_t ms;
} told;

static bool open_page(void)
{
	uint8_t scr = ui_frame()->scr;
	return scr == SCR_SATELLITES || scr == SCR_SATELLITE || scr == SCR_SATELLITE_PICK;
}
static bool following(void) { return ui_view()->satellite_hz != 0; }
static bool same_pass(const satellite_pass_t *a, const satellite_pass_t *b)
{
	return a->satellite == b->satellite && (a->rise > b->rise ? a->rise - b->rise : b->rise - a->rise) < SAME_PASS_S;
}

// "1:12 h", "34 min"; the last minutes to the second when a page draws them each second
static void put_wait(sbuf_t *b, uint32_t s, bool exact)
{
	if (exact && s < 3600u) {
		sb_mmss(b, s);
	} else if (s >= 3600u) {
		sb_u32(b, s / 3600u, 1);
		sb_chr(b, ':');
		sb_u32(b, s / 60u % 60u, 2);
		sb_str(b, " h");
	} else {
		sb_u32(b, (s + 59u) / 60u, 1);
		sb_str(b, " min");
	}
}

static void put_clock(sbuf_t *b, uint32_t at)
{
	uint32_t m = (uint32_t)((int32_t)(at / 60u) + ui_svc_tz_min()) % 1440u;
	sb_u32(b, m / 60u, 2);
	sb_chr(b, ':');
	sb_u32(b, m % 60u, 2);
}

// --- The passes ---

static satellite_pass_t focused;	// the row the cursor is on: it stays there while the list changes over it
static bool focus_known, entered;

static void list_enter(void)
{
	focus_known = false;
	entered = true;
}
static uint16_t list_count(void) { return utc != 0 ? satellites_passes() : 0; }

static void list_item(uint16_t i, ui_item_t *it)
{
	satellite_pass_t p;
	sbuf_t b;
	if (!satellites_pass((uint8_t)i, &p))
		return;
	str_copy(it->label, sizeof it->label, satellites_name(p.satellite));
	sb_init(&b, it->value, sizeof it->value);
	if (p.rise <= utc)
		sb_str(&b, TR(SAT_VALUE_NOW, "now"));
	else
		put_wait(&b, p.rise - utc, false);
	sb_str(&b, "  ");
	sb_u32(&b, p.height, 1);
	sb_str(&b, GLYPH_DEGREE);
	if (p.height < ui_svc_setting_get(UI_SET_SAT_HEIGHT))
		it->flags |= UI_ITEM_DIM;
}

static const char *list_body(void)
{
	sbuf_t b;
	switch (satellites_state()) {
	case SATELLITES_NO_LIST: return TR(SAT_BODY_NONE, "No satellites yet. The sm00Z editor's Satellites page puts them on the radio");
	case SATELLITES_NO_TIME: return TR(SAT_BODY_NO_TIME, "Waiting for the time from GPS");
	case SATELLITES_NO_PLACE: return TR(SAT_BODY_NO_PLACE, "Waiting for GPS. A fixed position works too: Settings > Location");
	case SATELLITES_OLD: return TR(SAT_BODY_OLD, "The orbit data is too old. The sm00Z editor's Satellites page gets it new");
	default: break;
	}
	uint32_t epoch = satellites_epoch(), age = utc > epoch ? utc - epoch : 0;
	char *text = ui_page_text(&b);
	if (satellites_state() == SATELLITES_WORKING) {
		sb_str(&b, TR(SAT_BODY_WORKING, "Working out the passes"));
		return text;
	}
	sb_str(&b, TR(SAT_BODY_AGE, "Orbit data"));
	sb_chr(&b, ' ');
	sb_u32(&b, age / 86400u, 1);
	sb_chr(&b, ' ');
	sb_str(&b, age / 86400u == 1u ? TR(SAT_BODY_DAY_OLD, "day old") : TR(SAT_BODY_DAYS_OLD, "days old"));
	if (age >= SATELLITES_AGING_S) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(SAT_BODY_RENEW, "Get it new with the sm00Z editor"));
	}
	if (satellites_passes() == 0) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(SAT_BODY_NO_PASSES, "No passes in the next 24 hours"));
	}
	return text;
}

static void open_pass(const satellite_pass_t *p)
{
	memset(&one, 0, sizeof one);
	one.pass = *p;
	(void)satellites_get(p->satellite, &one.sat);
	satellites_watch(p, one.sat.hz[0]);
	if (!ui_raise(SCR_SATELLITE, 0))
		return;
	radio_req_satellite(0);		// it was open with another
}

static void list_select(uint16_t i, bool hold)
{
	satellite_pass_t p;
	(void)hold;
	if (satellites_pass((uint8_t)i, &p))
		open_pass(&p);
}

static void list_context(uint16_t i)
{
	(void)i;
	ui_open_pass_reminder();
}

static bool list_key(const input_event_t *ev)
{
	if (ev->gesture == GESTURE_PRESS && ev->action == ACT_CONTEXT && list_count() == 0) {
		ui_open_pass_reminder();
		return true;
	}
	return false;
}

const ui_scr_def_t ui_satellites_screen = {
	.name = "satellites", .flags = SF_LIST, .prefix = TRN(SAT_TITLE, "Satellites"), .hint = TRN(SAT_HINT_LIST, "OK open  # reminder"),
	.count = list_count, .item = list_item, .body = list_body, .select = list_select, .context = list_context, .key = list_key,
	.enter = list_enter,
};

// --- One pass ---

static bool up_now(void) { return utc >= one.pass.rise && utc < one.pass.set; }

static void line2(int y, const char *label, const char *value)
{
	const font_t *f = ui_layout.small;
	gfx_text(f, 4, y, label, ui_col.dim);
	gfx_text(f, gfx_width() - 4 - gfx_text_width(f, value), y, value, ui_col.fg);
}

static void sky_xy(int cx, int cy, int r, int az, int el, int *x, int *y)
{
	int d = r * (90 - (el < 0 ? 0 : el)) / 90;
	*x = cx + d * ui_isin(az) / 256;
	*y = cy - d * ui_isin(az + 90) / 256;
}

static void draw_sky(int cx, int cy, int r)
{
	const font_t *t = ui_layout.tiny;
	const satellite_now_t *now = satellites_now();
	color_t path = RGB565(60, 140, 240);
	ui_circle(cx, cy, r, ui_col.line);
	ui_circle(cx, cy, r * 2 / 3, ui_col.line);
	ui_circle(cx, cy, r / 3, ui_col.line);
	gfx_hline(cx - r, cy, 2 * r + 1, ui_col.line);
	gfx_vline(cx, cy - r, 2 * r + 1, ui_col.line);
	gfx_text(t, cx + 3, cy - r + 1, "N", ui_col.dim);
	gfx_text(t, cx + r - t->w - 2, cy + 2, "E", ui_col.dim);
	gfx_text(t, cx + 3, cy + r - t->h - 1, "S", ui_col.dim);
	gfx_text(t, cx - r + 3, cy + 2, "W", ui_col.dim);
	uint16_t az;
	uint8_t el;
	int x0 = 0, y0 = 0, x, y;
	for (uint8_t i = 0; satellites_track(i, &az, &el); i++) {
		sky_xy(cx, cy, r, az, el, &x, &y);
		uint32_t at = one.pass.rise + (one.pass.set - one.pass.rise) * i / (SATELLITES_TRACK - 1u);
		if (i != 0)
			gfx_line(x0, y0, x, y, 2, at <= utc ? ui_col.dim : path);
		x0 = x;
		y0 = y;
	}
	if (up_now() && now->utc != 0) {
		sky_xy(cx, cy, r, now->at.azimuth_tenths_deg / 10u, now->at.elevation_tenths_deg / 10, &x, &y);
		ui_disc(x, y, 5, ui_col.fg);
		ui_disc(x, y, 4, RGB565(240, 150, 40));
	}
}

static void put_use(sbuf_t *b)
{
	uint8_t use = one.sat.use[one.n];
	sb_str(b, use == SATELLITE_PICTURES ? TR(SAT_USE_PICTURES, "pictures") : use == SATELLITE_DATA ? TR(SAT_USE_DATA, "data") :
	       TR(SAT_USE_VOICE, "voice"));
}

static void one_draw(void)
{
	static char value[32];
	const ui_layout_t *L = &ui_layout;
	const satellite_now_t *now = satellites_now();
	const font_t *f = L->small;
	uint16_t az;
	uint8_t el;
	sbuf_t b;
	gfx_clear(ui_col.bg);
	int y = ui_draw_top(ui_view(), &ui_st, one.sat.name, NULL) + 2;
	int bottom = ui_st.hints || ui_st.toast ? L->hint_y - 2 : gfx_height() - 2;
	int rh = f->h + 2, plot = bottom - 4 * rh - y - 2, w = gfx_width();
	int r = (plot < w ? plot : w) / 2 - 2, cy = y + r + 1;
	bool up = up_now(), on = following();
	if (r >= 20)
		draw_sky(w / 2, cy, r);
	y = bottom - 4 * rh + 1;
	sb_init(&b, value, sizeof value);
	if (up) {
		int16_t e = now->at.elevation_tenths_deg;
		sb_u32(&b, e > 0 ? (uint32_t)e / 10u : 0, 1);
		sb_str(&b, GLYPH_DEGREE " ");
		sb_compass(&b, now->at.azimuth_tenths_deg / 10u);
		sb_str(&b, ", ");
		sb_str(&b, now->at.range_rate_cm_s < 0 ? TR(SAT_VALUE_RISING, "rising") : TR(SAT_VALUE_SINKING, "sinking"));
		line2(y, TR(SAT_LABEL_HEIGHT, "Height"), value);
		sb_init(&b, value, sizeof value);
		if (one.pass.cut)
			sb_chr(&b, '-');
		else
			put_wait(&b, one.pass.set - utc, true);
		line2(y + rh, TR(SAT_LABEL_SETS_IN, "Sets in"), value);
	} else {
		if (one.over) {
			put_clock(&b, one.pass.rise);
		} else {
			put_wait(&b, one.pass.rise - utc, true);
			if (satellites_track(0, &az, &el)) {
				sb_str(&b, ", ");
				sb_compass(&b, az);
			}
		}
		line2(y, one.over ? TR(SAT_LABEL_ROSE, "Rose") : TR(SAT_LABEL_RISES_IN, "Rises in"), value);
		sb_init(&b, value, sizeof value);
		sb_u32(&b, one.pass.height, 1);
		sb_str(&b, GLYPH_DEGREE ", ");
		put_clock(&b, one.pass.top);
		line2(y + rh, TR(SAT_LABEL_HIGHEST, "Highest"), value);
	}
	y += 2 * rh;
	sb_init(&b, value, sizeof value);
	if (up) {
		sb_freq_mhz(&b, on ? ui_view()->ch.rx_hz : now->shifted != 0 ? now->shifted : one.sat.hz[one.n]);
		line2(y, TR(SAT_LABEL_FREQUENCY, "Frequency"), value);
		int32_t shift = now->shifted != 0 ? (int32_t)(now->shifted - one.sat.hz[one.n]) : 0;
		uint32_t s = (uint32_t)(shift < 0 ? -shift : shift);
		sb_init(&b, value, sizeof value);
		sb_chr(&b, shift < 0 ? '-' : '+');
		sb_u32(&b, s / 1000u, 1);
		sb_chr(&b, '.');
		sb_u32(&b, s % 1000u / 10u, 2);
		sb_str(&b, " kHz, ");
		put_use(&b);
		line2(y + rh, TR(SAT_LABEL_SHIFT, "Shift"), value);
	} else {
		put_clock(&b, one.pass.set);
		if (satellites_track(SATELLITES_TRACK - 1u, &az, &el)) {
			sb_str(&b, ", ");
			sb_compass(&b, az);
		}
		line2(y, one.over ? TR(SAT_LABEL_SET, "Set") : TR(SAT_LABEL_SETS, "Sets"), value);
		sb_init(&b, value, sizeof value);
		sb_freq_mhz(&b, one.sat.hz[one.n]);
		line2(y + rh, value, "");
		sb_init(&b, value, sizeof value);
		put_use(&b);
		line2(y + rh, "", value);
	}
	const char *hint = one.over ? TR(HINT_BACK, "Back") : on || one.armed ?
		(one.sat.hz[1] != 0 ? TR(SAT_HINT_STOP_NEXT, "OK stop  # frequency") : TR(SAT_HINT_STOP, "OK stop  Back")) :
		one.sat.hz[1] != 0 ? TR(SAT_HINT_FOLLOW_NEXT, "OK follow  # frequency") : TR(SAT_HINT_FOLLOW, "OK follow  Back");
	ui_draw_bottom(&ui_st, hint);
	ui_draw_banner(&ui_st);
}

static bool one_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS)
		return false;
	if (ev->action == ACT_SELECT && !one.over) {
		if (following() || one.armed) {
			one.armed = false;
			radio_req_satellite(0);
		} else if (one.sat.hz[0] == 0) {
			ui_toast(TR(SAT_TOAST_NO_FREQUENCY, "No frequency in the list"));
		} else if (up_now()) {
			radio_req_satellite(one.sat.hz[one.n]);
		} else {
			one.armed = true;
			ui_toast(TR(SAT_TOAST_ARMED, "Followed when it rises"));
		}
		ui_dirty();
		return true;
	}
#if CONFIG_SSTV
	if (ev->action == ACT_DIGIT_1 && following()) {		// still followed under that page
		ui_push(SCR_SSTV, 0);
		return true;
	}
#endif
	if (ev->action == ACT_CONTEXT && one.sat.hz[1] != 0) {
		one.n = (uint8_t)(one.n + 1u < SATELLITES_HZ && one.sat.hz[one.n + 1u] != 0 ? one.n + 1u : 0u);
		satellites_watch(&one.pass, one.sat.hz[one.n]);
		if (following())
			radio_req_satellite(one.sat.hz[one.n]);
		ui_dirty();
		return true;
	}
	return false;
}

static void one_leave(void)
{
	one.armed = false;
	satellites_watch(NULL, 0);
	radio_req_satellite(0);
}
static uint16_t one_count(void) { return 1; }

const ui_scr_def_t ui_satellite_screen = {
	.name = "satellite", .count = one_count, .draw = one_draw, .key = one_key, .leave = one_leave,
};

// --- Which are told ---

static uint16_t pick_count(void) { return satellites_count(); }
static void pick_item(uint16_t i, ui_item_t *it)
{
	str_copy(it->label, sizeof it->label, satellites_name((uint8_t)i));
	str_copy(it->value, sizeof it->value, satellites_told((uint8_t)i) ? TR(VALUE_ON, "On") : TR(VALUE_OFF, "Off"));
}
static void pick_select(uint16_t i, bool hold)
{
	(void)hold;
	if (!satellites_tell((uint8_t)i, !satellites_told((uint8_t)i)))
		ui_toast(TR(TOAST_SAVE_FAILED, "Couldn't save: try again"));
	ui_dirty();
}
const ui_scr_def_t ui_satellite_pick_screen = {
	.name = "satellite-pick", .flags = SF_LIST, .prefix = TRN(SAT_TITLE, "Satellites"), .hint = TRN(TRUNK_HINT_SYSTEM, "OK change  Back"),
	.empty = TRN(SAT_EMPTY, "No satellites yet"), .count = pick_count, .item = pick_item, .select = pick_select,
};

// --- The reminder ---

static void remind(const radio_view_t *v)
{
	satellite_pass_t p;
	uint32_t before = (uint32_t)ui_svc_setting_get(UI_SET_SAT_BEFORE) * 60u;
	uint8_t least = (uint8_t)ui_svc_setting_get(UI_SET_SAT_HEIGHT);
	for (uint8_t i = 0; utc != 0 && satellites_pass(i, &p) && p.rise <= utc + before; i++) {
		uint32_t *last = &told.rise[p.satellite];
		if (p.rise <= utc || p.height < least || !satellites_told(p.satellite) || (p.rise < *last + SAME_PASS_S && *last < p.rise + SAME_PASS_S))
			continue;
		*last = p.rise;
		told.pass = p;
		told.any = told.sound = true;
		told.ms = ui_st.now_ms;
		char who[2] = { (char)(p.satellite + 1u), '\0' };
		ui_alerted(ALERT_SND_SATELLITE, who, 0);
	}
	if (told.sound && (v->state == RS_IDLE || ui_st.now_ms - told.ms >= SOUND_LATE_MS)) {
		told.sound = false;
		ui_svc_alert_again(ALERT_SND_SATELLITE);
	}
}

bool ui_satellite_alert_text(sbuf_t *b)
{
	const satellite_pass_t *p = &told.pass;
	if (!told.any)
		return false;
	if (p->rise > utc) {
		sb_str(b, TR(SAT_ALERT_RISES_IN, "Rises in"));
		sb_chr(b, ' ');
		put_wait(b, p->rise - utc, false);
	} else {
		sb_str(b, TR(SAT_ALERT_UP, "It is up"));
	}
	sb_chr(b, '\n');
	sb_u32(b, p->height, 1);
	sb_str(b, GLYPH_DEGREE ", ");
	put_clock(b, p->rise);
	sb_chr(b, '-');
	put_clock(b, p->set);
	return true;
}

void ui_satellite_alert_open(void) { open_pass(&told.pass); }

// --- Every tick ---

void ui_satellites_poll(const radio_view_t *v)
{
	static uint32_t drawn;
	static uint8_t state, passes;
	bool reminder = ui_svc_setting_get(UI_SET_SAT_REMIND) != 0, page = open_page();
	bool watched = ui_on_stack(SCR_SATELLITE, 0) || ui_frame()->scr == SCR_SATELLITE;
	if (!reminder)
		memset(told.rise, 0, sizeof told.rise);		// on again: anew
	if (!reminder && !page && !watched)
		return;
	uint8_t scr = ui_frame()->scr;
	utc = ui_svc_satellites(reminder || page);
	if (reminder)
		remind(v);
	if (watched && utc != 0) {
		satellite_pass_t p;
		if (utc >= one.pass.set && !one.pass.cut && !one.over) {
			one.over = true;
			one.armed = false;
			if (following()) {
				radio_req_satellite(0);
				ui_toast(TR(SAT_TOAST_OVER, "It has set"));
			}
		}
		if (one.armed && up_now()) {
			one.armed = false;
			radio_req_satellite(one.sat.hz[one.n]);
			ui_wake();
		}
		// Worked out again meanwhile, with a better place or fresh data
		for (uint8_t i = 0; !one.over && satellites_pass(i, &p); i++) {
			if (same_pass(&p, &one.pass) && (p.set != one.pass.set || p.rise > utc))
				one.pass = p;
		}
	}
	if (scr == SCR_SATELLITES) {
		ui_frame_t *f = ui_frame();
		satellite_pass_t p;
		if (entered) {		// at the next pass, not at the first that isn't dim
			entered = false;
			f->focus = f->top = 0;
		}
		if (satellites_passes() != passes && focus_known) {	// the row stays under the cursor
			for (uint8_t i = 0; satellites_pass(i, &p); i++) {
				if (same_pass(&p, &focused)) {
					f->top = f->top + i > f->focus ? (uint16_t)(f->top + i - f->focus) : 0u;
					f->focus = i;
				}
			}
		}
		focus_known = satellites_pass((uint8_t)f->focus, &focused) && f->focus != 0;	// (the first row stays the first)
	}
	// The page of one is drawn each second, the list when a minute or its rows change
	uint32_t is = scr == SCR_SATELLITE ? utc : utc / 60u;
	if (page && (is != drawn || state != satellites_state() || passes != satellites_passes())) {
		drawn = is;
		ui_dirty();
	}
	state = satellites_state();
	passes = satellites_passes();
}
#endif
