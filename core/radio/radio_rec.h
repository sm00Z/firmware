// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Calls recorded and played (docs/spec/call-recording.md): between the voice paths (P25, DMR) and the recordings' store
// (storage/callrec.h). The voice path's task only puts frames in RAM; the housekeeping task does all the flash work, the
// frames of a recording being played included; the radio task hands those to the voice path that decodes them
#ifndef RFOUNDRY_RADIO_REC_H
#define RFOUNDRY_RADIO_REC_H

#include <stdbool.h>
#include <stdint.h>
#include "storage/callrec.h"
#include "dmr/call/dmr_call.h"

// The setting: which calls are recorded. RADIO_REC_PICK: the talk groups chosen (codeplug_contact_record), and emergencies
enum { RADIO_REC_ALL, RADIO_REC_PRIO, RADIO_REC_OFF, RADIO_REC_PICK, RADIO_REC_MODES };

// Start-up, before the voice paths
void radio_rec_init(void);
void radio_rec_set_mode(uint8_t mode);

// --- The voice path's task (P25: the provider's; DMR: the radio task) ---
typedef struct {
	uint32_t dst, src;
	bool unit, emergency;
	uint8_t prio;		// 1-3 on the channel's own system, 0 none
	uint8_t rfss, site;	// 0xFF not known
} radio_rec_call_t;
void radio_rec_start(uint8_t codec);
void radio_rec_note(const radio_rec_call_t *c);		// what is known of the call by now
void radio_rec_frame(const uint8_t *frame);		// NULL: lost
void radio_rec_end(bool keep);
// The receiver leaves the call for a moment (a trunked channel's priority look) and may be back: the next start goes on with
// the same recording if it is soon and of the same dst. radio_rec_left: often, ends one it didn't come back to
void radio_rec_pause(void);
void radio_rec_resume(uint8_t codec, uint32_t dst);	// P25: radio_rec_start, or goes on
void radio_rec_left(void);
#if CONFIG_FM_RECORD
// --- FM and AM (the radio task) ---
// An analog channel's sound, coded by P25's voice encoder in the memory P25's voice path has while P25 runs
typedef struct {
	bool open;		// the squelch is
	bool am;
	uint32_t hz, now_ms;
} radio_rec_fm_t;
bool radio_rec_fm_wanted(void);		// analog calls are recorded at all: they have space, and Record calls isn't Off
void radio_rec_fm(const radio_rec_fm_t *c, const int16_t *pcm, uint16_t n);	// 8 kHz; every poll, with nothing to hand over too
void radio_rec_fm_end(void);		// ends a call being recorded; the memory is free again
void radio_rec_set_share(uint8_t percent);	// of the recordings' space that analog calls have, 0 none
#endif
// DMR's sink: records, and hands on to the voice path while nothing is played
const dmr_voice_sink_t *radio_rec_dmr_sink(void);

// --- The radio task ---
void radio_rec_channel(uint16_t number, uint8_t system);	// the channel's number, its trunked system (0xFF none)
typedef struct {
	bool can;		// a recording may be played on this channel now
	bool dmr;		// the DMR stack runs (else P25 or neither)
} radio_rec_now_t;
void radio_rec_tick(const radio_rec_now_t *n);
// Playback stops here and now: the channel, or what a voice path runs on, is about to change
void radio_rec_cancel(void);

// --- The housekeeping task ---
void radio_rec_poll(uint32_t now_ms);
void radio_rec_flush(void);

// --- Any task ---
enum { RADIO_REC_IDLE, RADIO_REC_LOADING, RADIO_REC_PLAYING };
enum { RADIO_REC_WHY_NONE, RADIO_REC_WHY_EMPTY, RADIO_REC_WHY_BUSY, RADIO_REC_WHY_CODEC, RADIO_REC_WHY_GONE, RADIO_REC_WHY_PRIO };
typedef struct {
	uint8_t state;
	uint8_t why;		// why the last one didn't play, or stopped early
	uint8_t serial;		// moves when why is set
	uint16_t at;		// frames played
	callrec_ref_t ref;	// the call played, or played last
	callrec_info_t info;
} radio_rec_view_t;
void radio_rec_view(radio_rec_view_t *v);
bool radio_rec_playing(void);
void radio_rec_play(const callrec_ref_t *r, const callrec_info_t *i);
void radio_rec_play_last(void);
void radio_rec_stop(void);
void radio_rec_area(uint32_t at[4]);		// the flash the recordings use: from, to, and a second range
uint32_t radio_rec_time(uint32_t now_ms);	// seconds since 1970 UTC, 0: the clock was never set
int8_t radio_rec_tz(void);			// local time now, quarter hours from UTC (callrec_info_t.tz)

#endif
