// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 sm00Z (changes)
// sm00Z: P25 trunked systems and talk group priorities on the radio itself (Hub > Systems, Hub > Priorities, and
// "Set priority" in a talk group's actions). What the CPS edits, stored the same way (ui_svc.h ui_svc_trunk_*):
//   Systems: the list and New system; a system's name, control channels (typed in MHz, the first is hunted first),
//            hold after a call, its talk group priorities, a channel for it in the zone on view, and Delete.
//   Priorities: the priority timings (Wait for a better call, Check for higher calls, Look for), then each system's
//            talk groups: Priority 1-3 or locked out, and Add talk group (typed).
#include <string.h>
#include "ui_nav.h"
#include "ui_app.h"
#include "fmt.h"
#include "i18n.h"
#include "config.h"

#if CONFIG_P25_TRUNK

extern void ui_trunk_set_priority(uint8_t sys, uint16_t tg);
extern void ui_trunk_codeplug(void);

// --- What the codeplug holds, read again when it changes (ui_trunk_codeplug) ---
#define PAGE	12u		// systems, or control channels, held at once: the rows on the screen and a few more
static uint8_t sys_no[UI_TRUNK_SYS_MAX];	// the systems' numbers
static ui_trunk_sys_t sys_page[PAGE];	// ... and what the ones from sys_at on hold
static uint8_t sys_at = 0xFF;
static uint8_t nsys;
static bool sys_read;
static uint32_t ctl_hz[PAGE];	// from number ctl_at on
static uint8_t nctl, ctl_at, ctl_of = 0xFF;
static ui_trunk_prio_t prios[UI_TRUNK_PRIO_MAX];
static uint16_t nprio;
static uint8_t prio_of = 0xFF;
static uint8_t cur_sys = 0xFF;	// the system a screen below is about
static uint16_t cur_tg;		// the talk group Set priority is about
static uint16_t timing[3];	// the priority timings as stored
static bool timing_read;
static bool sites_read;		// site memory and zone following (sites_get)
static char name_buf[CODEPLUG_NAME_LEN + 1];
static char digits[10];		// typed: a frequency's digits, or a talk group
static uint8_t ndig;

void ui_trunk_codeplug(void)
{
	sys_read = false;
	sys_at = 0xFF;
	timing_read = sites_read = false;
	ctl_of = prio_of = 0xFF;
}

static void systems_read(void)
{
	if (!sys_read) {
		nsys = ui_svc_trunk_systems(sys_no, UI_TRUNK_SYS_MAX);
		sys_read = true;
	}
}

// Row i of the list (under nsys), its page read when it isn't the one held
static const ui_trunk_sys_t *sys_row(uint8_t i)
{
	uint8_t at = (uint8_t)(i - i % PAGE);
	if (sys_at != at) {
		uint8_t n = (uint8_t)(nsys - at < (int)PAGE ? nsys - at : (int)PAGE);
		for (uint8_t k = 0; k < n; k++)
			sys_page[k].num = sys_no[at + k];
		ui_svc_trunk_info(sys_page, n);
		sys_at = at;
	}
	return &sys_page[i - at];
}

static const ui_trunk_sys_t *sys_find(uint8_t num)
{
	systems_read();
	for (uint8_t i = 0; i < nsys; i++)
		if (sys_no[i] == num)
			return sys_row(i);
	return NULL;
}

// The system's control channels: how many, and the page that holds number i
static void ctl_read(uint8_t num, uint16_t i)
{
	uint8_t at = (uint8_t)(i - i % PAGE);
	if (ctl_of != num) {
		const ui_trunk_sys_t *s = sys_find(num);
		nctl = s != NULL ? s->nctl : 0;
		ctl_of = num;
		ctl_at = 0xFF;
	}
	if (i < nctl && ctl_at != at) {
		memset(ctl_hz, 0, sizeof ctl_hz);
		(void)ui_svc_trunk_ctl(num, ctl_hz, at, PAGE);
		ctl_at = at;
	}
}

