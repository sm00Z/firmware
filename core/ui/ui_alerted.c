// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The screen an alert takes (docs/spec/alerts.md 5): a department's page, an emergency, a weather alert, a message for one
// of the owner's pagers. Each kind has one, over whatever is open, for the time the owner chose or until it is dismissed,
// in its color. An emergency's has a drawing and keys of its own (ui_app.c); the rest is the same for all of them
#include "config.h"
#include "ui_app.h"
#include "ui_nav.h"
#if UI_ALERT_SCREENS
#include <string.h>
#include "fmt.h"
#include "font.h"
#include "i18n.h"
#include "ui_screens.h"
#include "ui_weather.h"
#include "codeplug/codeplug.h"
#include "radio/alert_sound.h"
#if CONFIG_WEATHER
#include "weather/weather.h"
#endif
#if CONFIG_PAGERS
#include "pager/pocsag.h"
#endif
#if CONFIG_SATELLITES
#include "satellite/satellites.h"
#endif

#define ENTRIES		6u	// departments paged one after the other: one large, the others under it
#define POLL_MS		1000u
#define LATE_MS		60000u

static struct {
	uint32_t at;
	uint8_t kind;		// ALERT_SND_*
	char name[11];		// a department's, a weather alert's event, a pager's number among the owner's
} entry[ENTRIES];		// the last one first
static uint8_t entries;
static uint16_t page_channel;	// where the last page was heard, 0 the VFO
static uint32_t wx_place;	// what the last weather alert is for
static uint32_t told_ms;	// the last sound: the reminder's

static uint8_t kind_scr(uint8_t kind) { return kind == ALERT_SND_EMERGENCY ? SCR_EMERGENCY : SCR_ALERTED; }
static uint16_t kind_arg(uint8_t kind) { return kind == ALERT_SND_EMERGENCY ? 0 : kind; }

static int first_of(uint8_t kind, uint8_t from)
{
	for (uint8_t i = from; i < entries; i++) {
		if (entry[i].kind == kind)
			return i;
	}
	return -1;
}

static void drop(uint8_t kind)
{
	uint8_t n = 0;
	for (uint8_t i = 0; i < entries; i++) {
		if (entry[i].kind != kind)
			entry[n++] = entry[i];
	}
	entries = n;
}

void ui_alerted(uint8_t kind, const char *name, uint32_t where)
{
	ui_vibrate(kind == ALERT_SND_EMERGENCY ? UI_VIBE_EMERGENCY : UI_VIBE_CALL);
	if (ui_svc_setting_get(UI_SET_SHOW_PAGE + kind) == UI_SHOW_OFF)
		return;
	if (!ui_raise(kind_scr(kind), kind_arg(kind)))
		drop(kind);	// what is left of one closed with a key that goes Home
	if (kind == ALERT_SND_PAGE)
		page_channel = (uint16_t)where;
	else if (kind == ALERT_SND_WEATHER)
		wx_place = where;
	uint8_t at = 0;		// the same one again moves up
	while (at < entries && (entry[at].kind != kind || strncmp(entry[at].name, name, sizeof entry[0].name - 1u) != 0))
		at++;
	if (at == entries && entries < ENTRIES)
		entries++;
	if (at == ENTRIES) {	// the oldest goes, an emergency last
		at--;
		while (at > 0 && entry[at].kind == ALERT_SND_EMERGENCY)
			at--;
		if (entry[at].kind == ALERT_SND_EMERGENCY)
			at = ENTRIES - 1u;
	}
	memmove(&entry[1], &entry[0], at * sizeof entry[0]);
	memset(&entry[0], 0, sizeof entry[0]);
	entry[0].at = told_ms = ui_st.now_ms;
	entry[0].kind = kind;
	strncpy(entry[0].name, name, sizeof entry[0].name - 1u);
}

bool ui_alerted_over(uint8_t scr, uint16_t arg)
{
	return (scr == SCR_ALERTED && first_of((uint8_t)arg, 0) < 0) || (scr == SCR_EMERGENCY && first_of(ALERT_SND_EMERGENCY, 0) < 0);
}

void ui_alerted_poll(const radio_view_t *v)
{
	static const uint16_t show_s[] = { [UI_SHOW_KEEP] = 0, [UI_SHOW_OFF] = 0, 15, 30, 60, 120, 300, 600 };
	static const uint16_t remind_s[] = { 0, 30, 60, 300 };
	static uint32_t last;
#if CONFIG_PAGERS
	static uint8_t called;
	if (v->pager_called != called) {
		called = v->pager_called;
		char who[2] = { (char)(v->pagers ? pocsag_last(radio_pagers(), 0, NULL, 0) : 0), '\0' };
		if (who[0] != '\0')
			ui_alerted(ALERT_SND_PAGER, who, 0);
	}
#endif
	ui_alerted_close();	// one that ended under another, now on top
	uint32_t now = ui_st.now_ms;
	if (entries == 0 || now - last < POLL_MS)
		return;
	last = now;
	for (uint8_t kind = 0; kind < ALERT_SND_KINDS; kind++) {
		int i = first_of(kind, 0);
		if (i < 0)
			continue;
		int32_t show = ui_svc_setting_get(UI_SET_SHOW_PAGE + kind);
		uint32_t s = show > 0 && show < (int32_t)(sizeof show_s / sizeof show_s[0]) ? show_s[show] : 0;
		if (!ui_on_stack(kind_scr(kind), kind_arg(kind)) || (s != 0 && now - entry[i].at >= s * 1000u))
			drop(kind);
	}
	ui_alerted_close();
	int32_t r = entries != 0 ? ui_svc_setting_get(UI_SET_ALERT_REMIND) : 0;
	if (r <= 0 || r >= (int32_t)(sizeof remind_s / sizeof remind_s[0]))
		return;
	// Not over a call that is heard: once it is over, or a minute late (a carrier that stays). A weather channel never stops
	uint32_t wait = remind_s[r] * 1000u + (v->state == RS_RX && entry[0].kind != ALERT_SND_WEATHER ? LATE_MS : 0u);
	if (now - told_ms >= wait) {
		told_ms = now;
		if (entry[0].kind != ALERT_SND_EMERGENCY || ui_svc_setting_get(UI_SET_EMERGENCY_TONE))
			ui_svc_alert_again(entry[0].kind);
		ui_wake();
	}
}

