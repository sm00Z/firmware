// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Calls recorded and heard (docs/spec/call-recording.md 8): Tools > Recordings plays, locks and deletes the recordings; the
// call log is the history kept on the data flash. The newest first in both
#include "config.h"
#if CONFIG_CALL_RECORD
#include <string.h>
#include "ui_nav.h"
#include "ui_app.h"
#include "fmt.h"
#include "i18n.h"

// --- Rows: what the ones on the screen hold, names looked up once ---
#define ROWS	12u
typedef struct {
	uint32_t row;			// 1 + its place in the list, 0 none
	callrec_info_t i;
	char dst[CODEPLUG_NAME_LEN + 1], src[CODEPLUG_NAME_LEN + 1];	// "" not a contact
} row_t;
static row_t rows[ROWS];
static uint32_t rows_serial;		// the codeplug the names are of
static bool rows_hist;			// of the call log, else of the recordings
static callrec_ref_t refs[ROWS];

// The recordings are found one from another, from the newest back: where every STEP-th is, so going up doesn't start over
#define STEP	32u
#define MARKS	40u
static struct { uint32_t call, lap; uint16_t sector; uint8_t page; } marks[MARKS];
static uint16_t found;			// how many are known by now; the list grows as it is scrolled
static bool found_all;
static uint32_t hist_top, hist_n;	// the call log as it was when it was opened
static uint8_t done_seen;		// ui_svc_rec_done
static uint8_t op_now;
static bool sure;			// Delete was pressed once
static callrec_ref_t cur;		// the recording the screen below is about
static callrec_info_t cur_i;

static void rows_drop(void)
{
	for (uint8_t k = 0; k < ROWS; k++)
		rows[k].row = 0;
}

static void names(row_t *r)
{
	r->dst[0] = r->src[0] = '\0';
	if (r->i.dst != 0)
		(void)ui_contact_name(r->i.dst, !(r->i.flags & CALLREC_F_UNIT), r->dst);
	if (r->i.src != 0)
		(void)ui_contact_name(r->i.src, false, r->src);
}

static row_t *row_at(uint32_t i, bool hist)
{
	if (rows_hist != hist || rows_serial != codeplug_serial()) {
		rows_drop();
		rows_hist = hist;
		rows_serial = codeplug_serial();
	}
	return &rows[i % ROWS];
}

// The recording at i of the list, into its row. False: there is none
static bool rec_load(uint32_t i, row_t **out)
{
	row_t *r = row_at(i, false);
	*out = r;
	if (r->row == i + 1u)
		return true;
	callrec_ref_t at;
	callrec_info_t info;
	memset(&at, 0, sizeof at);
	uint32_t k = 0;				// at is the one before k
	row_t *before = i != 0 ? &rows[(i - 1u) % ROWS] : NULL;
	if (before != NULL && before->row == i) {
		at = refs[(i - 1u) % ROWS];
		k = i;
	} else {
		uint32_t m = i / STEP;
		m = m < MARKS ? m : MARKS - 1u;
		while (m > 0 && marks[m].call == 0)
			m--;
		if (m > 0) {
			at.call = marks[m].call;
			at.lap = marks[m].lap;
			at.sector = marks[m].sector;
			at.page = marks[m].page;
			k = m * STEP;
		}
	}
	for (; k <= i; k++) {
		if (!ui_svc_rec_prev(&at, &info)) {
			found_all = true;
			found = (uint16_t)k;
			return false;
		}
		if ((k + 1u) % STEP == 0 && (k + 1u) / STEP < MARKS) {
			uint32_t m = (k + 1u) / STEP;
			marks[m].call = at.call;
			marks[m].lap = at.lap;
			marks[m].sector = at.sector;
			marks[m].page = at.page;
		}
	}
	r->row = i + 1u;
	r->i = info;
	refs[i % ROWS] = at;
	names(r);
	if (found < i + 1u)
		found = (uint16_t)(i + 1u);
	return true;
}

static void list_again(void)
{
	rows_drop();
	memset(marks, 0, sizeof marks);
	found = 0;
	found_all = false;
	uint32_t c;
	hist_top = ui_svc_hist_last(&c);
	hist_n = c;
}

// --- Text ---

