// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Pager tones learned from what a channel carries (docs/spec/paging.md): the pitch of each 100 ms block, measured by the
// fire tones' decoder (firetone.h), and the touch-tone strings heard are looked at for pages nobody has entered:
//   two tones     A for 0.4 to 3.9 s, then B for at least 0.8 s, right after each other
//   a single one  at least 4 s
//   touch tones   2 to FIRETONE_DTMF_MAX digits in one string
// Several pages in a row (A B A B) are told apart, and a short tone ahead of a page isn't taken for its A. What was heard
// is given in the form of a department of the fire tones' table. Pure C and allocation-free
#ifndef TONELEARN_H
#define TONELEARN_H

#include <stdbool.h>
#include <stdint.h>

#define TONELEARN_A_MIN		4u	// blocks of 100 ms
#define TONELEARN_B_MIN		8u
#define TONELEARN_SINGLE_MIN	40u
#define TONELEARN_LONGEST	250u	// a tone longer than this is no page
#define TONELEARN_DIGITS_MIN	2u	// one digit is too often a keypad or a voice

typedef struct {
	uint32_t sum;			// of its blocks' pitches
	uint16_t n;
} tonelearn_seg_t;

typedef struct {
	uint16_t a_dhz, b_dhz;		// as firetone_entry_t's: b_dhz 0 a single tone, a_dhz with FIRETONE_DTMF_MARK digits
	uint8_t a_ds, b_ds;
} tonelearn_page_t;

typedef struct tonelearn_s {
	tonelearn_seg_t cur, seg[2];	// the tone being heard, and those right before it
	uint8_t segs, gap;
	uint16_t next_dhz;		// a block of another pitch: with a second one the tone changed
	tonelearn_page_t page;		// what was learned, while ready
	volatile bool ready;		// set last, cleared by whoever took the page
} tonelearn_t;

// Forget the tones in progress (another channel, the end of listening)
void tonelearn_reset(tonelearn_t *t);
// A block's pitch in 0.1 Hz, 0: no tone
void tonelearn_block(tonelearn_t *t, uint16_t dhz);
// The sound ended: a page whose last tone was still on counts
void tonelearn_end(tonelearn_t *t);
// A touch-tone string as a page. False: not one
bool tonelearn_digits(const char *s, tonelearn_page_t *out);
// Both are the same page: the tones within 1.5 %, or the same digits
bool tonelearn_same(uint16_t a1, uint16_t b1, uint8_t la1, uint8_t lb1, uint16_t a2, uint16_t b2, uint8_t la2, uint8_t lb2);

#endif
