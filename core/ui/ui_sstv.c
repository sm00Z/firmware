// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > SSTV pictures (docs/spec/sstv.md 6): listening while the page is open, the picture being received line by line in its
// colors, the latest ten that are kept, one of them. Everything shown is read from the pictures on the flash
#include "config.h"
#if CONFIG_SSTV
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "fmt.h"
#include "font.h"
#include "gfx.h"
#include "i18n.h"
#include "radio/radio.h"
#include "sstv/sstv_store.h"

#define WIDEST		220	// of the picture: row() works in one buffer, and more would run over what it still reads
#define EMPTY		RGB565(0x18, 0x18, 0x18)	// lines that aren't there

static sstv_pic_t shown;	// on the screen: the one being received, or the saved one that is open
static bool live;		// ... is the one being received
static uint16_t shown_w, shown_h;	// as it is drawn
static uint32_t sure;		// # was pressed once on this one: again deletes it

static bool listening(void) { return ui_view()->sstv == RADIO_LIST_START || ui_view()->sstv == RADIO_LIST_ON; }
static bool on_top(uint8_t scr) { return ui_frame()->scr == scr; }

// --- The picture ---

// Its first row in the picture: one whose start wasn't heard is the end of it
static uint16_t first_row(const sstv_pic_t *p)
{
	uint16_t all = sstv_mode_rows(p->mode);
	return !live && (p->flags & SSTV_LATE) && p->rows < all ? (uint16_t)(all - p->rows) : 0;
}

static uint16_t to565(int y, int cb, int cr)	// studio range (Rec. 601)
{
	int l = 298 * (y - 16) + 128, r, g, b;
	cb -= 128;
	cr -= 128;
	r = (l + 409 * cr) >> 8;
	g = (l - 100 * cb - 208 * cr) >> 8;
	b = (l + 516 * cb) >> 8;
	r = r < 0 ? 0 : r > 255 ? 255 : r;
	g = g < 0 ? 0 : g > 255 ? 255 : g;
	b = b < 0 ? 0 : b > 255 ? 255 : b;
	return RGB565(r, g, b);
}

static bool row(uint16_t y, uint16_t *buf)
{
	// The row's 640 bytes at the buffer's end, the pixels from its start: they never reach what is still to be read
	uint8_t *in = (uint8_t *)buf + GFX_PICTURE_BUF - 2u * SSTV_WIDTH, *c = in + SSTV_WIDTH;
	uint16_t from = first_row(&shown), at = (uint16_t)((2u * y + 1u) * sstv_mode_rows(shown.mode) / (2u * shown_h));
	bool there = at >= from && at < from + shown.rows && sstv_store_row(shown.number, (uint16_t)(at - from), in, c);
	for (uint32_t x = 0; x < shown_w; x++) {
		if (!there) {
			buf[x] = EMPTY;
			continue;
		}
		// Between the two points it falls: letters stay readable
		uint32_t pos = x * SSTV_WIDTH * 16u / shown_w, i = pos / 16u, part = pos % 16u;
		int l = (int)((in[i] * (16u - part) + in[i < SSTV_WIDTH - 1u ? i + 1u : i] * part + 8u) / 16u);
		buf[x] = to565(l, c[i / 2u], c[SSTV_WIDTH / 2u + i / 2u]);
	}
	return true;
}

static void line2(int y, const char *label, const char *value)
{
	const font_t *f = ui_layout.small;
	gfx_text(f, 4, y, label, ui_col.dim);
	gfx_text(f, gfx_width() - 4 - gfx_text_width(f, value), y, value, ui_col.fg);
}

static uint32_t percent(const sstv_pic_t *p) { return p->rows * 100u / sstv_mode_rows(p->mode); }

static void put_when(sbuf_t *b, const sstv_pic_t *p)
{
	if (p->time == 0) {		// the clock wasn't set
		sb_str(b, TR(SSTV_TITLE_ONE, "Picture"));
		sb_chr(b, ' ');
		sb_u32(b, p->number, 1);
		return;
	}
	uint32_t t = (uint32_t)((int32_t)p->time + p->tz * 900);
	sb_date(b, t);
	sb_chr(b, ' ');
	sb_time(b, t);
}