static void sb_name(sbuf_t *b, const row_t *r)
{
	if (r->i.flags & CALLREC_F_EMERGENCY)
		sb_str(b, TR(CALL_LOG_EMERG, "EMERG "));
	if (r->dst[0]) {
		sb_str(b, r->dst);
	} else {
		sb_str(b, r->i.flags & CALLREC_F_UNIT ? "ID " : "TG ");
		sb_u32(b, r->i.dst, 1);
	}
}

static void sb_len(sbuf_t *b, uint32_t frames)
{
	uint32_t s = (frames + 25u) / 50u;
	sb_u32(b, s / 60u, 1);
	sb_chr(b, ':');
	sb_u32(b, s % 60u, 2);
}

// When it was, by the clock there: seconds of local time since 1970. False: the radio had no clock
static bool local(const callrec_info_t *i, uint32_t *t)
{
	if (i->time == 0)
		return false;
	int32_t off = i->tz != CALLREC_TZ_NONE ? i->tz * 900 : 0;
#if CONFIG_W2_STYLES
	if (ui_app_utc_offset() != UI_UTC_AUTO)
		off = ui_app_utc_offset() * 3600;
#endif
	*t = i->time + (uint32_t)off;
	return true;
}

static void sb_time(sbuf_t *b, uint32_t t)
{
	sb_u32(b, t / 3600u % 24u, 2);
	sb_chr(b, ':');
	sb_u32(b, t / 60u % 60u, 2);
}

static void sb_date(sbuf_t *b, uint32_t t)
{
	// Days since 1970 to month and day (the civil calendar, counted from March 0000)
	uint32_t z = t / 86400u + 719468u, e = z % 146097u;
	uint32_t y = (e - e / 1460u + e / 36524u - e / 146096u) / 365u;
	uint32_t d = e - (365u * y + y / 4u - y / 100u), m = (5u * d + 2u) / 153u;
	sb_u32(b, m < 10u ? m + 3u : m - 9u, 2);
	sb_chr(b, '/');
	sb_u32(b, d - (153u * m + 2u) / 5u + 1u, 2);
}

// "12/22 14:05", the date left out on the day of the newest call
static void sb_when(sbuf_t *b, const callrec_info_t *i, const callrec_info_t *newest)
{
	uint32_t t, n;
	if (!local(i, &t))
		return;
	if (newest == NULL || !local(newest, &n) || n / 86400u != t / 86400u) {
		sb_date(b, t);
		sb_chr(b, ' ');
	}
	sb_time(b, t);
}

static void sb_from(sbuf_t *b, const row_t *r)
{
	if (r->src[0])
		sb_str(b, r->src);
	else if (r->i.src != 0)
		sb_u32(b, r->i.src, 1);
}

static bool playing(const callrec_ref_t *r, radio_rec_view_t *v)
{
	ui_svc_rec_view(v);
	return v->state != RADIO_REC_IDLE && v->ref.call == r->call;
}

// ======================= Recordings =======================

static callrec_info_t newest;

static uint16_t rec_count(void)
{
	row_t *r;
	uint16_t want = (uint16_t)(ui_frame()->focus + ROWS);
	for (uint16_t k = found; !found_all && k < want; k++)
		if (rec_load(k, &r) && k == 0)
			newest = r->i;
	return found;
}

static void rec_item(uint16_t i, ui_item_t *it)
{
	row_t *r;
	radio_rec_view_t v;
	if (!rec_load(i, &r))
		return;
	sbuf_t b, vb;
	sb_init(&b, it->label, sizeof it->label);
	sb_init(&vb, it->value, sizeof it->value);
	sb_name(&b, r);
	// The longer text where it fits beside the name, else the shorter
	bool on = playing(&refs[i % ROWS], &v), lock = (r->i.flags & CALLREC_F_LOCKED) != 0;
	for (uint8_t k = on || lock ? 0 : 1u; k < 2u; k++) {
		if (on || lock)
			sb_str(&vb, k == 0 ? TEXT_ALT_OPEN : TEXT_ALT_NEXT);
		if (on) {
			if (k == 0)
				sb_str(&vb, TR(CALLS_VALUE_PLAYING, "Playing "));
			sb_len(&vb, v.at);
			sb_chr(&vb, '/');
		} else {
			if (lock)
				sb_str(&vb, k == 0 ? TR(CALLS_VALUE_LOCKED, "Locked ") : "L ");
			sb_when(&vb, &r->i, &newest);
			sb_chr(&vb, ' ');
		}
		sb_len(&vb, r->i.frames);
	}
	if (on || lock)
		sb_str(&vb, TEXT_ALT_CLOSE);
	if (on)
		it->flags |= UI_ITEM_TEMP;
	if (r->i.flags & CALLREC_F_EMERGENCY)
		it->flags |= UI_ITEM_WARN;
}

