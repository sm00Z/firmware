// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Boats (docs/spec/ais.md): the boats, shore stations and sea marks heard on the marine data channels while the page
// is open, the one heard last first; what one of them says; and all of them on a radar around our position
#include "config.h"
#if CONFIG_AIS
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "ui_radar.h"
#include "fmt.h"
#include "font.h"
#include "gfx.h"
#include "i18n.h"
#include "ais/ais_list.h"
#include "storage/heardlog.h"
#include "aprs/aprs_fmt.h"

#define PAST_MS		1800000u	// a boat heard longer ago is drawn dim: it is elsewhere by now
#define NAMES		8u		// on the radar at once

static ais_station_t row;	// the one read last: a draw or a key at a time
static uint32_t open_mmsi;
static bool clear_sure;
static const uint16_t scales[] = { 1024, 512, 256, 128, 64, 32, 16, 8 };	// meters a pixel
#define ZOOMS		(sizeof scales / sizeof scales[0])
static uint8_t zoom;		// of scales[]
static bool zoom_fits;		// as near as all of them fit, until the user picks one

static bool listening(void) { return ui_view()->heard == RADIO_LIST_ON && ui_view()->heard_kind == HEARD_BOATS; }
static const ais_list_t *boats(void) { return radio_heard(); }
static void ships_on(void)
{
	clear_sure = false;
	radio_req_heard(HEARD_BOATS, RADIO_HEARD_LISTEN);
}
static void ships_leave(void) { radio_req_heard(HEARD_BOATS, RADIO_HEARD_END); }
static uint16_t ships_count(void) { return listening() ? ais_list_count(boats()) : 0; }

static void put_name(sbuf_t *b)
{
	if (row.name[0] != '\0')
		sb_str(b, row.name);
	else
		sb_u32(b, row.mmsi, 9);
}

// How far and which way, when it said where it is and we know where we are
static bool put_range(sbuf_t *b)
{
	int32_t lat, lon;
	if (row.lat_e7 == AIS_NO_POS || !ui_radar_own(&lat, &lon))
		return false;
	sb_range(b, aprs_distance_m(lat, lon, row.lat_e7, row.lon_e7), aprs_bearing_deg(lat, lon, row.lat_e7, row.lon_e7));
	return true;
}

static void put_age(sbuf_t *b)
{
	if (row.old)
		sb_str(b, TR(SHIPS_VALUE_EARLIER, "earlier"));
	else
		sb_age_long(b, ui_st.now_ms - row.ms);
}

static void ships_item(uint16_t i, ui_item_t *it)
{
	sbuf_t b;
	if (!listening() || !ais_list_at(boats(), (uint8_t)i, &row))
		return;
	sb_init(&b, it->label, sizeof it->label);
	put_name(&b);
	sb_init(&b, it->value, sizeof it->value);
	if (!put_range(&b))
		put_age(&b);
	if (row.old || ui_st.now_ms - row.ms > PAST_MS)
		it->flags |= UI_ITEM_DIM;
}

static const char *ships_body(void)
{
	sbuf_t b;
	switch (ui_view()->heard) {
	case RADIO_LIST_REFUSED: return TR(SHIPS_BODY_REFUSED, "Not possible now. OK tries again");
	case RADIO_LIST_OFF: return TR(PAGERS_BODY_STOPPED, "Stopped. OK listens again");
	default: break;
	}
	sb_init(&b, message_buffer, sizeof message_buffer);
	sb_freq(&b, ui_view()->ch.rx_hz);
	sb_str(&b, " MHz, ");
	sb_str(&b, TR(PAGERS_BODY_EXPERIMENTAL, "experimental"));
	if (listening() && ships_count() == 0) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(SHIPS_EMPTY, "No boats heard yet"));
	}
	return message_buffer;
}

static void ships_select(uint16_t i, bool hold)
{
	(void)hold;
	clear_sure = false;
	if (listening() && ais_list_at(boats(), (uint8_t)i, &row)) {
		open_mmsi = row.mmsi;
		ui_push(SCR_SHIP, 0);
	}
}

