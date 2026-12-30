// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Pagers (docs/spec/pagers.md): listens for pager messages on the FM channel in use while the page is open, the
// latest first. They are kept only while it is
#include "config.h"
#if CONFIG_PAGERS
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "fmt.h"
#include "font.h"
#include "i18n.h"
#include "pager/pocsag.h"
#include "codeplug/codeplug_kv.h"

static pocsag_page_t page;	// the one read last
static uint16_t page_i;		// its row; PAGE_NONE: none
static uint32_t page_changes;
#define PAGE_NONE	0xFFFFu
#define ROW_TEXT	17u	// characters of a page in its row
static uint16_t first, first_max;	// the whole text's lines

static bool page_load(uint16_t i)
{
	const pocsag_t *p = radio_pagers();
	if (!ui_view()->pagers) {
		return false;
	}
	if (page_i != i || page_changes != p->changes) {
		page_i = PAGE_NONE;
		page_changes = p->changes;
		if (!pocsag_page(p, i, &page)) {
			return false;
		}
		page_i = i;
	}
	return true;
}

static void pagers_enter(void)
{
	page_i = PAGE_NONE;
	radio_req_pagers(RADIO_PAGERS_ON);
}
static void pagers_leave(void) { radio_req_pagers(RADIO_PAGERS_OFF); }

// The owner's name for the pager of the page read last, "" without one
static void pager_name(char out[PAGERS_NAME_LEN + 1u])
{
	memset(out, 0, PAGERS_NAME_LEN + 1u);
	if (page.own != 0) {
		(void)codeplug_kv_get_at(CODEPLUG_KEY_PAGERS, (uint16_t)(1u + (page.own - 1u) * PAGERS_OWN_BYTES + 4u), out, PAGERS_NAME_LEN);
	}
}

void ui_pager_who(sbuf_t *b, uint8_t own)
{
	uint8_t rec[PAGERS_OWN_BYTES];
	if (own == 0 || codeplug_kv_get_at(CODEPLUG_KEY_PAGERS, (uint16_t)(1u + (own - 1u) * PAGERS_OWN_BYTES), rec, sizeof rec) < (int)sizeof rec)
		return;
	if (rec[4] == 0)
		sb_u32(b, (uint32_t)rec[0] | (uint32_t)rec[1] << 8 | (uint32_t)rec[2] << 16, 1);
	for (uint8_t i = 4; i < sizeof rec && rec[i] != 0; i++)
		sb_chr(b, (char)rec[i]);
}

const char *ui_pager_text(uint8_t own)
{
	message_buffer[0] = '\0';
	if (ui_view()->pagers && pocsag_last(radio_pagers(), own, message_buffer, sizeof message_buffer) != 0 && message_buffer[0] == '\0')
		return TR(PAGERS_VALUE_TONE, "Tone only");
	return message_buffer;
}

static uint16_t pagers_count(void) { return ui_view()->pagers ? pocsag_count(radio_pagers()) : 0; }

static void pagers_item(uint16_t i, ui_item_t *it)
{
	sbuf_t b;
	if (!page_load(i)) {
		return;
	}
	sb_init(&b, it->label, sizeof it->label);
	char who[PAGERS_NAME_LEN + 1u];
	pager_name(who);
	if (who[0] != '\0') {	// one of the owner's: whose, before what fits of the text
		uint8_t n = (uint8_t)strlen(who), left = (uint8_t)(n + 2u < ROW_TEXT ? ROW_TEXT - n - 2u : 1u);
		sb_str(&b, who);
		sb_str(&b, ": ");
		if (page.len == 0) {
			sb_str(&b, TR(PAGERS_VALUE_TONE, "Tone only"));
		} else {
			bool cut = page.len > left;
			page.text[cut ? left : page.len] = '\0';
			sb_str(&b, page.text);
			if (cut) {
				sb_str(&b, "...");
				page_i = PAGE_NONE;
			}
		}
	} else if (page.len > ROW_TEXT) {	// its beginning: a row too long would lose its middle instead
		page.text[ROW_TEXT - 1u] = '\0';
		sb_str(&b, page.text);
		sb_str(&b, "...");
		page_i = PAGE_NONE;	// read again when it is opened
	} else {
		sb_str(&b, page.len != 0 ? page.text : TR(PAGERS_VALUE_TONE, "Tone only"));
	}
}

