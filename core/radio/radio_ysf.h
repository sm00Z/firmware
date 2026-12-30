// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (receive only)
// System Fusion (YSF) on a channel, the radio core's side (docs/spec/ysf.md 5): the engine (core/ysf/ysf_engine.h) in
// memory other modes don't use meanwhile, its DN voice to the DMR side's voice path and its VW voice to P25's, and a
// compact view for the radio view. Receive only. radio_sm.c decides when it runs.
//
// A stored channel's DG-ID is its own (docs/spec/ysf-codeplug.md); the VFO, and a channel whose mode was changed to YSF
// for now, hear every one.
#ifndef RADIO_YSF_H
#define RADIO_YSF_H

#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "codeplug/codeplug.h"

#define RADIO_YSF_CALL_LEN	10u	// a call sign field
#define RADIO_YSF_ID_LEN	5u	// a radio ID
#define RADIO_YSF_DGID_MAX	99u

// view flags
#define RADIO_YSF_ON		0x01u	// the engine runs on this channel
#define RADIO_YSF_RX		0x02u	// a call is being received
#define RADIO_YSF_PLAYED	0x04u	// ... and passes the DG-ID (its voice plays)
#define RADIO_YSF_LATE		0x08u	// ... was joined after its header
#define RADIO_YSF_VW		0x10u	// ... has full-rate voice (VW), else DN
#define RADIO_YSF_DATA		0x20u	// ... carries data, no voice

// The radio view's part (radio_view_t.ysf): the call heard now, or the last one
typedef struct {
	uint8_t flags;		// RADIO_YSF_*
	uint8_t dgid;		// the DG-ID of the call heard
	uint8_t rx_dgid;	// the one the channel hears, 0 every one
	bool pos_valid;		// the caller sent its position
	bool pos_range;		// dist_m and bearing are worked out for it
	char src[RADIO_YSF_CALL_LEN + 1];	// the caller's call sign, "" not heard yet
	char src_id[RADIO_YSF_ID_LEN + 1];	// its radio ID, "" not heard yet
	int32_t lat, lon;	// 1e-7 degree
	uint32_t pos_dist_m;
	uint16_t pos_bearing;
} radio_ysf_view_t;

#if CONFIG_YSF
#include "radio/radio_air.h"

extern const radio_air_ops_t radio_ysf_air;

void radio_ysf_init(void);
// The board's provider receives YSF (any task)
bool radio_ysf_fits(void);
// A channel read from the codeplug, as the radio runs it: a live YSF channel (kind 6) becomes RADIO_MODE_YSF where the
// board receives it and its frequency allows a digital mode. False: left as read (parked)
bool radio_ysf_take(channel_t *ch);
// Radio task. begin: the board tuned in its digital mode, its DMR stack stopped. number: the stored channel ch is (0: the
// VFO). False: no provider, no fit, or the memory isn't free
bool radio_ysf_begin(const channel_t *ch, uint16_t number);
void radio_ysf_end(void);
bool radio_ysf_running(void);
void radio_ysf_retuned(void);
void radio_ysf_apply(const channel_t *ch, uint16_t number);	// the DG-ID changed: the engine takes it
// Digital monitor: while on, every DG-ID plays. Taken by the next begin or apply
void radio_ysf_monitor(bool on);
// Every tick: the voice paths and the view. True when the view changed
bool radio_ysf_poll(radio_ysf_view_t *v);

typedef struct {
	uint32_t calls, frames, fich_fail, dch_fail;
	uint32_t path_waits;		// voice frames that came before their voice path was on
	uint32_t begins, begin_fails;
} radio_ysf_stats_t;
void radio_ysf_stats(radio_ysf_stats_t *out);	// diagnostics, any task
#endif

#endif