// Sorted for the list: Priority 1, 2, 3, then the locked out
static uint8_t prio_key(const ui_trunk_prio_t *p)
{
	uint8_t r = p->flags & UI_TRUNK_PRIO_RANK;
	return r != 0 ? r : 4u;
}

static void prio_read(uint8_t num)
{
	if (prio_of == num)
		return;
	nprio = ui_svc_trunk_prios(num, prios, UI_TRUNK_PRIO_MAX);
	prio_of = num;
	for (uint16_t i = 1; i < nprio; i++) {
		ui_trunk_prio_t x = prios[i];
		int j = i - 1;
		while (j >= 0 && (prio_key(&prios[j]) > prio_key(&x) ||
				  (prio_key(&prios[j]) == prio_key(&x) && prios[j].tg > x.tg))) {
			prios[j + 1] = prios[j];
			j--;
		}
		prios[j + 1] = x;
	}
}

static bool post(const ui_trunk_op_t *op)
{
	if (!ui_svc_trunk_edit(op)) {
		ui_toast(TR(TRUNK_TOAST_BUSY, "Busy saving: try again"));
		return false;
	}
	return true;
}

static void sb_prio(sbuf_t *b, uint8_t flags)
{
	uint8_t r = flags & UI_TRUNK_PRIO_RANK;
	if (r != 0) {
		sb_chr(b, 'P');
		sb_u32(b, r, 1);
	} else if (flags & UI_TRUNK_PRIO_LOCK) {
		sb_str(b, TR(TRUNK_VALUE_LOCKED_OUT, "Locked out"));
	}
}

// The typed digits as MHz: three of MHz, the rest after the point ("1509725" 150.9725)
static void sb_typed_mhz(sbuf_t *b)
{
	for (uint8_t k = 0; k < ndig; k++) {
		if (k == 3)
			sb_chr(b, '.');
		sb_chr(b, digits[k]);
	}
	sb_chr(b, '_');
}

static uint32_t typed_hz(void)
{
	if (ndig < 4)
		return 0;
	uint32_t mhz = 0, frac = 0, scale = 100000;
	for (uint8_t k = 0; k < 3; k++)
		mhz = mhz * 10u + (uint32_t)(digits[k] - '0');
	for (uint8_t k = 3; k < ndig && scale > 0; k++, scale /= 10u)
		frac += (uint32_t)(digits[k] - '0') * scale;
	uint32_t hz = mhz * 1000000u + frac;	// frac counted in Hz: the first digit after the point is 100 kHz
	return (hz >= 30000000u && hz <= 999999990u) ? hz : 0;
}

// Digits typed on the screen's last row ("Add ..."); * or Back takes one away. True: used
static bool digits_key(const input_event_t *ev, uint16_t add_row, uint8_t max)
{
	ui_frame_t *f = ui_frame();
	bool press = ev->gesture == GESTURE_PRESS;
	if (ev->action >= ACT_DIGIT_0 && ev->action <= ACT_DIGIT_9 && (press || ev->gesture == GESTURE_LONG)) {
		if (f->focus != add_row) {
			f->focus = add_row;	// typing goes to the Add row, wherever the cursor was
			ndig = 0;
		}
		if (ndig < max)
			digits[ndig++] = (char)('0' + ev->action - ACT_DIGIT_0);
		ui_dirty();
		return true;
	}
	if (ndig > 0 && press && (ev->action == ACT_BACK || ev->action == ACT_QUICK || ev->action == ACT_NAV_LEFT)) {
		ndig--;
		ui_dirty();
		return true;
	}
	return false;
}

// ======================= Systems =======================

// After the systems: New system, then what goes for all of them
enum { SX_NEW,
#if CONFIG_P25_ZONE_FOLLOW
	SX_FOLLOW,
#endif
#if CONFIG_P25_SITES
	SX_SITES, SX_FORGET,
#endif
	SX_COUNT };

static uint16_t systems_count(void)
{
	systems_read();
	return (uint16_t)(nsys + SX_COUNT);
}

