// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Tools > Learned tones (docs/spec/paging.md 4): the pager tones the radio heard and nobody had entered. The first row
// turns learning on and off; one with a name is an alert on its channel
#include "config.h"
#if CONFIG_TONE_LEARN
#include <string.h>
#include "ui_app.h"
#include "ui_nav.h"
#include "ui_svc.h"
#include "fmt.h"
#include "i18n.h"
#include "codeplug/codeplug.h"
#include "codeplug/learned_tones.h"
#include "radio/radio.h"

static learned_tone_t one;	// the one that is open: a copy, the list can move meanwhile
static char name[FIRETONE_NAME_LEN + 1];	// as it is typed
static bool sure;		// Forget was pressed once
enum { L_NAME, L_FORGET, L_COUNT };

static void sb_dhz(sbuf_t *b, uint16_t dhz)
{
	sb_u32(b, dhz / 10u, 1);
	sb_chr(b, '.');
	sb_u32(b, dhz % 10u, 1);
}

static bool digits_of(const learned_tone_t *t, char out[FIRETONE_DTMF_MAX + 1])
{
	const firetone_entry_t e = { .a_dhz = t->a_dhz, .b_dhz = t->b_dhz, .a_ds = t->a_ds, .b_ds = t->b_ds };
	firetone_dtmf_code(&e, out);
	return out[0] != '\0';
}

static void sb_tones(sbuf_t *b, const learned_tone_t *t)
{
	char d[FIRETONE_DTMF_MAX + 1];
	if (digits_of(t, d)) {
		sb_str(b, TR(LEARNED_WORD_KEYS, "Keys "));
		sb_str(b, d);
		return;
	}
	sb_dhz(b, t->a_dhz);
	if (t->b_dhz != 0) {
		sb_str(b, " / ");
		sb_dhz(b, t->b_dhz);
	} else {
		sb_str(b, " Hz");
	}
}

static uint16_t tones_count(void) { return (uint16_t)(1u + learned_tones_count()); }

static void tones_item(uint16_t i, ui_item_t *it)
{
	learned_tone_t t;
	if (i == 0) {
		str_copy(it->label, sizeof it->label, TR(LEARNED_LABEL_LEARN, "Learn"));
		str_copy(it->value, sizeof it->value, ui_svc_setting_get(UI_SET_TONE_LEARN) ? TR(VALUE_ON, "On") : TR(VALUE_OFF, "Off"));
		return;
	}
	if (!learned_tone((uint8_t)(i - 1u), &t))
		return;
	if (t.name[0] != '\0') {
		str_copy(it->label, sizeof it->label, t.name);
	} else {
		sbuf_t b;
		sb_init(&b, it->label, sizeof it->label);
		sb_tones(&b, &t);
	}
}

static const char *tones_body(void)
{
	return learned_tones_count() != 0 ? NULL :
		ui_svc_setting_get(UI_SET_TONE_LEARN) ? TR(LEARNED_BODY_NONE, "No pages heard yet") :
		TR(LEARNED_BODY_OFF, "On: keeps the pager tones heard on FM and P25 channels");
}

static void tones_select(uint16_t i, bool hold)
{
	(void)hold;
	if (i == 0) {
		(void)ui_svc_setting_set(UI_SET_TONE_LEARN, !ui_svc_setting_get(UI_SET_TONE_LEARN));
		ui_dirty();
	} else if (learned_tone((uint8_t)(i - 1u), &one)) {
		sure = false;
		ui_push(SCR_LEARNED_TONE, 0);
	}
}

static uint16_t tone_count(void) { return L_COUNT; }

static void tone_item(uint16_t i, ui_item_t *it)
{
	if (i == L_NAME) {
		str_copy(it->label, sizeof it->label, TR(WORD_NAME, "Name"));
		str_copy(it->value, sizeof it->value, one.name[0] != '\0' ? one.name : "-");
	} else {
		str_copy(it->label, sizeof it->label, sure ? TR(LEARNED_LABEL_SURE, "OK again: forget it") : TR(LEARNED_LABEL_FORGET, "Forget"));
	}
}