static void ships_context(uint16_t i)
{
	(void)i;
	if (!listening())
		return;
	if (clear_sure) {
		clear_sure = false;
		radio_req_heard(HEARD_BOATS, RADIO_HEARD_CLEAR);
		ui_toast(TR(SHIPS_TOAST_CLEARED, "List cleared"));
	} else {
		clear_sure = true;
		ui_toast(TR(SHIPS_TOAST_SURE, "# again: clear the list"));
	}
	ui_dirty();
}

static bool ships_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS)
		return false;
	if (ev->action != ACT_CONTEXT)
		clear_sure = false;
	if (ev->action == ACT_DIGIT_1 && listening()) {
		ui_push(SCR_SHIPS_RADAR, 0);
		return true;
	}
	if (ev->action == ACT_SELECT && (ui_view()->heard == RADIO_LIST_OFF || ui_view()->heard == RADIO_LIST_REFUSED)) {
		ships_on();
		return true;
	}
	return false;
}

// --- One of them ---

static const char *kind_name(void)
{
	switch (row.kind) {
	case AIS_BASE: return TR(SHIPS_KIND_BASE, "Shore station");
	case AIS_MARK: return TR(SHIPS_KIND_MARK, "Sea mark");
	default: break;
	}
	switch (row.type) {
	case 30: return TR(SHIPS_KIND_FISHING, "Fishing boat");
	case 31: case 32: case 52: return TR(SHIPS_KIND_TUG, "Tug");
	case 35: return TR(SHIPS_KIND_MILITARY, "Military");
	case 36: return TR(SHIPS_KIND_SAIL, "Sailing boat");
	case 37: return TR(SHIPS_KIND_PLEASURE, "Pleasure craft");
	case 50: return TR(SHIPS_KIND_PILOT, "Pilot boat");
	case 51: return TR(SHIPS_KIND_RESCUE, "Search and rescue");
	case 55: return TR(SHIPS_KIND_POLICE, "Law enforcement");
	default: break;
	}
	switch (row.type / 10u) {
	case 4: return TR(SHIPS_KIND_FAST, "High-speed craft");
	case 6: return TR(SHIPS_KIND_PASSENGER, "Passenger ship");
	case 7: return TR(SHIPS_KIND_CARGO, "Cargo ship");
	case 8: return TR(SHIPS_KIND_TANKER, "Tanker");
	default: return row.kind == AIS_SHIP_B ? TR(SHIPS_KIND_SMALL, "Small boat") : TR(SHIPS_KIND_SHIP, "Ship");
	}
}

static const char *status_name(void)
{
	switch (row.status) {
	case 0: case 8: return TR(SHIPS_STATUS_WAY, "Under way");
	case 1: return TR(SHIPS_STATUS_ANCHOR, "At anchor");
	case 2: return TR(SHIPS_STATUS_NO_COMMAND, "Not under command");
	case 3: return TR(SHIPS_STATUS_RESTRICTED, "Restricted movement");
	case 4: return TR(SHIPS_STATUS_DRAUGHT, "Limited by depth");
	case 5: return TR(SHIPS_STATUS_MOORED, "Moored");
	case 6: return TR(SHIPS_STATUS_AGROUND, "Aground");
	case 7: return TR(SHIPS_STATUS_FISHING, "Fishing");
	case 14: return TR(SHIPS_STATUS_SART, "Distress beacon");
	default: return NULL;
	}
}

enum { F_KIND, F_STATUS, F_RANGE, F_SPEED, F_COURSE, F_DEST, F_HEARD, F_CALL, F_MMSI, F_LAT, F_LON, F_NOTE, F_COUNT };

static bool has(uint8_t f)
{
	switch (f) {
	case F_STATUS: return row.kind == AIS_SHIP_A && status_name() != NULL;
	case F_RANGE: {
		int32_t a, b;
		return row.lat_e7 != AIS_NO_POS && ui_radar_own(&a, &b);
	}
	case F_SPEED: return row.speed < AIS_NO_SPEED;
	case F_COURSE: return row.course < AIS_NO_COURSE && row.speed != 0;
	case F_DEST: return row.dest[0] != '\0';
	case F_CALL: return row.call[0] != '\0';
	case F_LAT: case F_LON: return row.lat_e7 != AIS_NO_POS;
	default: return true;
	}
}

