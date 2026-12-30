// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// cpsSim's recorded calls (--calls N): the firmware's stores and its requests (cps/cps_calls.c) with made-up calls in them, and
// playback that decodes a DMR call to a 500 Hz tone, a frame at each pass of the main loop
#ifndef CALLS_SIM_H
#define CALLS_SIM_H

#include "cps/cps_calls.h"
#include "dmr/ambe/ambeVoice.h"
#include "hal_vocoder.h"
#include "radio/radio_rec.h"
#include "storage/callhist.h"
#include "storage/tracelog.h"

#define CALLS_AT	0xE10000u
#define CALLS_END	0xEE0000u
#define HIST_AT		0xEF0000u
#define TRACE_AT	0xEE0000u
static uint8_t call_queue[4800];
static radio_rec_view_t cs_view;
static ambe_voice_tap_t cs_tap;
static uint32_t cs_k;

static bool cs_present(void) { return true; }
static const hal_vocoder_t cs_vocoder = { .present = cs_present };

void ambeVoiceSetTap(ambe_voice_tap_t t) { cs_tap = t; }
void radio_rec_view(radio_rec_view_t *v) { *v = cs_view; }
bool radio_rec_playing(void) { return cs_view.state != RADIO_REC_IDLE; }
void radio_rec_stop(void) { cs_view.state = RADIO_REC_IDLE; }
void radio_rec_play(const callrec_ref_t *r, const callrec_info_t *i)
{
	cs_view = (radio_rec_view_t){ .state = RADIO_REC_PLAYING, .serial = cs_view.serial, .ref = *r, .info = *i };
	cs_k = 0;
}
void radio_rec_area(uint32_t at[4])
{
	at[0] = CALLS_AT;
	at[1] = CALLS_END;
	at[2] = at[3] = 0;
}

static void calls_pass(void)
{
	int16_t spk[160];
	callrec_poll(false);
	callhist_poll();
	tracelog_poll(false, 1798036200u, 210000u);
	if (cs_view.state != RADIO_REC_PLAYING || cs_tap == NULL || cs_tap(NULL) != AMBE_TAP_TAKE)
		return;
	if (cs_view.at >= cs_view.info.frames) {
		cs_view.state = RADIO_REC_IDLE;
		return;
	}
	for (int n = 0; n < 160; n++, cs_k++)
		spk[n] = (int16_t)((cs_k % 16u < 8u ? 1 : -1) * 6000);
	(void)cs_tap(spk);
	cs_view.at++;
}

static void calls_boot(void)
{
	callrec_begin(call_queue, sizeof call_queue);
	callrec_area(CALLS_AT, CALLS_END, 0, 0);
	callhist_init();
	tracelog_init();
	for (int n = 0; n < 40; n++)
		callrec_poll(false);
}

// Call k: TG 200 + k % 5 from unit 9000 + k, 40 + 3 k frames, every fourth DMR; byte b of frame f is k + f + b (seven bits); every
// 50th frame is lost
static void trace_make(void);
static void calls_make(unsigned n)
{
	trace_make();
	for (unsigned k = 1; k <= n; k++) {
		uint8_t codec = k % 4u == 0 ? CALLREC_AMBE : CALLREC_IMBE, f[11];
		uint16_t frames = (uint16_t)(40u + 3u * k);
		callrec_info_t i = { .time = 1798036200u + k * 60u, .dst = 200u + k % 5u, .src = 9000u + k, .channel = 3, .frames = frames, .codec = codec,
				     .rfss = 1, .site = (uint8_t)k, .system = 0, .tz = -28, .flags = k == 3 ? CALLREC_F_EMERGENCY : 0 };
		callrec_start(codec);
		for (uint16_t j = 0; j < frames; j++) {
			for (uint8_t b = 0; b < 11; b++)
				f[b] = (uint8_t)((k + j + b) & 0x7Fu);
			(void)callrec_frame(j % 50u == 49u ? NULL : f);
			callrec_poll(false);
		}
		callrec_end(&i);
		callhist_put(&i);
		for (int j = 0; j < 4; j++)
			callrec_poll(false);
	}
}

// The debugging log: turned on at 5 s, then 200 grants of TG 1001 from unit 1000 + i on 0-7, a second apart, at -100 dBm
static void trace_make(void)
{
	tracelog_set(true);
	tracelog_poll(false, 1798036200u, 5000u);
	for (uint16_t i = 0; i < 200; i++) {
		uint8_t b[12] = { 0x80, 0, 0, 0, 7, 0x03, 0xE9, 0, (uint8_t)((1000u + i) >> 8), (uint8_t)(1000u + i), 0x93, 0x02 };
		tracelog_put(TRACE_P25_BLOCK, 100, b, sizeof b, 5000u + 1000u * i);
		tracelog_poll(false, 0, 5000u + 1000u * i);
	}
	tracelog_set(false);
	tracelog_poll(false, 0, 210000u);
}
#endif
