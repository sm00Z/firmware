// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only, in memory other modes don't use meanwhile)
// System Fusion on a channel, the radio core's side (radio_ysf.h)
#include "config.h"
#if CONFIG_YSF	// the whole file
#include <string.h>
#include "board.h"
#include "hal_time.h"
#include "radio/radio_ysf.h"
#include "radio/radio_bands.h"
#include "radio/radio_p25.h"
#if CONFIG_NXDN
#include "radio/radio_nxdn.h"
#endif
#include "ysf/ysf_engine.h"
#include "ysf/ysf_codeplug.h"
#include "codeplug/codeplug_modes.h"
#include "dmr/ambe/ambeVoice.h"
#include "dmr/call/dmr_call.h"
#include "p25/p25Voice.h"

// The voice frames YSF hands on are the ones the two voice paths take
_Static_assert(YSF_VOICE_BYTES == DMR_AMBE_FRAME_BYTES, "one half-rate voice frame");
_Static_assert(YSF_VW_BYTES == P25_IMBE_BYTES, "one full-rate voice frame");
_Static_assert(RADIO_YSF_CALL_LEN == YSF_CS_LEN && RADIO_YSF_ID_LEN == YSF_ID_LEN, "one field size");

static bool monitor;
static ysf_engine_t *eng;		// while running
static radio_ysf_stats_t stats;

void radio_ysf_init(void)
{
	monitor = false;
	eng = NULL;
}

bool radio_ysf_fits(void)
{
	return board.air != NULL && (ysf_engine_fit(board.air) & AIR_FIT_RX) != 0;
}

bool radio_ysf_take(channel_t *ch)
{
	if (ch->kind != CODEPLUG_KIND_YSF || !radio_ysf_fits() || radio_listen_band(ch->rx_hz))
		return false;
	ch->mode = RADIO_MODE_YSF;
	ch->bw = RADIO_BW_12K5;
	return true;
}

void radio_ysf_monitor(bool on)
{
	monitor = on;
}

// The DG-ID channel ch at number hears (0: the VFO)
static uint8_t channel_dgid(const channel_t *ch, uint16_t number)
{
	ysf_chan_t yc;

	return number != 0 && ysf_chan_load(number, ch, &yc) ? yc.rx_dgid : YSF_DGID_ALL;
}

static uint8_t set_dgid;		// what the channel says, the monitor aside: for the view

static void params(const channel_t *ch, uint16_t number, ysf_engine_cfg_t *c)
{
	set_dgid = channel_dgid(ch, number);
	c->rx_dgid = monitor ? YSF_DGID_ALL : set_dgid;
}

// ── Voice ──
// DN goes to the DMR side's voice path (ambeVoice.h), as NXDN's, VW to P25's (p25Voice.h). Each wants the one PCM stream,
// so one is on at a time: the radio task hands the stream over when a call's header says which it is; its voice comes a
// frame, 100 ms, later. The provider's task feeds only the path that is on
enum { PATH_NONE, PATH_DN, PATH_VW };
static volatile uint8_t path;		// radio task writes: the path on
static volatile uint8_t path_want;	// provider's task writes: the one the call played wants; PATH_NONE: no call
static volatile bool path_feeding;	// the provider's task is inside the path
static uint8_t fed;			// provider's task: the path this call was begun on

static void path_close(void)
{
	if (path == PATH_VW)
		p25VoiceEnd();
	else if (path == PATH_DN)
		ambeVoiceStop();
	path = PATH_NONE;
}

// Radio task. False: the provider's task is inside the path (the next tick), or there is no memory for it
static bool path_set(uint8_t to)
{
	uint8_t was = path;

	if (was == to)
		return true;
	path = PATH_NONE;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	if (path_feeding) {
		path = was;
		return false;
	}
	path = was;
	path_close();		// (nothing feeds: path is NONE from its end on)
	if (to == PATH_VW) {
		p25_voice_mem_t *m = radio_p25_vw_mem();	// after the stop: the DMR vocoder may be the one that lends it

		if (m == NULL)
			return false;
		p25VoiceBegin(m, YSF_VCH_PER_FRAME);	// a frame's voice is queued before a call plays
	} else {
		ambeVoiceStart();
	}
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	path = to;
	return true;
}

// Provider's task: the call's next step goes to path p, begun there if it isn't. False: p isn't on
static bool feed_enter(uint8_t p)
{
	path_feeding = true;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	if (path != p) {
		path_feeding = false;
		fed = PATH_NONE;
		return false;
	}
	if (fed != p) {
		fed = p;
		if (p == PATH_VW)
			p25VoiceHooks()->rx_start(NULL, NULL);
		else
			ambeVoiceSink()->begin(NULL, ambeVoiceSink()->ctx);
	}
	return true;
}

static void feed_leave(void)
{
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	path_feeding = false;
}

static void feed_end(void)
{
	uint8_t p = fed;

	if (p != PATH_NONE && feed_enter(p)) {
		if (p == PATH_VW)
			p25VoiceHooks()->rx_end(NULL);
		else
			ambeVoiceSink()->end(ambeVoiceSink()->ctx);
		feed_leave();
	}
	fed = PATH_NONE;
}

static void v_kind(const ysf_call_t *c, bool start)
{
	uint8_t p = c->dt == YSF_DT_VW ? PATH_VW : PATH_DN;

	if (!start && p == path_want)
		return;
	feed_end();		// a call that changed its kind, or whose end was not heard
	path_want = p;
	if (feed_enter(p))
		feed_leave();
}

static void v_start(const ysf_call_t *c, void *ctx) { (void)ctx; v_kind(c, true); }
static void v_update(const ysf_call_t *c, void *ctx) { (void)ctx; v_kind(c, false); }