// The picture and what is known of it, on its page and while it is received
static void draw_picture(const char *title, const char *hint)
{
	static char value[32];
	const ui_layout_t *L = &ui_layout;
	uint16_t rows = sstv_mode_rows(shown.mode);
	sbuf_t b;
	gfx_clear(ui_col.bg);
	int y = ui_draw_top(ui_view(), &ui_st, title, NULL) + 2;
	int bottom = ui_st.hints || ui_st.toast ? L->hint_y - 2 : gfx_height() - 2;
	int rh = L->small->h + 2, room = bottom - 3 * rh - y - 2, w = gfx_width() < WIDEST ? gfx_width() : WIDEST;
	int h = w * rows / (int)SSTV_WIDTH;
	if (h > room) {
		h = room;
		w = h * (int)SSTV_WIDTH / rows;
	}
	if (h >= 20) {
		shown_w = (uint16_t)w;
		shown_h = (uint16_t)h;
		(void)gfx_picture((gfx_width() - w) / 2, y, w, h, row, (uint16_t *)(void *)ui_page_text(&b));
	}
	y = bottom - 3 * rh + 1;
	line2(y, TR(SSTV_LABEL_MODE, "Mode"), sstv_mode_name(shown.mode));
	sb_init(&b, value, sizeof value);
	sb_freq_mhz(&b, live ? ui_view()->ch.rx_hz : shown.hz);
	line2(y + rh, TR(SSTV_LABEL_FREQUENCY, "Frequency"), value);
	sb_init(&b, value, sizeof value);
	sb_u32(&b, percent(&shown), 1);
	sb_chr(&b, '%');
	if (live && !(shown.flags & SSTV_LATE)) {
		sb_str(&b, ", ");
		sb_u32(&b, sstv_mode_seconds(shown.mode) * (uint32_t)(rows - shown.rows) / rows, 1);
		sb_str(&b, TR(SSTV_VALUE_LEFT, " s left"));
	} else if (!live && shown.from[0] != '\0') {
		sb_str(&b, ", ");
		sb_str(&b, shown.from);
	}
	line2(y + 2 * rh, TR(SSTV_LABEL_RECEIVED, "Received"), value);
	ui_draw_bottom(&ui_st, hint);
	ui_draw_banner(&ui_st);
}

// Rows of the picture on the screen that came in: from which of its rows on
static void rows_new(uint16_t from)
{
	uint16_t all = sstv_mode_rows(shown.mode);
	gfx_picture_rows(from * shown_h / all, (shown.rows * shown_h + all - 1u) / all + 1);
}

// --- Listening ---

static void sstv_enter(void)
{
	live = false;
	shown.number = 0;
	radio_req_sstv(RADIO_SSTV_LISTEN);
}
static void sstv_leave(void) { radio_req_sstv(RADIO_SSTV_END); }
static uint16_t sstv_count(void) { return 0; }

static const char *sstv_body(void)
{
	sbuf_t b;
	if (ui_view()->sstv == RADIO_LIST_REFUSED)
		return TR(SSTV_BODY_REFUSED, "Not possible now. OK tries again");
	char *text = ui_page_text(&b);
	if (listening()) {
		sb_freq(&b, ui_view()->ch.rx_hz);
		sb_str(&b, " MHz, ");
		sb_str(&b, TR(SSTV_BODY_EXPERIMENTAL, "experimental"));
		sb_chr(&b, '\n');
		sb_str(&b, TR(SSTV_BODY_LISTENING, "Listening for a picture"));
	} else {
		sb_str(&b, TR(SSTV_BODY_STOPPED, "Stopped. OK listens again"));
	}
	sb_chr(&b, '\n');
	sb_str(&b, TR(SSTV_BODY_SAVED, "Saved pictures:"));
	sb_chr(&b, ' ');
	sb_u32(&b, sstv_store_count(), 1);
	return text;
}

static void sstv_draw(void)
{
	const char *hint = !listening() ? TR(SSTV_HINT_LISTEN, "OK listen  1 pictures") :
		ui_view()->sstv_away ? TR(SSTV_HINT_AWAY, "OK  1 pictures  # MHz") : TR(SSTV_HINT_STOP, "OK stop  1 pictures");
	if (live) {
		draw_picture(TR(SSTV_TITLE, "SSTV pictures"), hint);
		return;
	}
	ui_list_t l = { .prefix = TR(SSTV_TITLE, "SSTV pictures"), .body = sstv_body(), .top = &ui_frame()->top, .hint = hint };
	ui_draw_list(ui_view(), &ui_st, &l);
}

static bool sstv_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS)
		return false;
	if (ev->action == ACT_SELECT) {
		radio_req_sstv(listening() ? RADIO_SSTV_END : RADIO_SSTV_LISTEN);
		return true;
	}
	if (ev->action == ACT_CONTEXT && ui_view()->sstv_away) {
		radio_req_sstv(RADIO_SSTV_NEXT);
		return true;
	}
	if (ev->action == ACT_DIGIT_1) {
		ui_push(SCR_SSTV_LIST, 0);
		return true;
	}
	return false;
}

const ui_scr_def_t ui_sstv_screen = {
	.name = "sstv", .count = sstv_count, .draw = sstv_draw, .key = sstv_key, .enter = sstv_enter, .leave = sstv_leave,
};

// --- The saved ones, the newest first ---

static uint16_t list_count(void) { return sstv_store_count(); }
static void list_enter(void) { sure = 0; }
static void list_item(uint16_t i, ui_item_t *it)
{
	sstv_pic_t p;
	sbuf_t b;
	if (!sstv_store_get((uint8_t)i, &p))
		return;
	sb_init(&b, it->label, sizeof it->label);
	put_when(&b, &p);
	sb_init(&b, it->value, sizeof it->value);
	if (p.rows < sstv_mode_rows(p.mode)) {
		sb_u32(&b, percent(&p), 1);
		sb_chr(&b, '%');
	} else {
		sb_str(&b, sstv_mode_name(p.mode));
	}
}