#if CONFIG_P25_ZONE_FOLLOW || CONFIG_P25_SITES
static uint8_t sites_set[2];	// site memory and zone following as stored
static void sites_get(void)
{
	if (!sites_read) {	// once per codeplug change
		ui_svc_trunk_sites(sites_set);
		sites_read = true;
	}
}

static void extra_item(uint16_t i, ui_item_t *it, sbuf_t *b)
{
	sites_get();
	switch (i) {
#if CONFIG_P25_ZONE_FOLLOW
	case SX_FOLLOW: {
		static const tr_id_t names[] = { TRN(VALUE_OFF, "Off"), TRN(FOLLOW_VALUE_POWER_ON, "Power-on"),
			TRN(FOLLOW_VALUE_DRIVING, "Driving") };
		str_copy(it->label, sizeof it->label, TR(FOLLOW_ROW_MODE, "Zone follow"));
		sb_str(b, tr(names[sites_set[1] < 3u ? sites_set[1] : 1u]));
		break;
	}
#endif
#if CONFIG_P25_SITES
	case SX_SITES:
		str_copy(it->label, sizeof it->label, TR(SITES_ROW_REMEMBER, "Remember sites"));
		sb_str(b, sites_set[0] ? TR(VALUE_ON, "On") : TR(VALUE_OFF, "Off"));
		break;
	case SX_FORGET:
		str_copy(it->label, sizeof it->label, TR(SITES_ROW_FORGET, "Forget (hold OK)"));
		sb_u32(b, ui_svc_trunk_sites_kept(), 1);
		it->flags |= UI_ITEM_WARN;
		break;
#endif
	default: break;
	}
}

static void extra_select(uint16_t i, bool hold)
{
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	sites_get();
	op.op = UI_TR_SITES;
	op.idx = sites_set[0];
	op.flags = sites_set[1];
	switch (i) {
#if CONFIG_P25_ZONE_FOLLOW
	case SX_FOLLOW:
		op.flags = (uint8_t)((op.flags + 1u) % 3u);
		(void)post(&op);
		break;
#endif
#if CONFIG_P25_SITES
	case SX_SITES:
		op.idx = !op.idx;
		(void)post(&op);
		break;
	case SX_FORGET:
		if (!hold) {
			ui_toast(TR(SITES_TOAST_HOLD, "Hold OK to forget every site heard"));
			break;
		}
		ui_svc_trunk_sites_forget();
		ui_toast(TR(SITES_TOAST_FORGOTTEN, "Sites forgotten"));
		break;
#endif
	default: break;
	}
}
#else
static void extra_item(uint16_t i, ui_item_t *it, sbuf_t *b) { (void)i; (void)it; (void)b; }
static void extra_select(uint16_t i, bool hold) { (void)i; (void)hold; }
#endif

static void systems_item(uint16_t i, ui_item_t *it)
{
	systems_read();
	sbuf_t b;
	sb_init(&b, it->value, sizeof it->value);
	if (i > nsys) {
		extra_item((uint16_t)(i - nsys), it, &b);
		return;
	}
	if (i == nsys) {
		str_copy(it->label, sizeof it->label, TR(TRUNK_ROW_NEW_SYSTEM, "New system"));
		return;
	}
	const ui_trunk_sys_t *s = sys_row((uint8_t)i);
	str_copy(it->label, sizeof it->label, s->name[0] ? s->name : "?");
	sb_u32(&b, s->nctl, 1);
	sb_str(&b, TR(TRUNK_VALUE_CC_SHORT, " CC"));
	if (s->nctl == 0)
		it->flags |= UI_ITEM_WARN;
}

static void system_new_named(void)
{
	if (name_buf[0] == '\0')
		return;
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	op.op = UI_TR_SYS_NEW;
	// The lowest number no system uses (the trunked ones read; others are rare: the job refuses a taken one)
	uint8_t n = 0;
	systems_read();
	for (bool used = true; used && n < 0xFEu;) {
		used = false;
		for (uint8_t i = 0; i < nsys; i++)
			if (sys_no[i] == n)
				used = true;
		if (used)
			n++;
	}
	op.sys = n;
	str_copy(op.name, sizeof op.name, name_buf);
	if (post(&op))
		ui_toast(TR(TRUNK_TOAST_ADD_CC, "Saved: now add its control channels"));
}