static void play_or_stop(const callrec_ref_t *ref, const callrec_info_t *i)
{
	radio_rec_view_t v;
	if (playing(ref, &v))
		ui_svc_rec_stop();
	else
		ui_svc_rec_play(ref, i);
}

static void rec_select(uint16_t i, bool hold)
{
	row_t *r;
	(void)hold;
	if (rec_load(i, &r))
		play_or_stop(&refs[i % ROWS], &r->i);
}

static void rec_context(uint16_t i)
{
	row_t *r;
	if (!rec_load(i, &r))
		return;
	cur = refs[i % ROWS];
	cur_i = r->i;
	sure = false;
	ui_push(SCR_RECORDING, 0);
}

const ui_scr_def_t ui_recordings_screen = {
	.name = "recordings", .flags = SF_LIST | SF_FIELD, .prefix = TRN(CALLS_TITLE_RECORDINGS, "Recordings"),
	.hint = TRN(CALLS_HINT_RECORDINGS, "OK play  # more  Back"),
	.empty = TRN(CALLS_EMPTY_RECORDINGS, "Nothing recorded yet"),
	.count = rec_count, .item = rec_item, .select = rec_select, .context = rec_context, .enter = list_again,
};

// ======================= One recording =======================

enum { R_PLAY, R_LOCK, R_DELETE, R_TO, R_FROM, R_WHEN, R_LENGTH, R_SITE, R_COUNT };

static uint16_t one_count(void) { return R_COUNT; }

static void one_item(uint16_t i, ui_item_t *it)
{
	static const tr_id_t labels[] = { TRN(CALLS_ROW_PLAY, "Play"), TRN(CALLS_ROW_LOCK, "Lock"), TRN(CALLS_ROW_DELETE, "Delete"),
		TRN(CALLS_ROW_TO, "Talk group"), TRN(CALLS_ROW_FROM, "From"), TRN(CALLS_ROW_WHEN, "When"),
		TRN(CALLS_ROW_LENGTH, "Length"), TRN(CALLS_ROW_SITE, "Site") };
	static row_t r;			// not on the UI task's stack; its names looked up once
	static uint32_t of;
	radio_rec_view_t v;
	if (of != cur.call) {
		of = cur.call;
		r.i = cur_i;
		names(&r);
	}
	r.i = cur_i;
	str_copy(it->label, sizeof it->label, tr(labels[i]));
	sbuf_t b;
	sb_init(&b, it->value, sizeof it->value);
	switch (i) {
	case R_PLAY:
		if (playing(&cur, &v)) {
			str_copy(it->label, sizeof it->label, TR(CALLS_ROW_STOP, "Stop"));
			sb_len(&b, v.at);
			it->flags |= UI_ITEM_TEMP;
		}
		break;
	case R_LOCK:
		sb_str(&b, cur_i.flags & CALLREC_F_LOCKED ? TR(VALUE_ON, "On") : TR(VALUE_OFF, "Off"));
		break;
	case R_DELETE:
		if (sure) {
			str_copy(it->label, sizeof it->label, TR(CALLS_VALUE_SURE, "OK again: delete"));
			it->flags |= UI_ITEM_WARN;
		}
		break;
	case R_TO:
		sb_name(&b, &r);
		break;
	case R_FROM:
		sb_from(&b, &r);
		break;
	case R_WHEN:
		sb_when(&b, &cur_i, NULL);
		break;
	case R_LENGTH:
		sb_len(&b, cur_i.frames);
		sb_str(&b, cur_i.codec == CALLREC_IMBE ? " P25" : " DMR");
		if (cur_i.flags & CALLREC_F_GAP)
			sb_str(&b, TR(CALLS_VALUE_GAP, " (parts missing)"));
		break;
	default:
		if (cur_i.rfss != 0xFF && cur_i.site != 0xFF) {
			sb_u32(&b, cur_i.rfss, 1);
			sb_chr(&b, '-');
			sb_u32(&b, cur_i.site, 1);
		}
		break;
	}
	if (i >= R_TO)
		it->flags |= UI_ITEM_INFO;
}