static bool ship_load(void) { return listening() && ais_list_find(boats(), open_mmsi, &row); }

static uint16_t ship_count(void)
{
	uint16_t n = 0;
	if (ship_load())
		for (uint8_t f = 0; f < F_COUNT; f++)
			n = (uint16_t)(n + has(f));
	return n;
}

static const char *ship_title(void)
{
	static char t[AIS_NAME + 1u];
	sbuf_t b;
	if (ship_load()) {
		sb_init(&b, t, sizeof t);
		put_name(&b);
	}
	return t;
}

static void ship_item(uint16_t i, ui_item_t *it)
{
	static const tr_id_t names[F_COUNT] = {
		[F_KIND] = TRN(SHIPS_ROW_KIND, "Kind"), [F_STATUS] = TRN(SHIPS_ROW_STATUS, "Status"),
		[F_RANGE] = TRN(SHIPS_ROW_DISTANCE, "Distance"), [F_SPEED] = TRN(SHIPS_ROW_SPEED, "Speed"),
		[F_COURSE] = TRN(SHIPS_ROW_COURSE, "Course"), [F_DEST] = TRN(SHIPS_ROW_DEST, "Bound for"),
		[F_HEARD] = TRN(SHIPS_ROW_HEARD, "Heard"), [F_CALL] = TRN(SHIPS_ROW_CALL, "Call sign"),
		[F_MMSI] = TRX(SHIPS_ROW_MMSI, "MMSI"), [F_LAT] = TRN(SHIPS_ROW_LAT, "Latitude"),
		[F_LON] = TRN(SHIPS_ROW_LON, "Longitude"), [F_NOTE] = TRN(SHIPS_ROW_NOTE, "Not for navigation"),
	};
	sbuf_t b;
	uint8_t f = 0;
	if (!ship_load())
		return;
	for (;; f++) {
		if (f >= F_COUNT)
			return;
		if (has(f) && i-- == 0)
			break;
	}
	str_copy(it->label, sizeof it->label, tr(names[f]));
	sb_init(&b, it->value, sizeof it->value);
	switch (f) {
	case F_KIND: sb_str(&b, kind_name()); break;
	case F_STATUS: sb_str(&b, status_name()); break;
	case F_RANGE: (void)put_range(&b); break;
	case F_SPEED:		// knots, as at sea, and the units in use
		sb_u32(&b, row.speed / 10u, 1);
		sb_chr(&b, '.');
		sb_u32(&b, row.speed % 10u, 1);
		sb_str(&b, " kn ");
		sb_speed(&b, (row.speed * 1852u + 5000u) / 10000u);
		break;
	case F_COURSE: {
		uint16_t deg = (uint16_t)((row.course + 5u) / 10u % 360u);
		sb_u32(&b, deg, 3);
		sb_chr(&b, ' ');
		sb_compass(&b, deg);
		break;
	}
	case F_DEST: sb_str(&b, row.dest); break;
	case F_HEARD: put_age(&b); break;
	case F_CALL: sb_str(&b, row.call); break;
	case F_MMSI: sb_u32(&b, row.mmsi, 9); break;
	case F_LAT: sb_coord(&b, row.lat_e7, 'N', 'S'); break;
	case F_LON: sb_coord(&b, row.lon_e7, 'E', 'W'); break;
	default: it->flags |= UI_ITEM_DIM; break;
	}
}

// --- The radar ---

static bool in_view(const ui_radar_t *v, int32_t lat0, int32_t lon0, int32_t lat, int32_t lon, int32_t *px, int32_t *py)
{
	int32_t x, y;
	if (lat == AIS_NO_POS)
		return false;
	ui_radar_offset(lat0, lon0, lat, lon, &x, &y);
	ui_radar_px(v, x, y, px, py);
	return *px >= v->x0 + 3 && *px < v->x1 - 3 && *py >= v->y0 + 3 && *py < v->y1 - 3;
}

