// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Morse sent as beeps on an FM signal (a repeater's ID): is there a steady tone in the receive audio? The audio is
// looked at 10 ms at a time in steps of 100 Hz, from 400 to 1400 Hz. A block counts when most of its sound is one
// pitch and that pitch stays put; voice and noise don't. The letters are cw_rx.h's work.
#ifndef RADIO_CW_TONE_H
#define RADIO_CW_TONE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CW_TONE_RATE	8000u
#define CW_TONE_BLOCK	80u	// samples: 10 ms
#define CW_TONE_BLOCK_MS 10u
#define CW_TONE_BINS	11u

typedef struct {
	int32_t s1[CW_TONE_BINS], s2[CW_TONE_BINS];	// a Goertzel filter for each pitch
	uint64_t energy;	// the block's, for the share the tone has of it
	uint64_t peak;		// the beeps' power, fading slowly: a block well below it is a gap
	int32_t low_q8;		// what is below the voice (hum, CTCSS), taken out
	uint8_t n;		// samples in the block so far
	uint8_t bin;		// the pitch heard
	bool on;
} cw_tone_t;

void cw_tone_init(cw_tone_t *t);
// One sample. True when it ended a block: t->on then says whether that block was a beep
bool cw_tone_sample(cw_tone_t *t, int16_t pcm);

#endif