static void one_select(uint16_t i, bool hold)
{
	(void)hold;
	bool was_sure = sure;
	sure = false;
	if (i == R_PLAY) {
		play_or_stop(&cur, &cur_i);
	} else if (i == R_LOCK || (i == R_DELETE && was_sure)) {
		op_now = i == R_DELETE ? UI_REC_DELETE : cur_i.flags & CALLREC_F_LOCKED ? UI_REC_UNLOCK : UI_REC_LOCK;
		if (op_now == UI_REC_DELETE)
			ui_svc_rec_stop();
		if (!ui_svc_rec_op(op_now, &cur))
			ui_toast(TR(CALLS_TOAST_BUSY, "Busy: try again"));
	} else if (i == R_DELETE) {
		sure = true;
	}
	ui_dirty();
}

const ui_scr_def_t ui_recording_screen = {
	.name = "recording", .flags = SF_LIST | SF_FIELD, .prefix = TRN(CALLS_TITLE_RECORDING, "Recording"),
	.hint = TRN(CALLS_HINT_RECORDING, "OK select  Back"),
	.count = one_count, .item = one_item, .select = one_select,
};

// ======================= The call log =======================

static bool hist_load(uint16_t i, row_t **out)
{
	row_t *r = row_at(i, true);
	*out = r;
	if (r->row == i + 1u)
		return true;
	if (i >= hist_n)
		return false;
	r->row = i + 1u;
	if (!ui_svc_hist_get(hist_top - i, &r->i))
		memset(&r->i, 0, sizeof r->i);	// cut by a power-off, or gone since
	names(r);
	return true;
}

static uint16_t hist_count(void)
{
	// A call that came since: at the top of the list it is shown, further down the rows stay where they are
	uint32_t c, top = ui_svc_hist_last(&c);
	if (top != hist_top && ui_frame()->focus == 0)
		list_again();
	return (uint16_t)(hist_n < 60000u ? hist_n : 60000u);
}

static void hist_item(uint16_t i, ui_item_t *it)
{
	row_t *r, *first;
	static callrec_info_t top;
	if (i == 0 && hist_load(0, &first))
		top = first->i;
	if (!hist_load(i, &r) || r->i.frames == 0)
		return;
	sbuf_t b, vb;
	sb_init(&b, it->label, sizeof it->label);
	sb_init(&vb, it->value, sizeof it->value);
	sb_when(&b, &r->i, &top);
	if (r->i.time != 0)
		sb_chr(&b, ' ');
	sb_name(&b, r);
	bool site = r->i.rfss != 0xFF && r->i.site != 0xFF && r->i.site != 0;
	if (site)
		sb_str(&vb, TEXT_ALT_OPEN);
	sb_from(&vb, r);
	if (site) {
		sb_chr(&vb, ' ');
		sb_u32(&vb, r->i.rfss, 1);
		sb_chr(&vb, '-');
		sb_u32(&vb, r->i.site, 1);
		sb_str(&vb, TEXT_ALT_NEXT);	// the caller alone where both don't fit
		sb_from(&vb, r);
		sb_str(&vb, TEXT_ALT_CLOSE);
	}
	if (r->i.flags & CALLREC_F_EMERGENCY)
		it->flags |= UI_ITEM_WARN;
}

// An entry as an actions target: its talk group (OK), or its caller (#), named from the contacts when it is one
static bool hist_tg(uint16_t i, ui_target_t *t)
{
	row_t *r;
	if (!hist_load(i, &r) || r->i.dst == 0)
		return false;
	memset(t, 0, sizeof *t);
	t->id = r->i.dst;
	t->group = !(r->i.flags & CALLREC_F_UNIT);
	t->saved = r->dst[0] != '\0';
	memcpy(t->name, r->dst, sizeof r->dst);
	return true;
}

static void hist_select(uint16_t i, bool hold)
{
	(void)hold;
	ui_target_t t;
	if (hist_tg(i, &t))
		ui_open_actions(&t);
}