static void systems_select(uint16_t i, bool hold)
{
	systems_read();
	if (i > nsys) {
		extra_select((uint16_t)(i - nsys), hold);
		return;
	}
	if (i == nsys) {
		if (nsys >= UI_TRUNK_SYS_MAX) {
			ui_toast(TR(TRUNK_TOAST_NO_ROOM, "No room for another"));
			return;
		}
		name_buf[0] = '\0';
		ui_menu_text_open(name_buf, CODEPLUG_NAME_LEN, system_new_named);
		return;
	}
	ui_push(SCR_SYSTEM, sys_no[i]);
}

const ui_scr_def_t ui_systems_screen = {
	.name = "systems", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_SYSTEMS, "Systems"),
	.hint = TRN(TRUNK_HINT_SYSTEMS, "OK open  Back"),
	.count = systems_count, .item = systems_item, .select = systems_select,
};

// ======================= One system =======================

enum { SY_NAME, SY_CTL, SY_HOLD, SY_PRIO, SY_CHANNEL, SY_DELETE, SY_COUNT };
static const uint8_t hold_steps[] = { 0, 1, 2, 3, 5, 10 };

static uint8_t sys_num(void) { return (uint8_t)ui_frame()->arg; }

static uint16_t system_count(void)
{
	return sys_find(sys_num()) != NULL ? SY_COUNT : 0;
}

static void system_item(uint16_t i, ui_item_t *it)
{
	const ui_trunk_sys_t *s = sys_find(sys_num());
	if (s == NULL)
		return;
	sbuf_t b;
	sb_init(&b, it->value, sizeof it->value);
	const char *label = "";
	switch (i) {
	case SY_NAME:
		label = TR(TRUNK_ROW_NAME, "Name");
		sb_str(&b, s->name);
		break;
	case SY_CTL:
		label = TR(TRUNK_ROW_CONTROL_CHANNELS, "Control channels");
		sb_u32(&b, s->nctl, 1);
		if (s->nctl == 0)
			it->flags |= UI_ITEM_WARN;
		break;
	case SY_HOLD:
		label = TR(TRUNK_ROW_HOLD, "Hold after call");
		sb_u32(&b, s->hold_s, 1);
		sb_str(&b, " s");
		break;
	case SY_PRIO:
		label = TR(TRUNK_ROW_PRIORITIES, "Priorities");
		prio_read(s->num);
		sb_u32(&b, nprio, 1);
		break;
	case SY_CHANNEL:
		label = TR(TRUNK_ROW_ADD_CHANNEL, "Add channel here");	// to the zone on view (its end)
		break;
	case SY_DELETE:
		label = TR(TRUNK_ROW_DELETE, "Delete (hold OK)");
		it->flags |= UI_ITEM_WARN;
		break;
	default: break;
	}
	str_copy(it->label, sizeof it->label, label);
}

static void system_renamed(void)
{
	if (name_buf[0] == '\0')
		return;
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	op.op = UI_TR_SYS_RENAME;
	op.sys = cur_sys;
	str_copy(op.name, sizeof op.name, name_buf);
	(void)post(&op);
}