static const char *entry_name(uint8_t i, char *buf, size_t size)
{
	if (entry[i].kind == ALERT_SND_WEATHER) {
#if CONFIG_WEATHER
		return ui_weather_event(entry[i].name);
#endif
	}
#if CONFIG_PAGERS
	if (entry[i].kind == ALERT_SND_PAGER) {
		sbuf_t b;
		sb_init(&b, buf, size);
		ui_pager_who(&b, (uint8_t)entry[i].name[0]);
		return buf;
	}
#endif
#if CONFIG_SATELLITES
	if (entry[i].kind == ALERT_SND_SATELLITE)
		return satellites_name((uint8_t)(entry[i].name[0] - 1));
#endif
	return entry[i].name;
}

static void alerted_draw(void)
{
	static char line[48], who[24];
	uint8_t kind = (uint8_t)ui_frame()->arg;
	int i = first_of(kind, 0);
	if (i < 0)
		return;		// closed at the next look
	color_t bg, fg;
	ui_alert_colors(kind, &bg, &fg);
	const char *title =
#if CONFIG_SATELLITES
		kind == ALERT_SND_SATELLITE ? TR(SAT_TITLE_ALERT, "SATELLITE") :
#endif
			    kind == ALERT_SND_WEATHER ? TR(WEATHER_BANNER_TITLE, "WEATHER ALERT") :
			    kind == ALERT_SND_PAGER ? TR(PAGERS_TITLE_ALERT, "PAGER MESSAGE") : TR(FIRE_BANNER_TITLE, "Fire/EMS PAGE");
	int y = ui_draw_alert(ui_view(), &ui_st, title, entry_name((uint8_t)i, who, sizeof who), bg, fg);
	line[0] = '\0';
#if CONFIG_FIRE_TONES
	if (kind == ALERT_SND_PAGE)
		(void)codeplug_channel_name(page_channel, line);
#endif
#if CONFIG_WEATHER
	if (kind == ALERT_SND_WEATHER && entry[i].name[0] != '\0')	// the alarm tone alone names no place
		weather_place_name(wx_place, line);
#endif
	const char *text = line;
#if CONFIG_PAGERS
	if (kind == ALERT_SND_PAGER)
		text = ui_pager_text((uint8_t)entry[i].name[0]);
#endif
#if CONFIG_SATELLITES
	if (kind == ALERT_SND_SATELLITE) {
		sbuf_t b;
		sb_init(&b, line, sizeof line);
		(void)ui_satellite_alert_text(&b);
	}
#endif
	y = ui_draw_alert_text(ui_layout.small, y, text, fg);
	// How long ago, then the others
	for (bool more = false; i >= 0; i = first_of(kind, (uint8_t)(i + 1)), more = true) {
		sbuf_t b;
		sb_init(&b, line, sizeof line);
		if (more) {
			sb_str(&b, entry_name((uint8_t)i, who, sizeof who));
			sb_str(&b, ", ");
		}
		sb_age_long(&b, ui_st.now_ms - entry[i].at);
		y = ui_draw_alert_text(ui_layout.small, y, line, fg) + (more ? 0 : 4);
	}
	const char *hint = TR(ALERTS_HINT_CLOSE, "OK close");
#if CONFIG_ALERTS
	if (kind < ALERT_SND_PAGER)
		hint = TR(ALERTS_HINT_CLOSE_LIST, "OK close  # Alerts");
#endif
#if CONFIG_SATELLITES
	if (kind == ALERT_SND_SATELLITE)
		hint = TR(SAT_HINT_ALERT, "OK close  # open");
#endif
	ui_draw_hint(ui_st.toast != NULL ? ui_st.toast : hint, ui_st.toast != NULL);
	ui_draw_banner(&ui_st);
}

static bool alerted_key(const input_event_t *ev)
{
	uint8_t kind = (uint8_t)ui_frame()->arg;
	bool list = (kind == ALERT_SND_SATELLITE || (CONFIG_ALERTS && kind < ALERT_SND_PAGER)) && ev->action == ACT_CONTEXT;
	if (ev->gesture != GESTURE_PRESS || (ev->action != ACT_SELECT && ev->action != ACT_BACK && !list))
		return false;
	drop(kind);
	ui_alerted_close();
#if CONFIG_SATELLITES
	if (list && kind == ALERT_SND_SATELLITE) {
		ui_satellite_alert_open();
		return true;
	}
#endif
#if CONFIG_ALERTS
	if (list)
		ui_push(SCR_ALERTS, 0);
#endif
	return true;
}

const ui_scr_def_t ui_alerted_screen = { .name = "alerted", .flags = SF_FIELD, .key = alerted_key, .draw = alerted_draw };
#endif