static void sb_seconds(sbuf_t *b, uint8_t ds)
{
	sb_u32(b, ds / 10u, 1);
	sb_chr(b, '.');
	sb_u32(b, ds % 10u, 1);
}

static const char *tone_body(void)
{
	sbuf_t b;
	char d[FIRETONE_DTMF_MAX + 1], ch[CODEPLUG_NAME_LEN + 1];
	const char *text = ui_page_text(&b);
	sb_tones(&b, &one);
	if (!digits_of(&one, d)) {
		sb_str(&b, one.b_dhz != 0 ? " Hz\n" : "\n");
		sb_seconds(&b, one.a_ds);
		if (one.b_dhz != 0) {
			sb_str(&b, " / ");
			sb_seconds(&b, one.b_ds);
		}
		sb_str(&b, " s");
		if ((one.flags & LEARNED_F_VOICE) != 0) {
			sb_str(&b, ", ");
			sb_str(&b, TR(LEARNED_BODY_ABOUT, "about: digital voice"));
		}
	}
	sb_chr(&b, '\n');
	if (one.channel == 0)
		sb_str(&b, "VFO");
	else if (codeplug_channel_name(one.channel, ch))
		sb_str(&b, ch);
	if (one.group != 0) {
		sb_str(&b, ", TG ");
		sb_u32(&b, one.group, 1);
	}
	sb_str(&b, ", x");
	sb_u32(&b, one.count, 1);
	if (one.name[0] == '\0' && one.channel != 0) {
		sb_chr(&b, '\n');
		sb_str(&b, TR(LEARNED_BODY_NAME_IT, "A name makes it an alert here"));
	}
	return text;
}

static void name_kept(void)
{
	if (!ui_svc_learned_name(&one, name)) {
		ui_toast(TR(CALLS_TOAST_BUSY, "Busy: try again"));
		return;
	}
	memcpy(one.name, name, sizeof one.name);
	if (one.channel == 0 && name[0] != '\0')
		ui_toast(TR(LEARNED_TOAST_VFO, "Heard on the VFO: no alert"));
}

static void tone_select(uint16_t i, bool hold)
{
	(void)hold;
	if (i == L_NAME) {
		sure = false;
		memcpy(name, one.name, sizeof name);
		ui_menu_text_open(name, FIRETONE_NAME_LEN, name_kept);
	} else if (!sure) {
		sure = true;
		ui_dirty();
	} else if (ui_svc_learned_name(&one, NULL)) {
		ui_pop();
	} else {
		ui_toast(TR(CALLS_TOAST_BUSY, "Busy: try again"));
	}
}

// Every tick: a page the radio heard goes to the store, and a new one is told
void ui_learned_poll(void)
{
	static uint8_t seen;
	uint8_t what, n = ui_svc_learned_poll(&what);
	if (n == seen)
		return;
	seen = n;
	if (what == LEARN_NEW)
		ui_toast(TR(LEARNED_TOAST_NEW, "New pager tones: Tools"));
	else if (what == LEARN_FULL)
		ui_toast(TR(LEARNED_TOAST_FULL, "Learned tones are full"));
	if (ui_frame()->scr == SCR_LEARNED_TONES)
		ui_dirty();
}

const ui_scr_def_t ui_learned_tones_screen = {
	.name = "learnedtones", .flags = SF_LIST, .prefix = TRN(LEARNED_TITLE, "Learned tones"),
	.hint = TRN(LEARNED_HINT, "OK open  Back"),
	.count = tones_count, .item = tones_item, .body = tones_body, .select = tones_select,
};
const ui_scr_def_t ui_learned_tone_screen = {
	.name = "learnedtone", .flags = SF_LIST, .prefix = TRN(LEARNED_TITLE_ONE, "Pager tones"),
	.hint = TRN(LEARNED_HINT, "OK open  Back"),
	.count = tone_count, .item = tone_item, .body = tone_body, .select = tone_select,
};
#endif
