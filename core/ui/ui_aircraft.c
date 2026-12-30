// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Aircraft (docs/spec/acars.md): the text messages between aircraft and the ground (ACARS) heard while the page is
// open, the latest first, and one of them whole
#include "config.h"
#if CONFIG_ACARS
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "fmt.h"
#include "i18n.h"
#include "acars/acars_list.h"
#include "storage/heardlog.h"

#define ROW_TEXT	17u	// characters of a message in its row

static uint16_t open_id;
static uint16_t first, first_max;	// the whole text's lines
static bool clear_sure;

static bool listening(void) { return ui_view()->heard == RADIO_LIST_ON && ui_view()->heard_kind == HEARD_AIRCRAFT; }
static const acars_list_t *messages(void) { return radio_heard(); }
static void aircraft_on(void)
{
	clear_sure = false;
	radio_req_heard(HEARD_AIRCRAFT, RADIO_HEARD_LISTEN);
}
static void aircraft_leave(void) { radio_req_heard(HEARD_AIRCRAFT, RADIO_HEARD_END); }
static uint16_t aircraft_count(void) { return listening() ? acars_list_count(messages()) : 0; }

// What a label without a text says; NULL: not one of these
static const char *label_name(const acars_head_t *h)
{
	static const struct { char label[2]; tr_id_t name; } names[] = {
		{ { 'Q', '0' }, TRN(ACARS_LABEL_TEST, "Link test") },
		{ { 'S', 'Q' }, TRN(ACARS_LABEL_GROUND, "Ground station") },
		{ { 'S', 'A' }, TRN(ACARS_LABEL_MEDIA, "Link status") },
		{ { 'H', '1' }, TRN(ACARS_LABEL_SYSTEMS, "Aircraft systems") },
	};
	for (uint8_t i = 0; i < sizeof names / sizeof names[0]; i++)
		if (memcmp(names[i].label, h->label, 2) == 0)
			return tr(names[i].name);
	return NULL;
}

static void put_label(sbuf_t *b, const acars_head_t *h)
{
	for (uint8_t i = 0; i < 2; i++)
		sb_chr(b, h->label[i] > ' ' && h->label[i] < 127 ? h->label[i] : '-');
}

// Its flight, else the aircraft's registration, else it is from the ground to all
static const char *who(const acars_head_t *h)
{
	return h->flight[0] != '\0' ? h->flight : h->aircraft[0] != '\0' ? h->aircraft : TR(ACARS_VALUE_GROUND, "Ground");
}

static void put_age(sbuf_t *b, const acars_head_t *h)
{
	if (h->old)
		sb_str(b, TR(SHIPS_VALUE_EARLIER, "earlier"));
	else
		sb_age_long(b, ui_st.now_ms - h->ms);
}

static void aircraft_item(uint16_t i, ui_item_t *it)
{
	acars_head_t h;
	char text[ROW_TEXT + 1u];
	sbuf_t b;
	if (!listening() || !acars_list_at(messages(), (uint8_t)i, &h, text, sizeof text))
		return;
	sb_init(&b, it->label, sizeof it->label);
	sb_str(&b, who(&h));
	sb_str(&b, ": ");
	if (h.len == 0) {
		const char *name = label_name(&h);
		if (name != NULL)
			sb_str(&b, name);
		else
			put_label(&b, &h);
	} else {	// what fits: a row too long would lose its middle instead
		uint8_t n = (uint8_t)strlen(who(&h)), left = (uint8_t)(n + 4u < ROW_TEXT ? ROW_TEXT - n - 2u : 2u);
		bool cut = h.len > left;
		if (cut)
			text[left] = '\0';
		sb_str(&b, text);
		if (cut)
			sb_str(&b, "...");
	}
	if (h.old)
		it->flags |= UI_ITEM_DIM;
}

static const char *aircraft_body(void)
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
	if (listening() && aircraft_count() == 0) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(PAGERS_EMPTY, "No messages yet"));
	}
	return message_buffer;
}