static void system_select(uint16_t i, bool hold)
{
	const ui_trunk_sys_t *s = sys_find(sys_num());
	if (s == NULL)
		return;
	cur_sys = s->num;
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	op.sys = s->num;
	switch (i) {
	case SY_NAME:
		str_copy(name_buf, sizeof name_buf, s->name);
		ui_menu_text_open(name_buf, CODEPLUG_NAME_LEN, system_renamed);
		break;
	case SY_CTL:
		ui_push(SCR_SYS_CTL, s->num);
		break;
	case SY_HOLD: {
		uint8_t k = 0;
		while (k + 1u < sizeof hold_steps && hold_steps[k] <= s->hold_s)
			k++;
		if (hold_steps[k] <= s->hold_s)
			k = 0;	// past the last: around to the first
		op.op = UI_TR_SYS_HOLD;
		op.idx = hold_steps[k];
		(void)post(&op);
		break;
	}
	case SY_PRIO:
		ui_push(SCR_PRIO_SYS, s->num);
		break;
	case SY_CHANNEL: {
		const radio_view_t *v = ui_view();
		if (v->vfo) {
			ui_toast(TR(TRUNK_TOAST_PICK_ZONE, "Go to a zone's channel first"));
			break;
		}
		if (s->nctl == 0) {
			ui_toast(TR(TRUNK_TOAST_NEEDS_CC, "Add a control channel first"));
			break;
		}
		op.op = UI_TR_CHANNEL;
		op.zone = v->zone_index;
		op.pos = v->zone_size;
		str_copy(op.name, sizeof op.name, s->name);
		if (post(&op))
			ui_toast(TR(TRUNK_TOAST_CHANNEL_ADDED, "Channel added at the zone's end"));
		break;
	}
	case SY_DELETE:
		if (!hold) {
			ui_toast(TR(TRUNK_TOAST_HOLD_DELETE, "Hold OK to delete it and its channels' link"));
			break;
		}
		op.op = UI_TR_SYS_DELETE;
		if (post(&op)) {
			ui_pop();
			ui_toast(TR(TRUNK_TOAST_DELETED, "System deleted"));
		}
		break;
	default: break;
	}
}

static const char *system_title(void)
{
	const ui_trunk_sys_t *s = sys_find(sys_num());
	return s != NULL ? s->name : "";
}

const ui_scr_def_t ui_system_screen = {
	.name = "system", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_SYSTEM, "System"),
	.hint = TRN(TRUNK_HINT_SYSTEM, "OK change  Back"), .empty = TRN(TRUNK_EMPTY_GONE, "That system is gone"),
	.count = system_count, .item = system_item, .select = system_select, .title = system_title,
};

// ======================= A system's control channels =======================

static uint16_t ctl_count(void)
{
	ctl_read(sys_num(), 0);
	return (uint16_t)(nctl + (nctl < UI_TRUNK_CTL_MAX ? 1u : 0u));
}

static void ctl_item(uint16_t i, ui_item_t *it)
{
	ctl_read(sys_num(), i);
	sbuf_t b;
	if (i >= nctl) {
		str_copy(it->label, sizeof it->label, ndig > 0 ? TR(TRUNK_ROW_ADD, "Add") : TR(TRUNK_ROW_ADD_FREQ, "Add: type MHz"));
		sb_init(&b, it->value, sizeof it->value);
		if (ndig > 0) {
			sb_typed_mhz(&b);
			it->flags |= UI_ITEM_EDIT;
		}
		return;
	}
	sb_init(&b, it->label, sizeof it->label);
	sb_freq(&b, ctl_hz[i - ctl_at]);
	if (i == 0) {
		sb_init(&b, it->value, sizeof it->value);
		sb_str(&b, TR(TRUNK_VALUE_FIRST, "First"));
	}
	item_num_set(it, (uint16_t)(i + 1u));
}

static void ctl_select(uint16_t i, bool hold)
{
	ctl_read(sys_num(), 0);
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	op.sys = sys_num();
	if (i >= nctl) {
		op.hz = typed_hz();
		if (op.hz == 0) {
			ui_toast(TR(TRUNK_TOAST_TYPE_MHZ, "Type the MHz: 1509725 is 150.9725"));
			return;
		}
		op.op = UI_TR_CTL_ADD;
		if (post(&op))
			ndig = 0;
		return;
	}
	op.idx = (uint8_t)i;
	if (hold) {
		op.op = UI_TR_CTL_DEL;
		if (post(&op))
			ui_toast(TR(TRUNK_TOAST_REMOVED, "Removed"));
	} else if (i > 0) {
		op.op = UI_TR_CTL_TOP;
		if (post(&op))
			ui_toast(TR(TRUNK_TOAST_FIRST, "Hunted first now"));
	}
}

