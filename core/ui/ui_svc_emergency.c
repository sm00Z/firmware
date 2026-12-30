// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The ui_svc.h emergency calls on core/dmr/dmr_emergency.h (dmr-ext, docs/spec/dmr-emergency.md): the emergency key
// starts or cancels the emergency, and each new alert heard (an alarm, or a call with the emergency service option)
// becomes UI_EV_EMERGENCY. Built only with CONFIG_DMR_EMERGENCY; otherwise the weak stubs say "not set up".
#include "config.h"

#if CONFIG_DMR_EMERGENCY
#include <string.h>
#include "ui_svc.h"
#include "dmr/dmr_emergency.h"
#include "codeplug/codeplug.h"
#include "ui_app.h"
#include "radio/alert_sound.h"
#include "ui_nav.h"
#include "hal_time.h"

uint32_t ui_svc_feat_ext(void)
{
	return UI_FEAT_EMERGENCY;
}

// on: start (true also when one is running already); off: cancel. The outcome (alarm sent, hot mic, a channel we
// can't transmit on) follows in dmr_emergency_state()
bool ui_svc_emergency(bool on)
{
	if (!on) {
		dmr_emergency_cancel();
		return true;
	}
	if (dmr_emergency_start()) {
		return true;
	}
	dmr_emergency_state_t st = dmr_emergency_state();
	return st == DMR_EMERGENCY_ALARM || st == DMR_EMERGENCY_HOT_MIC || st == DMR_EMERGENCY_ACTIVE;
}

bool ui_svc_emergency_active(void)
{
	dmr_emergency_state_t st = dmr_emergency_state();
	return st == DMR_EMERGENCY_ALARM || st == DMR_EMERGENCY_HOT_MIC || st == DMR_EMERGENCY_ACTIVE;
}

void ui_svc_emergency_dismiss(void)
{
	dmr_emergency_dismiss();
}

#if CONFIG_ALERTS
#define OTHER_AGAIN_S	120u	// the same talk group's emergency within it is the same one: the site repeats its announcement

// sm00Z: into the alerts (docs/spec/alerts.md). False: busy, try again
static bool keep(uint32_t dst, uint32_t src, bool group, uint8_t flags)
{
	alert_t a = { .kind = ALERT_EMERGENCY, .flags = (uint8_t)(flags | (group ? ALERT_F_GROUP : 0)), .dst = dst, .src = src,
		      .channel = ui_view()->channel_number };
	return ui_svc_alert_add(&a);
}

#if CONFIG_P25_TRUNK
// The emergencies of a P25 trunked channel: the one followed once its caller is known (a moment later), and the ones only
// announced when the owner wants them
static void keep_p25(const p25_follow_view_t *f)
{
	static uint16_t kept, other;
	static uint32_t since;
	static struct { uint16_t tg, s; } heard[4];		// s: seconds, as far as they fit
	uint32_t now = hal_millis();
	uint16_t sec = (uint16_t)(now / 1000u);
	if (f->emerg_serial == kept || f->emerg_serial == 0) {
		kept = f->emerg_serial;
		since = now;
	} else if ((f->emerg_src != 0 || now - since >= 3000u) && keep(f->emerg_tg, f->emerg_src, true, ALERT_F_P25)) {
		kept = f->emerg_serial;
	}
	if (f->other_serial == other)
		return;
	uint8_t old = 0;
	for (uint8_t i = 0; i < 4u; i++) {
		if (heard[i].tg == f->other_tg && (uint16_t)(sec - heard[i].s) < OTHER_AGAIN_S) {
			heard[i].s = sec;
			other = f->other_serial;
			return;
		}
		if ((uint16_t)(sec - heard[i].s) > (uint16_t)(sec - heard[old].s))
			old = i;
	}
	if (f->other_serial == 0 || !ui_svc_setting_get(UI_SET_ALERT_ALL_EMERG) ||
	    keep(f->other_tg, f->other_src, true, ALERT_F_P25 | ALERT_F_UNHEARD)) {
		other = f->other_serial;
		heard[old].tg = f->other_tg;
		heard[old].s = sec;
	}
}
#endif
#endif

void ui_svc_emergency_poll(void)
{
#if CONFIG_P25_TRUNK
	// Scanner fork: an emergency call followed on a P25 trunked channel: the caller, under its talk group's name
	static uint16_t p25_seen;
	const p25_follow_view_t *fv = ui_svc_p25_trunk_view();
#if CONFIG_ALERTS
	if (fv != NULL)
		keep_p25(fv);
#endif
	if (fv != NULL && fv->emerg_serial != p25_seen) {
		bool fresh = fv->emerg_serial != 0;	// 0: a new channel's follower, nothing heard yet
		p25_seen = fv->emerg_serial;
		if (fresh) {
			ui_event_t pev;
			memset(&pev, 0, sizeof pev);
			pev.kind = UI_EV_EMERGENCY;
			pev.id = fv->emerg_src;
			contact_t pc;
			if (codeplug_contact_find(fv->emerg_tg, true, &pc))
				strncpy(pev.name, pc.name, sizeof pev.name - 1);
			ui_notify(&pev);
#if CONFIG_ALERTS
			if (ui_svc_setting_get(UI_SET_EMERGENCY_TONE))
				radio_req_beep(ALERT_REQ_KIND(ALERT_SND_EMERGENCY));	// (DMR's: dmr_emergency_take_tone)
#endif
			return;
		}
	} else if (fv != NULL && fv->emerg_serial != 0 && fv->emerg_serial == p25_seen) {
		ui_emergency_caller(fv->emerg_src);	// sm00Z: the ID may come after the alert
	}
#endif
	static uint32_t seen;
	dmr_emergency_alert_t a;
	bool active = dmr_emergency_alert(&a);
	if (a.serial == seen) {
		return;
	}
#if CONFIG_ALERTS
	if (active && !keep(a.dst, a.src, a.group, 0))
		return;		// at the next tick
#endif
	seen = a.serial;
	if (!active) {
		return;
	}
	ui_event_t ev;
	memset(&ev, 0, sizeof ev);
	ev.kind = UI_EV_EMERGENCY;
	ev.id = a.src;
	ev.ok = a.kind == DMR_EMERGENCY_ALERT_ALARM;	// an alarm (else a voice call)
	contact_t c;
	if (codeplug_contact_find(a.src, false, &c)) {
		strncpy(ev.name, c.name, sizeof ev.name - 1);
	}
	ui_notify(&ev);
}

#endif