static ui_box_t around(int32_t x, int32_t y, int r)
{
	return (ui_box_t){ (int16_t)(x - r), (int16_t)(y - r), (int16_t)(x + r + 1), (int16_t)(y + r + 1) };
}

static void radar_draw(void)
{
	const ui_layout_t *L = &ui_layout;
	const font_t *tf = L->tiny;
	bool bright = ui_theme_get() == UI_THEME_LIGHT;
	gfx_clear(ui_col.bg);
	int top = ui_draw_top(ui_view(), &ui_st, TR(SHIPS_TITLE_RADAR, "Boats Radar"), NULL) + 2;
	int bottom = (ui_st.hints || ui_st.toast) ? L->hint_y - 2 : gfx_height() - 2;
	ui_radar_t v = { 4, top, gfx_width() - 4, bottom, 0, 0, scales[zoom], bright };
	color_t paper = bright ? RGB565(244, 241, 234) : RGB565(22, 24, 28);
	gfx_round_fill(v.x0, v.y0, v.x1 - v.x0, v.y1 - v.y0, paper);
	const ais_list_t *l = boats();
	int32_t lat = 0, lon = 0, x, y;
	bool own = ui_radar_own(&lat, &lon), center = own;
	uint8_t n = (uint8_t)ships_count(), shown = 0;
	const char *note = NULL;
	for (uint8_t i = 0; i < n && !center; i++) {	// without our position: around the one heard last that gave its own
		if (ais_list_at(l, i, &row) && row.lat_e7 != AIS_NO_POS) {
			lat = row.lat_e7;
			lon = row.lon_e7;
			center = true;
		}
	}
	if (zoom_fits) {
		for (zoom = center && n != 0 ? ZOOMS - 1u : 3u; zoom > 0; zoom--) {
			bool all = true;
			v.scale = scales[zoom];
			for (uint8_t k = 0; k < AIS_KEPT && all; k++)
				all = l->st[k].mmsi == 0 || l->st[k].lat_e7 == AIS_NO_POS ||
				      in_view(&v, lat, lon, l->st[k].lat_e7, l->st[k].lon_e7, &x, &y);
			if (all)
				break;
		}
		v.scale = scales[zoom];
	}
	gfx_clip(v.x0 + 1, v.y0 + 1, v.x1 - 1, v.y1 - 1);
	if (center)
		ui_radar_rings(&v, sb_distance);
	for (uint8_t i = n; center && i-- > 0;) {	// the newest over the others
		if (!ais_list_at(l, i, &row) || !in_view(&v, lat, lon, row.lat_e7, row.lon_e7, &x, &y))
			continue;
		bool past = row.old || ui_st.now_ms - row.ms > PAST_MS;
		color_t c = past ? ui_col.dim : row.kind == AIS_SHIP_A ? RGB565(60, 140, 240) : row.kind == AIS_SHIP_B ?
			    RGB565(50, 170, 80) : row.kind == AIS_MARK ? RGB565(240, 150, 40) : RGB565(150, 150, 156);
		if (row.course < AIS_NO_COURSE && row.speed >= 5u && row.speed < AIS_NO_SPEED) {	// where it is heading
			const int8_t *d = ui_radar_circle[(4u - ((row.course + 112u) / 225u)) & 15u];
			gfx_line(x, y, x + d[0] * 13 / 64, y - d[1] * 13 / 64, 2, c);
		}
		ui_radar_dot(x, y, 4, paper);
		ui_radar_dot(x, y, 3, c);
		shown++;
	}
	if (own) {
		ui_radar_px(&v, 0, 0, &x, &y);
		ui_radar_dot(x, y, 5, RGB565(255, 255, 255));
		ui_radar_dot(x, y, 3, RGB565(220, 40, 40));
	}
	// The names, of the ones heard last, right or left of their dots where nothing is in the way
	ui_box_t taken[NAMES + 1];
	uint8_t nt = 0;
	if (own)
		taken[nt++] = around(x, y, 5);
	for (uint8_t i = 0; center && i < n && nt <= NAMES; i++) {
		char name[AIS_NAME + 1u];
		sbuf_t b;
		if (!ais_list_at(l, i, &row) || !in_view(&v, lat, lon, row.lat_e7, row.lon_e7, &x, &y))
			continue;
		sb_init(&b, name, sizeof name);
		put_name(&b);
		int tw = gfx_text_width(tf, name);
		for (int side = 0; side < 2; side++) {
			int tx = side == 0 ? x + 6 : x - 6 - tw;
			ui_box_t r = { (int16_t)tx, (int16_t)(y - tf->h / 2), (int16_t)(tx + tw), (int16_t)(y - tf->h / 2 + tf->h) };
			bool free = tx > v.x0 && tx + tw < v.x1 && ui_box_free(&r, taken, nt, 0xFF);
			for (uint8_t k = 0; k < AIS_KEPT && free; k++) {
				int32_t ox, oy;
				if (l->st[k].mmsi != 0 && l->st[k].mmsi != row.mmsi &&
				    in_view(&v, lat, lon, l->st[k].lat_e7, l->st[k].lon_e7, &ox, &oy)) {
					ui_box_t o = around(ox, oy, 3);
					free = ui_box_free(&r, &o, 1, 0xFF);
				}
			}
			if (free) {
				gfx_text(tf, r.x0, r.y0, name, ui_col.fg);
				taken[nt++] = r;
				break;
			}
		}
	}
	if (!listening())
		note = TR(PAGERS_BODY_STOPPED, "Stopped. OK listens again");
	else if (!center)
		note = n == 0 ? TR(SHIPS_EMPTY, "No boats heard yet") : TR(SHIPS_RADAR_NO_POSITION, "No positions yet");
	else if (!own)
		note = TR(SHIPS_RADAR_NO_GPS, "No GPS position");
	else if (shown == 0 && n != 0)
		note = TR(SHIPS_RADAR_FARTHER, "None this near: Dn");
	if (note != NULL)
		gfx_text(L->small, v.x0 + 8, v.y1 - L->small->h - 4, note, ui_col.fg);
	gfx_clip_off();
	ui_draw_bottom(&ui_st, TR(SHIPS_RADAR_HINT, "Up/Dn zoom  Back"));
	ui_draw_banner(&ui_st);
}