static bool ctl_key(const input_event_t *ev)
{
	ctl_read(sys_num(), 0);
	return nctl < UI_TRUNK_CTL_MAX && digits_key(ev, nctl, 9);
}

static void ctl_enter(void) { ndig = 0; }

const ui_scr_def_t ui_sys_ctl_screen = {
	.name = "sys-ctl", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_CONTROL, "Control"),
	.hint = TRN(TRUNK_HINT_CONTROL, TEXT_ALT_OPEN "OK first  Hold OK remove  0-9 add" TEXT_ALT_NEXT
		"OK first  Hold remove" TEXT_ALT_CLOSE),
	.count = ctl_count, .item = ctl_item, .select = ctl_select, .key = ctl_key, .title = system_title,
	.enter = ctl_enter,
};

// ======================= Priorities: the timings, then the systems =======================

enum { PT_WAIT, PT_CHECK, PT_LOOK, PT_COUNT };
static const uint16_t wait_steps[] = { 0, 50, 100, 250, 500, 1000 };		// 0: the radio's 150 ms
static const uint16_t check_steps[] = { 0, 2000, 3000, 10000, 15000, 0xFFFFu };	// 0: 5 s; 0xFFFF never
static const uint16_t look_steps[] = { 0, 50, 100, 150, 350, 500 };		// 0: 250 ms; 50 the shortest
static const uint16_t timing_def[PT_COUNT] = { 150, 5000, 250 };	// p25_follow.h's defaults

// The timings, a heading row, then the systems
#define PT_SYS0	(PT_COUNT + 1u)
static uint16_t prio_count(void)
{
	systems_read();
	return (uint16_t)(PT_SYS0 + nsys);
}

static void sb_ms(sbuf_t *b, uint16_t ms)
{
	if (ms >= 1000u && ms % 1000u == 0) {
		sb_u32(b, ms / 1000u, 1);
		sb_str(b, " s");
	} else {
		sb_u32(b, ms, 1);
		sb_str(b, " ms");
	}
}

static void prio_item(uint16_t i, ui_item_t *it)
{
	sbuf_t b;
	sb_init(&b, it->value, sizeof it->value);
	if (i < PT_COUNT) {
		static const tr_id_t names[PT_COUNT] = { TRN(TRUNK_ROW_WAIT, "Wait time"),
			TRN(TRUNK_ROW_CHECK, "Check every"), TRN(TRUNK_ROW_LOOK, "Look for") };
		uint16_t *t = timing;
		if (!timing_read) {	// once per codeplug change, not per row and frame
			ui_svc_trunk_timing(timing);
			timing_read = true;
		}
		str_copy(it->label, sizeof it->label, tr(names[i]));
		if (i == PT_CHECK && t[i] == 0xFFFFu) {
			sb_str(&b, TR(TRUNK_VALUE_NEVER, "Never"));
		} else {
			sb_ms(&b, t[i] != 0 ? t[i] : timing_def[i]);
		}
		if (t[1] == 0xFFFFu && i == PT_LOOK)
			it->flags |= UI_ITEM_DIM;
		return;
	}
	if (i == PT_COUNT) {
		str_copy(it->label, sizeof it->label, TR(TRUNK_ROW_TG_BY_SYSTEM, "Talk groups of:"));
		it->flags |= UI_ITEM_INFO;
		return;
	}
	systems_read();
	str_copy(it->label, sizeof it->label, sys_row((uint8_t)(i - PT_SYS0))->name);
}

static uint16_t step_next(const uint16_t *steps, uint8_t n, uint16_t now)
{
	uint8_t k = 0;
	while (k < n && steps[k] != now)
		k++;
	return steps[k < n ? (k + 1u) % n : 0];
}

