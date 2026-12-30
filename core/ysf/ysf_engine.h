// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only, on the air session alone, memory given by the caller)
// YSF voice (DN and VW) received on a channel (docs/spec/ysf.md 5): the call layer (ysf.h) on an air interface session
// (core/air/air_session.h). The radio core begins it on a YSF channel and ends it on leaving; in between it receives
// calls and hands their voice frames to a sink. It never transmits. No RTOS call: the radio core's task and the
// provider's task use it as air_session.h describes.
#ifndef RFOUNDRY_YSF_ENGINE_H
#define RFOUNDRY_YSF_ENGINE_H

#include "ysf.h"
#include "../air/air_session.h"
#include "../air/air_softmodem.h"

typedef struct {
	// From the provider's task. start: a call we play began (its fields may still fill in: update). voice: a DN call's
	// voice frame, as the DMR side's voice path takes it; vw: a VW call's, full rate, with what its codes corrected
	// (ysf.h). NULL vw: VW calls show and don't play
	void (*rx_start)(const ysf_call_t *c, void *ctx);
	void (*rx_update)(const ysf_call_t *c, void *ctx);
	void (*rx_voice)(const uint8_t v[YSF_VOICE_BYTES], void *ctx);
	void (*rx_vw)(const uint8_t imbe[YSF_VW_BYTES], uint8_t errs, void *ctx);
	void (*rx_end)(void *ctx);
} ysf_engine_hooks_t;

typedef struct {
	uint8_t rx_dgid;	// YSF_DGID_ALL: every call; else only calls with this DG-ID
} ysf_engine_cfg_t;

// Memory the engine runs in besides its own, the caller's until ysf_engine_end: other modes' while they don't run
typedef struct {
	ysf_fec_work_t *work;			// the decoders'
#if CONFIG_AIR_RX_ADAPT
	air_softmodem_adapt_t *adapt;		// lent to a soft modem receiving the session (ysf.md 5.4); NULL: without it
#endif
} ysf_engine_mem_t;

typedef struct {
	bool rx_active;		// a call is being received (whether or not it is played)
	bool rx_played;
	ysf_call_t rx;		// its fields; kept after it ends (the last call heard)
	uint32_t rx_calls;
} ysf_engine_view_t;

typedef struct {
	air_session_t session;
	ysf_call_rx_t rx;
	ysf_engine_cfg_t cfg;
	ysf_engine_hooks_t hooks;
	void *ctx;
	bool played;				// the call in hand passes the DG-ID
	volatile bool recheck;			// ysf_engine_set changed what passes it
	volatile uint8_t seq;			// odd while the provider's task writes view
	ysf_engine_view_t view;
	uint8_t frame[YSF_FRAME_BYTES];		// the framer's frame buffer ...
	int8_t soft[YSF_FRAME_SYMS];		// ... and its soft values, for the decoders
} ysf_engine_t;

// What the board's provider gives YSF: AIR_FIT_xxx, 0 = this board can't
uint32_t ysf_engine_fit(const hal_air_t *air);
// Start on the tuned channel (the board in its digital mode, its DMR stack stopped). False: no provider, no fit
bool ysf_engine_begin(ysf_engine_t *e, const hal_air_t *air, const ysf_engine_cfg_t *cfg,
		      const ysf_engine_hooks_t *hooks, void *ctx, const ysf_engine_mem_t *mem);
void ysf_engine_end(ysf_engine_t *e);
void ysf_engine_retuned(ysf_engine_t *e);
// Change what is received while running
void ysf_engine_set(ysf_engine_t *e, const ysf_engine_cfg_t *cfg);
// A copy of the state for the radio core's task
void ysf_engine_view(const ysf_engine_t *e, ysf_engine_view_t *out);

#endif