static void aircraft_select(uint16_t i, bool hold)
{
	acars_head_t h;
	(void)hold;
	clear_sure = false;
	if (listening() && acars_list_at(messages(), (uint8_t)i, &h, NULL, 0)) {
		open_id = h.id;
		first = 0;
		ui_push(SCR_AIRCRAFT_TEXT, 0);
	}
}

static void aircraft_context(uint16_t i)
{
	(void)i;
	if (!listening())
		return;
	if (clear_sure) {
		clear_sure = false;
		radio_req_heard(HEARD_AIRCRAFT, RADIO_HEARD_CLEAR);
		ui_toast(TR(SHIPS_TOAST_CLEARED, "List cleared"));
	} else {
		clear_sure = true;
		ui_toast(TR(SHIPS_TOAST_SURE, "# again: clear the list"));
	}
	ui_dirty();
}

static bool aircraft_key(const input_event_t *ev)
{
	if (ev->gesture != GESTURE_PRESS)
		return false;
	if (ev->action != ACT_CONTEXT)
		clear_sure = false;
	if (ev->action == ACT_DIGIT_1 && listening()) {
		radio_req_heard(HEARD_AIRCRAFT, RADIO_HEARD_NEXT);
		return true;
	}
	if (ev->action == ACT_SELECT && (ui_view()->heard == RADIO_LIST_OFF || ui_view()->heard == RADIO_LIST_REFUSED)) {
		aircraft_on();
		return true;
	}
	return false;
}

// One of them whole: read each time, others come in meanwhile
static void text_draw(void)
{
	acars_head_t h;
	sbuf_t b;
	sb_init(&b, message_buffer, sizeof message_buffer);
	if (!listening() || !acars_list_find(messages(), open_id, &h, NULL, 0)) {
		sb_str(&b, TR(SHIPS_EMPTY_ONE, "No longer in the list"));
	} else {
		const char *name = label_name(&h);
		if (h.aircraft[0] != '\0') {
			sb_str(&b, h.aircraft);
			sb_str(&b, ", ");
		}
		if (h.flight[0] != '\0') {
			sb_str(&b, TR(ACARS_TEXT_FLIGHT, "flight"));
			sb_chr(&b, ' ');
			sb_str(&b, h.flight);
			sb_str(&b, ", ");
		}
		put_age(&b, &h);
		if (h.times > 1) {
			sb_str(&b, ", x");
			sb_u32(&b, h.times, 1);
		}
		sb_chr(&b, '\n');
		sb_freq(&b, acars_hz[h.channel < ACARS_CHANNELS ? h.channel : 0]);
		sb_str(&b, " MHz, ");
		put_label(&b, &h);
		if (name != NULL) {
			sb_str(&b, ": ");
			sb_str(&b, name);
		}
		sb_chr(&b, '\n');
		size_t n = strlen(message_buffer);	// its text straight after
		(void)acars_list_find(messages(), open_id, &h, message_buffer + n, sizeof message_buffer - n);
	}
	first_max = (uint16_t)ui_draw_text_page(ui_view(), &ui_st, TR(ACARS_TITLE_TEXT, "Message"), message_buffer, &first, false);
}

static bool text_key(const input_event_t *ev) { return ui_text_page_key(ev, &first, first_max); }
static uint16_t text_count(void) { return 1; }

const ui_scr_def_t ui_aircraft_screen = {
	.name = "aircraft", .flags = SF_LIST | SF_FIELD, .prefix = TRN(ACARS_TITLE_LIST, "Aircraft"),
	.hint = TRN(ACARS_HINT_LIST, "OK  1 channel  # clear"),
	.count = aircraft_count, .item = aircraft_item, .body = aircraft_body, .select = aircraft_select,
	.context = aircraft_context, .key = aircraft_key, .enter = aircraft_on, .leave = aircraft_leave,
};
const ui_scr_def_t ui_aircraft_text_screen = {
	.name = "aircraft-text", .count = text_count, .draw = text_draw, .key = text_key,
};
#endif