static void hist_context(uint16_t i)
{
	row_t *r;
	if (!hist_load(i, &r) || r->i.src == 0) {
		ui_toast(TR(CALL_LOG_NO_RADIO_ID, "No radio ID for this call"));
		return;
	}
	ui_target_t t;
	memset(&t, 0, sizeof t);
	t.id = r->i.src;
	t.heard_tg = r->i.dst;
	t.saved = r->src[0] != '\0';
	memcpy(t.name, r->src, sizeof r->src);
	ui_open_actions(&t);
}

const ui_scr_def_t ui_call_history_screen = {
	.name = "call-log", .flags = SF_LIST | SF_FIELD, .prefix = TRN(TITLE_CALL_LOG, "Call log"),
	.hint = TRN(CALL_LOG_HINT, "OK talkgroup  # caller  Back"),
	.empty = TRN(EMPTY_NO_CALLS_HEARD, "No calls heard yet"),
	.count = hist_count, .item = hist_item, .select = hist_select, .context = hist_context, .target = hist_tg,
	.enter = list_again,
};

// The caller # acts on: the P25 one talking, else the newest in the log. Home asks at every tick for its hint, so names
// and the log are read only when the caller, the log or the contacts changed
#define CALLER_LOOK	8u	// calls without a radio ID passed over, at most
bool ui_calls_last_caller(ui_target_t *t)
{
	static ui_target_t last;
	static uint32_t top_seen, serial_seen, live_seen;
	static bool known;
	uint32_t c, live = 0;
	const uint32_t top = ui_svc_hist_last(&c), serial = codeplug_serial();
#if CONFIG_P25
	const radio_view_t *v = ui_view();
	if (v->state == RS_RX)
		live = v->p25.src;
#endif
	if (!known || top != top_seen || serial != serial_seen || live != live_seen) {
		row_t r;
		known = true;
		top_seen = top;
		serial_seen = serial;
		live_seen = live;
		memset(&last, 0, sizeof last);
		memset(&r, 0, sizeof r);
#if CONFIG_P25
		if (live != 0) {
			r.i.src = live;
			if (v->p25.dst != v->p25.src)
				r.i.dst = v->p25.dst;
			if (v->p25.flags & RADIO_P25_UNIT)
				r.i.flags = CALLREC_F_UNIT;
		}
#endif
		for (uint32_t i = 0; r.i.src == 0 && i < c && i < CALLER_LOOK; i++) {
			if (!ui_svc_hist_get(top - i, &r.i))
				memset(&r.i, 0, sizeof r.i);	// cut by a power-off
		}
		if (r.i.src != 0) {
			names(&r);
			last.id = r.i.src;
			last.heard_tg = r.i.flags & CALLREC_F_UNIT ? 0 : r.i.dst;
			last.saved = r.src[0] != '\0';
			memcpy(last.name, r.src, sizeof r.src);
		}
	}
	*t = last;
	return last.id != 0;
}

bool ui_calls_any(void)
{
	uint32_t c;
	(void)ui_svc_hist_last(&c);
	return c != 0;
}

// ======================= The talk groups recorded when Record calls is Manual =======================

// A target's contacts, and whether they are recorded: looked up once for each target and codeplug, not at every draw
static struct { uint32_t id, serial; char name[CODEPLUG_NAME_LEN + 1]; uint16_t n[UI_CHOSEN_SAME]; uint8_t count; bool on, known; } ch;

static void chosen_load(const ui_target_t *t)
{
	uint32_t serial = codeplug_serial();
	if (ch.known && ch.id == t->id && ch.serial == serial && strncmp(ch.name, t->name, CODEPLUG_NAME_LEN) == 0)
		return;
	uint16_t n[UI_CHOSEN_SAME];
	uint8_t same = codeplug_contacts_same(t->id, true, n, UI_CHOSEN_SAME), named = 0;
	ch.known = true;
	ch.id = t->id;
	ch.serial = serial;
	str_copy(ch.name, sizeof ch.name, t->name);
	ch.on = false;
	// The ones of this name: a talk group of another mode may have the same number
	for (uint8_t i = 0; i < same; i++) {
		contact_t c;
		if (codeplug_contact(n[i], &c) && strcmp(c.name, ch.name) == 0)
			ch.n[named++] = n[i];
	}
	if (named == 0)
		memcpy(ch.n, n, sizeof n);
	ch.count = named != 0 ? named : same;
	for (uint8_t i = 0; i < ch.count; i++)
		ch.on = ch.on || codeplug_contact_record(ch.n[i]);
}