static const char *pagers_body(void)
{
	sbuf_t b;
	if (ui_view()->pagers_refused) {
		return TR(PAGERS_BODY_REFUSED, "Go to a quiet FM channel first");
	}
	if (!ui_view()->pagers) {
		return TR(PAGERS_BODY_STOPPED, "Stopped. OK listens again");
	}
	sb_init(&b, message_buffer, sizeof message_buffer);
	sb_freq(&b, ui_view()->ch.rx_hz);
	sb_str(&b, " MHz, ");
	sb_str(&b, TR(PAGERS_BODY_EXPERIMENTAL, "experimental"));
	if (radio_pagers()->own_n != 0) {
		sb_chr(&b, '\n');
		sb_str(&b, radio_pagers()->only ? TR(PAGERS_BODY_OWN, "My pagers. 1: all") : TR(PAGERS_BODY_ALL, "All pagers. 1: mine"));
	}
	if (pagers_count() == 0) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(PAGERS_EMPTY, "No messages yet"));
	}
	return message_buffer;
}

static void pagers_select(uint16_t i, bool hold)
{
	(void)hold;
	if (page_load(i)) {
		first = 0;
		ui_push(SCR_PAGE, 0);
	}
}

static bool pagers_key(const input_event_t *ev)
{
	if (ev->gesture == GESTURE_PRESS && ev->action == ACT_DIGIT_1 && ui_view()->pagers && radio_pagers()->own_n != 0) {
		page_i = PAGE_NONE;
		radio_req_pagers(radio_pagers()->only ? RADIO_PAGERS_ALL : RADIO_PAGERS_OWN);
		return true;
	}
	if (ev->gesture != GESTURE_PRESS || ev->action != ACT_SELECT || ui_view()->pagers) {
		return false;
	}
	pagers_enter();
	return true;
}

// The whole text. A page that comes in meanwhile doesn't change what is read: page stays, page_i is only its row then
static void page_draw(void)
{
	sbuf_t b;
	sb_init(&b, message_buffer, sizeof message_buffer);
	char who[PAGERS_NAME_LEN + 1u];
	pager_name(who);
	if (who[0] != '\0') {
		sb_str(&b, who);
		sb_str(&b, ", ");
	}
	sb_u32(&b, page.address, 1);
	sb_chr(&b, ' ');
	sb_chr(&b, (char)('A' + page.function));
	sb_str(&b, ", ");
	sb_age_long(&b, ui_st.now_ms - page.at_ms);
	sb_str(&b, ", ");
	sb_u32(&b, page.bps, 1);
	sb_str(&b, " bit/s");
	if (page.times > 1) {
		sb_str(&b, ", x");
		sb_u32(&b, page.times, 1);
	}
	sb_chr(&b, '\n');
	sb_str(&b, page.len != 0 ? page.text : TR(PAGERS_VALUE_TONE, "Tone only"));
	first_max = (uint16_t)ui_draw_text_page(ui_view(), &ui_st, TR(PAGERS_TITLE_PAGE, "Page"), message_buffer, &first, false);
}

static bool page_key(const input_event_t *ev) { return ui_text_page_key(ev, &first, first_max); }
static uint16_t page_count(void) { return 1; }

const ui_scr_def_t ui_pagers_screen = {
	.name = "pagers", .flags = SF_LIST | SF_FIELD, .prefix = TRN(PAGERS_TITLE_LIST, "Pagers"),
	.hint = TRN(PAGERS_HINT_LIST, "OK read  Back"),
	.count = pagers_count, .item = pagers_item, .body = pagers_body, .select = pagers_select, .key = pagers_key,
	.enter = pagers_enter, .leave = pagers_leave,
};
const ui_scr_def_t ui_page_screen = {
	.name = "page", .count = page_count, .draw = page_draw, .key = page_key,
};
#endif