static bool radar_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_REPEAT)
		return false;
	if ((ev->action == ACT_NAV_UP || ev->action == ACT_DIGIT_3) && zoom + 1u < ZOOMS)
		zoom++;
	else if ((ev->action == ACT_NAV_DOWN || ev->action == ACT_DIGIT_1) && zoom > 0)
		zoom--;
	else if (ev->action == ACT_SELECT && ev->gesture == GESTURE_PRESS && !listening())
		ships_on();
	else
		return false;
	zoom_fits = false;
	ui_dirty();
	return true;
}

static void radar_enter(void) { zoom_fits = true; }
static uint16_t one_page(void) { return 1; }

const ui_scr_def_t ui_ships_screen = {
	.name = "boats", .flags = SF_LIST | SF_FIELD, .prefix = TRN(SHIPS_TITLE_LIST, "Boats"),
	.hint = TRN(SHIPS_HINT_LIST, "OK  1 radar  # clear"),
	.count = ships_count, .item = ships_item, .body = ships_body, .select = ships_select, .context = ships_context,
	.key = ships_key, .enter = ships_on, .leave = ships_leave,
};
const ui_scr_def_t ui_ship_screen = {
	.name = "boat", .flags = SF_LIST | SF_FIELD, .title = ship_title, .hint = TRN(HINT_BACK, "Back"),
	.empty = TRN(SHIPS_EMPTY_ONE, "No longer in the list"), .count = ship_count, .item = ship_item,
};
const ui_scr_def_t ui_ships_radar_screen = {
	.name = "boats-radar", .flags = SF_FIELD, .count = one_page, .draw = radar_draw, .key = radar_key, .enter = radar_enter,
};
#endif