bool ui_calls_chosen(const ui_target_t *t)
{
	chosen_load(t);
	return ch.on;
}

void ui_calls_choose(const ui_target_t *t)
{
	chosen_load(t);
	if (ch.count == 0) {
		ui_toast(TR(CALLS_TOAST_SAVE_FIRST, "Save it as a contact first"));
	} else if (!ui_svc_choose_contacts(ch.n, ch.count, !ch.on)) {
		ui_toast(TR(CALLS_TOAST_BUSY, "Busy: try again"));
	} else if (!ch.on && ui_svc_setting_get(UI_SET_DMR_REPLAY) != RADIO_REC_PICK) {
		ui_toast(TR(CALLS_TOAST_NOT_MANUAL, "Counts when Record calls is Manual"));
	}
	ui_dirty();
}

// ======================= The Replay key, and what happens meanwhile =======================

static bool from_key;

void ui_calls_replay(void)
{
	radio_rec_view_t v;
	ui_svc_rec_view(&v);
	if (v.state != RADIO_REC_IDLE) {
		ui_svc_rec_stop();
		return;
	}
	from_key = true;
	ui_svc_rec_play_last();
}

// Every tick: why a recording didn't play or stopped, the end of a lock or a delete, the seconds of the one that plays
void ui_calls_poll(void)
{
	static uint8_t serial, state;
	static uint16_t sec;
	radio_rec_view_t v;
	bool ok;
	ui_svc_rec_view(&v);
	if (v.serial != serial) {
		serial = v.serial;
		from_key = false;
		switch (v.why) {
		case RADIO_REC_WHY_EMPTY: ui_toast(TR(DMR_REPLAY_EMPTY, "No recording")); break;
		case RADIO_REC_WHY_BUSY: ui_toast(TR(CALLS_TOAST_NOT_HERE, "Not now: scan or signal on this channel")); break;
		case RADIO_REC_WHY_CODEC: ui_toast(TR(CALLS_TOAST_CODEC, "Can't play it: no voice codec")); break;
		case RADIO_REC_WHY_GONE: ui_toast(TR(CALLS_TOAST_GONE, "That recording is gone")); break;
		case RADIO_REC_WHY_PRIO: ui_toast(TR(CALLS_TOAST_PRIO, "Stopped: Priority 1 call")); break;
		default: break;
		}
	}
	if (v.state != state || v.at / 50u != sec) {
		if (v.state == RADIO_REC_PLAYING && state != RADIO_REC_PLAYING && from_key) {
			// What the key plays, wherever the user is
			char name[CODEPLUG_NAME_LEN + 1];
			static char text[40];	// a toast keeps the address
			sbuf_t b;
			from_key = false;
			sb_init(&b, text, sizeof text);
			sb_str(&b, TR(CALLS_TOAST_REPLAY, "Replay: "));
			if (ui_contact_name(v.info.dst, !(v.info.flags & CALLREC_F_UNIT), name) && name[0])
				sb_str(&b, name);
			else
				sb_u32(&b, v.info.dst, 1);
			ui_toast(text);
		}
		state = v.state;
		sec = (uint16_t)(v.at / 50u);
		if (ui_frame()->scr == SCR_RECORDINGS || ui_frame()->scr == SCR_RECORDING)
			ui_dirty();
	}
	uint8_t d = ui_svc_rec_done(&ok);
	if (d == done_seen)
		return;
	done_seen = d;
	callrec_stats_t s;
	ui_svc_rec_stats(&s);
	if (!ok) {
		ui_toast(op_now == UI_REC_LOCK && s.ready ? TR(CALLS_TOAST_FULL, "Half the space is locked: unlock some") :
			 TR(CALLS_TOAST_FAILED, "Couldn't: it may be gone"));
	} else if (op_now == UI_REC_DELETE) {
		ui_toast(TR(CALLS_TOAST_DELETED, "Deleted"));
		if (ui_frame()->scr == SCR_RECORDING)
			ui_pop();
	} else {
		cur_i.flags ^= CALLREC_F_LOCKED;
		if (op_now == UI_REC_LOCK && s.locked * 5u >= s.sectors * 2u)	// 40 %, the limit is 50
			ui_toast(TR(CALLS_TOAST_NEARLY, "Locked. Nearly all the room for locked calls is used"));
	}
	list_again();
	ui_dirty();
}
#endif