static void prio_select(uint16_t i, bool hold)
{
	(void)hold;
	if (i < PT_COUNT) {
		ui_trunk_op_t op;
		memset(&op, 0, sizeof op);
		op.op = UI_TR_TIMING;
		if (!timing_read) {
			ui_svc_trunk_timing(timing);
			timing_read = true;
		}
		memcpy(op.timing, timing, sizeof op.timing);
		if (i == PT_WAIT)
			op.timing[0] = step_next(wait_steps, sizeof wait_steps / sizeof wait_steps[0], op.timing[0]);
		else if (i == PT_CHECK)
			op.timing[1] = step_next(check_steps, sizeof check_steps / sizeof check_steps[0], op.timing[1]);
		else
			op.timing[2] = step_next(look_steps, sizeof look_steps / sizeof look_steps[0], op.timing[2]);
		(void)post(&op);
		return;
	}
	if (i < PT_SYS0)
		return;
	systems_read();
	ui_push(SCR_PRIO_SYS, sys_no[i - PT_SYS0]);
}

const ui_scr_def_t ui_prio_screen = {
	.name = "priorities", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_PRIORITIES, "Priorities"),
	.hint = TRN(TRUNK_HINT_PRIORITIES, "OK change / open  Back"),
	.count = prio_count, .item = prio_item, .select = prio_select,
};

// ======================= A system's talk groups =======================

static uint16_t psys_count(void)
{
	prio_read(sys_num());
	return (uint16_t)(nprio + (nprio < UI_TRUNK_PRIO_MAX ? 1u : 0u));
}

static void tg_label(char *out, size_t len, uint16_t tg)
{
	char name[CODEPLUG_NAME_LEN + 1];
	sbuf_t b;
	sb_init(&b, out, len);
	if (ui_contact_name(tg, true, name) && name[0]) {
		sb_str(&b, name);
	} else {
		sb_str(&b, "TG ");
		sb_u32(&b, tg, 1);
	}
}

static void psys_item(uint16_t i, ui_item_t *it)
{
	prio_read(sys_num());
	sbuf_t b;
	sb_init(&b, it->value, sizeof it->value);
	if (i >= nprio) {
		str_copy(it->label, sizeof it->label, ndig > 0 ? TR(TRUNK_ROW_ADD, "Add") : TR(TRUNK_ROW_ADD_TG, "Add: type TG"));
		if (ndig > 0) {
			for (uint8_t k = 0; k < ndig; k++)
				sb_chr(&b, digits[k]);
			sb_chr(&b, '_');
			it->flags |= UI_ITEM_EDIT;
		}
		return;
	}
	tg_label(it->label, sizeof it->label, prios[i].tg);
	sb_prio(&b, prios[i].flags);
	if (prios[i].flags & UI_TRUNK_PRIO_LOCK)
		it->flags |= UI_ITEM_DIM;
}

static void psys_select(uint16_t i, bool hold)
{
	(void)hold;
	prio_read(sys_num());
	cur_sys = sys_num();
	if (i >= nprio) {
		uint32_t tg = 0;
		for (uint8_t k = 0; k < ndig; k++)
			tg = tg * 10u + (uint32_t)(digits[k] - '0');
		if (tg == 0 || tg > 65535u) {
			ui_toast(TR(TRUNK_TOAST_TYPE_TG, "Type the talk group's number"));
			return;
		}
		ndig = 0;
		cur_tg = (uint16_t)tg;
	} else {
		cur_tg = prios[i].tg;
	}
	ui_push(SCR_PRIO_SET, 0);
}

static bool psys_key(const input_event_t *ev)
{
	prio_read(sys_num());
	return nprio < UI_TRUNK_PRIO_MAX && digits_key(ev, nprio, 5);
}

static void psys_enter(void) { ndig = 0; }

const ui_scr_def_t ui_prio_sys_screen = {
	.name = "prio-sys", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_PRIORITIES, "Priorities"),
	.hint = TRN(TRUNK_HINT_PRIO_SYS, TEXT_ALT_OPEN "OK change  0-9 add  Back" TEXT_ALT_NEXT "OK change  Back"
		TEXT_ALT_CLOSE),
	.count = psys_count, .item = psys_item, .select = psys_select, .key = psys_key, .title = system_title,
	.enter = psys_enter,
};

// ======================= One talk group's priority =======================

enum { PS_P1, PS_P2, PS_P3, PS_LOCK, PS_NONE, PS_COUNT };
static const uint8_t ps_flags[PS_COUNT] = { 1, 2, 3, UI_TRUNK_PRIO_LOCK, 0 };

