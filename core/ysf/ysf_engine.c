// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only, on the air session alone, memory given by the caller)
// YSF voice received on a channel (ysf_engine.h)
#include "ysf_engine.h"

#include <string.h>

uint32_t ysf_engine_fit(const hal_air_t *air)
{
	return air_session_fit(air, &ysf_air_mode) & ~(uint32_t)AIR_FIT_TX;	// it never transmits
}

// ── Receive (provider's task) ──
// Voice we can play whose DG-ID is ours, or every call with ours at 0 (ysf.md 5.1)
static bool wanted(const ysf_engine_t *e, const ysf_call_t *c)
{
	return (ysf_dt_dn(c->dt) || (c->dt == YSF_DT_VW && e->hooks.rx_vw)) &&
	       (e->cfg.rx_dgid == YSF_DGID_ALL || c->dgid == e->cfg.rx_dgid);
}

static void publish(ysf_engine_t *e, const ysf_call_t *c, bool active)
{
	e->seq++;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	if (c)
		e->view.rx = *c;
	e->view.rx_active = active;
	e->view.rx_played = active && e->played;
	__atomic_signal_fence(__ATOMIC_SEQ_CST);
	e->seq++;
}

// The call's fields as they are now: whether it plays, and the hook that says so
static void fields(ysf_engine_t *e, const ysf_call_t *c)
{
	bool play = wanted(e, c), was = e->played;

	e->played = play;
	publish(e, c, true);
	if (play && !was && e->hooks.rx_start)
		e->hooks.rx_start(c, e->ctx);
	else if (play && was && e->hooks.rx_update)
		e->hooks.rx_update(c, e->ctx);
	else if (!play && was && e->hooks.rx_end)
		e->hooks.rx_end(e->ctx);
}

static void on_start(const ysf_call_t *c, void *ctx)
{
	ysf_engine_t *e = ctx;

	e->played = false;
	e->view.rx_calls++;
	fields(e, c);
}

static void on_update(const ysf_call_t *c, void *ctx)
{
	fields(ctx, c);
}

static bool plays(ysf_engine_t *e)
{
	if (e->recheck) {
		e->recheck = false;
		fields(e, &e->rx.call);
	}
	return e->played;
}

static void on_voice(const uint8_t v[YSF_VOICE_BYTES], void *ctx)
{
	ysf_engine_t *e = ctx;

	if (plays(e) && e->hooks.rx_voice)
		e->hooks.rx_voice(v, e->ctx);
}

static void on_vw(const uint8_t v[YSF_VW_BYTES], uint8_t errs, void *ctx)
{
	ysf_engine_t *e = ctx;

	if (plays(e) && e->hooks.rx_vw)
		e->hooks.rx_vw(v, errs, e->ctx);
}

static void on_end(void *ctx)
{
	ysf_engine_t *e = ctx;
	bool was = e->played;

	e->played = false;
	publish(e, NULL, false);
	if (was && e->hooks.rx_end)
		e->hooks.rx_end(e->ctx);
}

static const ysf_call_sink_t sink = { on_start, on_update, on_voice, on_vw, on_end };
static const air_session_ops_t ops = { 0 };	// receive only

bool ysf_engine_begin(ysf_engine_t *e, const hal_air_t *air, const ysf_engine_cfg_t *cfg,
		      const ysf_engine_hooks_t *hooks, void *ctx, const ysf_engine_mem_t *mem)
{
	memset(e, 0, sizeof *e);
	e->cfg = *cfg;
	e->hooks = *hooks;
	e->ctx = ctx;
	ysf_call_rx_init(&e->rx, &sink, e, mem->work);
#if CONFIG_AIR_RX_ADAPT
	air_softmodem_lend(mem->adapt);		// before the open: a provider with a soft modem sets it up there
#endif
	if (air_session_open(&e->session, air, &ysf_air_mode, &e->rx.rx, e->frame, e->soft, YSF_FRAME_SYMS, &ops, e))
		return true;
#if CONFIG_AIR_RX_ADAPT
	air_softmodem_lend(NULL);
#endif
	return false;
}

void ysf_engine_end(ysf_engine_t *e)
{
	air_session_close(&e->session);
#if CONFIG_AIR_RX_ADAPT
	air_softmodem_lend(NULL);
#endif
}

void ysf_engine_retuned(ysf_engine_t *e)
{
	air_session_retuned(&e->session);
}

void ysf_engine_set(ysf_engine_t *e, const ysf_engine_cfg_t *cfg)
{
	e->cfg = *cfg;
	e->recheck = true;
}

void ysf_engine_view(const ysf_engine_t *e, ysf_engine_view_t *out)
{
	uint8_t s;

	do {
		s = e->seq;
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
		*out = e->view;
		__atomic_signal_fence(__ATOMIC_SEQ_CST);
	} while ((s & 1) || s != e->seq);
}