static void list_select(uint16_t i, bool hold)
{
	(void)hold;
	sure = 0;
	if (sstv_store_get((uint8_t)i, &shown)) {
		live = false;
		ui_push(SCR_SSTV_PICTURE, 0);
	}
}

// # twice. True: it is gone
static bool delete(uint32_t number)
{
	if (sure != number) {
		sure = number;
		ui_toast(TR(SSTV_TOAST_SURE, "# again: delete it"));
		return false;
	}
	sure = 0;
	bool gone = sstv_store_delete(number);
	ui_toast(gone ? TR(SSTV_TOAST_DELETED, "Picture deleted") : TR(SSTV_TOAST_BUSY, "Busy: try again"));
	ui_dirty();
	return gone;
}

static void list_context(uint16_t i)
{
	sstv_pic_t p;
	if (sstv_store_get((uint8_t)i, &p))
		(void)delete(p.number);
}

static bool list_key(const input_event_t *ev)
{
	if (ev->gesture == GESTURE_PRESS && ev->action != ACT_CONTEXT)
		sure = 0;
	return false;
}

const ui_scr_def_t ui_sstv_list_screen = {
	.name = "sstv-list", .flags = SF_LIST, .prefix = TRN(SSTV_TITLE_LIST, "Pictures"), .hint = TRN(SSTV_HINT_LIST, "OK open  # delete"),
	.empty = TRN(SSTV_EMPTY, "No pictures yet"), .count = list_count, .item = list_item, .select = list_select, .context = list_context,
	.key = list_key, .enter = list_enter,
};

// --- One of them ---

// Its place in the list; one received or deleted meanwhile moves it. SSTV_KEPT: it is gone
static uint8_t place_of(uint32_t number)
{
	sstv_pic_t p;
	uint8_t n = sstv_store_count();
	for (uint8_t i = 0; i < n; i++)
		if (sstv_store_get(i, &p) && p.number == number)
			return i;
	return SSTV_KEPT;
}

static bool show(uint8_t i)
{
	if (!sstv_store_get(i, &shown))
		return false;
	gfx_picture_rows(0, shown_h);
	ui_dirty();
	return true;
}

static void picture_draw(void)
{
	static char title[24];
	sbuf_t b;
	sb_init(&b, title, sizeof title);
	put_when(&b, &shown);
	draw_picture(title, sstv_store_count() > 1u ? TR(SSTV_HINT_PICTURE, "Up/Dn next  # delete") : TR(SSTV_HINT_ONLY, "# delete  Back"));
}

static bool picture_key(const input_event_t *ev)
{
	int dir = ev->action == ACT_NAV_UP ? -1 : ev->action == ACT_NAV_DOWN ? 1 : ev->action == ACT_ENC_STEP ? (ev->value > 0 ? 1 : -1) : 0;
	bool step = ev->gesture == GESTURE_PRESS || ev->gesture == GESTURE_REPEAT || ev->action == ACT_ENC_STEP;
	uint8_t n = sstv_store_count(), at = place_of(shown.number);
	if (ev->gesture == GESTURE_PRESS && ev->action != ACT_CONTEXT)
		sure = 0;
	if (dir != 0 && step) {
		if (n != 0 && at < n)
			at = (uint8_t)((at + n + dir) % n);
		else
			at = 0;		// it made room for new ones: from the newest
		if (!show(at))
			ui_pop();
		return true;
	}
	if (ev->action == ACT_CONTEXT && ev->gesture == GESTURE_PRESS) {
		// The next older one takes its place, after the oldest the one before
		if (delete(shown.number) && !show(at) && !(at > 0 && show((uint8_t)(at - 1u))))
			ui_pop();
		return true;
	}
	return false;
}

static uint16_t picture_count(void) { return 1; }

const ui_scr_def_t ui_sstv_picture_screen = {
	.name = "sstv-picture", .count = picture_count, .draw = picture_draw, .key = picture_key,
};

// --- At every tick: the lines that came in ---

void ui_sstv_poll(void)
{
	if (!on_top(SCR_SSTV))
		return;
	sstv_pic_t p;
	bool now = sstv_store_live(&p);
	if (!now) {
		if (live) {		// it ended: kept, or too little of it came
			sstv_pic_t last;
			if (sstv_store_get(0, &last) && last.number == shown.number)
				ui_toast(TR(SSTV_TOAST_SAVED, "Picture saved"));
			live = false;
			ui_dirty();
		}
		return;
	}
	if (!live || p.number != shown.number) {
		live = true;
		shown = p;
		rows_new(0);
	} else if (p.rows != shown.rows) {
		uint16_t from = shown.rows;
		shown = p;
		rows_new(from);
	} else {
		return;
	}
	ui_dirty();
}
#endif