static uint8_t pset_now(void)
{
	prio_read(cur_sys);
	for (uint16_t i = 0; i < nprio; i++)
		if (prios[i].tg == cur_tg)
			return prios[i].flags;
	return 0;
}

static uint16_t pset_count(void) { return PS_COUNT; }

static void pset_item(uint16_t i, ui_item_t *it)
{
	static const tr_id_t names[PS_COUNT] = { TRN(TRUNK_ROW_P1, "Priority 1"), TRN(TRUNK_ROW_P2, "Priority 2"),
		TRN(TRUNK_ROW_P3, "Priority 3"), TRN(TRUNK_ROW_LOCK, "Lock out"), TRN(TRUNK_ROW_NONE, "No priority") };
	str_copy(it->label, sizeof it->label, tr(names[i]));
	uint8_t now = pset_now();
	if ((i == PS_NONE && now == 0) || (i != PS_NONE && ps_flags[i] == now))
		str_copy(it->value, sizeof it->value, TR(TRUNK_VALUE_NOW, "Now"));
	item_num_set(it, (uint16_t)(i + 1u));
}

static void pset_select(uint16_t i, bool hold)
{
	(void)hold;
	ui_trunk_op_t op;
	memset(&op, 0, sizeof op);
	op.op = UI_TR_PRIO;
	op.sys = cur_sys;
	op.tg = cur_tg;
	op.flags = ps_flags[i];
	if (post(&op)) {
		ui_pop();
		ui_toast(TR(TRUNK_TOAST_SAVED, "Saved"));
	}
}

static const char *pset_title(void)
{
	static char t[CODEPLUG_NAME_LEN + 8];
	tg_label(t, sizeof t, cur_tg);
	return t;
}

const ui_scr_def_t ui_prio_set_screen = {
	.name = "prio-set", .flags = SF_LIST | SF_NUMBERED | SF_FIELD, .prefix = TRN(TRUNK_TITLE_SET, "Priority"),
	.hint = TRN(TRUNK_HINT_SET, "1-5 pick  Back"),
	.count = pset_count, .item = pset_item, .select = pset_select, .title = pset_title,
};

// ======================= Which system, for a talk group picked anywhere =======================

static uint16_t ppick_count(void)
{
	systems_read();
	return nsys;
}

static void ppick_item(uint16_t i, ui_item_t *it)
{
	systems_read();
	str_copy(it->label, sizeof it->label, sys_row((uint8_t)i)->name);	// its setting shows on the next page (a read a row
}									// would cost a walk of the area each)

static void ppick_select(uint16_t i, bool hold)
{
	(void)hold;
	systems_read();
	cur_sys = sys_no[i];
	ui_pop();
	ui_push(SCR_PRIO_SET, 0);
}

const ui_scr_def_t ui_prio_pick_screen = {
	.name = "prio-pick", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TRUNK_TITLE_WHICH_SYSTEM, "On which system"),
	.hint = TRN(TRUNK_HINT_PICK, "OK pick  Back"),
	.count = ppick_count, .item = ppick_item, .select = ppick_select, .title = pset_title,
};

bool ui_trunk_any_system(void)
{
	systems_read();
	return nsys > 0;
}

// A talk group's actions (Contacts, Recent, a call): its priority or lockout on a system: the trunked channel's, else
// the one picked (the only one, when there is one)
void ui_trunk_set_priority(uint8_t sys, uint16_t tg)
{
	systems_read();
	cur_tg = tg;
	if (sys_find(sys) == NULL && nsys == 1)
		sys = sys_no[0];
	if (sys_find(sys) == NULL) {
		if (nsys == 0) {
			ui_toast(TR(TRUNK_TOAST_NO_SYSTEM, "No trunked system in the codeplug"));
			return;
		}
		ui_push(SCR_PRIO_PICK, 0);
		return;
	}
	cur_sys = sys;
	ui_push(SCR_PRIO_SET, 0);
}

#endif