static void v_voice(const uint8_t v[YSF_VOICE_BYTES], void *ctx)
{
	(void)ctx;
	if (!feed_enter(PATH_DN)) {
		stats.path_waits++;
		return;
	}
	ambeVoiceSink()->frame(v, ambeVoiceSink()->ctx);
	feed_leave();
}

static void v_vw(const uint8_t v[YSF_VW_BYTES], uint8_t errs, void *ctx)
{
	(void)ctx;
	if (!feed_enter(PATH_VW)) {
		stats.path_waits++;
		return;
	}
	p25VoiceHooks()->rx_voice(v, errs, NULL);
	feed_leave();
}

static void v_end(void *ctx)
{
	(void)ctx;
	path_want = PATH_NONE;
	feed_end();
}

static const ysf_engine_hooks_t hooks = { v_start, v_update, v_voice, v_vw, v_end };

static ysf_engine_t *mem_get(void)
{
#if CONFIG_NXDN
	return radio_nxdn_ysf_mem();
#else
	static ysf_engine_t own;

	return &own;
#endif
}

bool radio_ysf_begin(const channel_t *ch, uint16_t number)
{
	ysf_engine_cfg_t cfg;
	radio_p25_ysf_mem_t m;
	ysf_engine_t *e;

	radio_ysf_end();
	stats.begins++;
	params(ch, number, &cfg);
	e = mem_get();
	if (e == NULL || !radio_ysf_fits() || !radio_p25_ysf_mem(&m)) {
		stats.begin_fails++;
		return false;
	}
	path_want = fed = PATH_NONE;
	path_feeding = false;
	(void)path_set(PATH_DN);	// before the engine: its first call may come at once
	const ysf_engine_mem_t em = { m.work, m.adapt };
	if (!ysf_engine_begin(e, board.air, &cfg, &hooks, NULL, &em)) {
		path_close();
		stats.begin_fails++;
		return false;
	}
	eng = e;
	return true;
}

void radio_ysf_end(void)
{
	if (eng == NULL)
		return;
	ysf_engine_end(eng);	// the provider closed: no hook runs after this
	stats.calls += eng->view.rx_calls;
	stats.frames += eng->rx.stats.frames;
	stats.fich_fail += eng->rx.stats.fich_fail;
	stats.dch_fail += eng->rx.stats.dch_fail;
	path_close();
	eng = NULL;
}

bool radio_ysf_running(void)
{
	return eng != NULL;
}

void radio_ysf_retuned(void)
{
	if (eng != NULL)
		ysf_engine_retuned(eng);
}

void radio_ysf_apply(const channel_t *ch, uint16_t number)
{
	ysf_engine_cfg_t cfg;

	if (eng == NULL)
		return;
	params(ch, number, &cfg);
	ysf_engine_set(eng, &cfg);
}

// The caller's position, with its distance kept while it is the same one
static void position(radio_ysf_view_t *n, const radio_ysf_view_t *v, const ysf_call_t *c)
{
	n->pos_valid = c->has_pos;
	n->lat = c->has_pos ? c->lat : 0;
	n->lon = c->has_pos ? c->lon : 0;
	if (c->has_pos && v->pos_range && v->lat == c->lat && v->lon == c->lon) {
		n->pos_range = true;
		n->pos_dist_m = v->pos_dist_m;
		n->pos_bearing = v->pos_bearing;
	}
}

bool radio_ysf_poll(radio_ysf_view_t *v)
{
	radio_ysf_view_t n;

	if (eng == NULL) {
		n = *v;		// the last call heard stays
		n.flags &= (uint8_t)~(RADIO_YSF_ON | RADIO_YSF_RX | RADIO_YSF_PLAYED);
	} else {
		static ysf_engine_view_t ev;	// (the radio task's stack is short)
		uint8_t want = path_want;

		if (want != PATH_NONE)
			(void)path_set(want);
		if (path == PATH_VW)
			p25VoicePoll();
		ysf_engine_view(eng, &ev);
		memset(&n, 0, sizeof n);
		n.flags = RADIO_YSF_ON;
		if (ev.rx_active)
			n.flags |= RADIO_YSF_RX;
		if (ev.rx_active && ev.rx_played)
			n.flags |= RADIO_YSF_PLAYED;
		if (ev.rx.late)
			n.flags |= RADIO_YSF_LATE;
		if (ev.rx.dt == YSF_DT_VW)
			n.flags |= RADIO_YSF_VW;
		else if (ev.rx.dt == YSF_DT_DATA)
			n.flags |= RADIO_YSF_DATA;
		n.dgid = ev.rx.dgid;
		n.rx_dgid = set_dgid;
		memcpy(n.src, ev.rx.src, sizeof n.src);
		memcpy(n.src_id, ev.rx.src_id, sizeof n.src_id);
		position(&n, v, &ev.rx);
	}
	bool changed = memcmp(&n, v, sizeof n) != 0;
	*v = n;
	return changed;
}

void radio_ysf_stats(radio_ysf_stats_t *out)
{
	*out = stats;
	if (eng != NULL) {
		out->calls += eng->view.rx_calls;
		out->frames += eng->rx.stats.frames;
		out->fich_fail += eng->rx.stats.fich_fail;
		out->dch_fail += eng->rx.stats.dch_fail;
	}
}

// ── It never transmits (radio_air_ops_t) ──
static bool no_tx(void) { return true; }
static bool refuse(void) { return false; }
static void nothing(void) { }
static uint8_t tx_idle(void) { return (uint8_t)AIR_TX_IDLE; }

const radio_air_ops_t radio_ysf_air = {
	radio_ysf_running, no_tx, refuse, refuse, nothing, nothing, tx_idle, nothing, NULL,
};

#endif	// CONFIG_YSF
