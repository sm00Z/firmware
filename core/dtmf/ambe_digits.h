// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Touch tones in AMBE+2 half-rate voice (DMR, NXDN, P25 Phase 2), read from the vocoder's frames without decoding them.
// An encoder that finds a steady tone sends a tone frame, which names the tone (TIA-102.BABA-1 chapter 7; the layout was
// checked against the public mbelib and mbelib-neo decoders, no code taken):
//   bits 0-5    all 1: a tone frame
//   bits 12-19  the tone: 128 to 143 are the DTMF digits 0-9, A-D, * and #
//   bits 20-23  bits 12-15 again
// These are all in the frame's two protected code words. The rest, more copies and the level, is not and isn't looked at.
// A digit is one good tone frame (20 ms) or more; a good frame that is not its tone ends it, a damaged or lost one does
// not. A string ends AMBE_DIGITS_END frames after its last digit, or with the call. No RTOS call, no allocation.
#ifndef AMBE_DIGITS_H
#define AMBE_DIGITS_H

#include <stdbool.h>
#include <stdint.h>

#define AMBE_DIGITS_MAX	16u	// digits a string keeps, as dtmf_rx.h's
#define AMBE_DIGITS_END	30u	// 600 ms

typedef struct {
	char str[AMBE_DIGITS_MAX + 1];
	uint8_t len;
	uint8_t idle;	// frames since the last digit
	char held;	// the digit still sounding, 0 none
} ambe_digits_t;

// The digit a frame of 49 parameter bits (one a byte, in vocoder order) names, 0: none
char ambe_digit(const uint8_t *bits);
// One frame, in order; NULL: damaged or lost. True: a string ended, it is in d->str until ambe_digits_reset
bool ambe_digits_frame(ambe_digits_t *d, const uint8_t *bits);
void ambe_digits_reset(ambe_digits_t *d);

#endif
