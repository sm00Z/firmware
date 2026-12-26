// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "radio/cw_tone.h"

#define FLOOR	((uint64_t)64 * 40 * 64 * 40)	// a tone of amplitude 64: anything quieter is no beep

// 2 cos(2 pi k / 80) in Q14, k = 4 (400 Hz) to 14 (1400 Hz)
static const int16_t coef[CW_TONE_BINS] = {
	31164, 30274, 29197, 27939, 26510, 24917, 23170, 21281, 19261, 17121, 14876 };

void cw_tone_init(cw_tone_t *t)
{
	*t = (cw_tone_t){ 0 };
}

static void block_end(cw_tone_t *t)
{
	uint64_t p[CW_TONE_BINS];
	unsigned best = 0;
	for (unsigned i = 0; i < CW_TONE_BINS; i++) {
		int64_t a = t->s1[i], b = t->s2[i];
		int64_t v = a * a + b * b - ((a * coef[i]) >> 14) * b;
		p[i] = v > 0 ? (uint64_t)v : 0;
		if (p[i] > p[best])
			best = i;
		t->s1[i] = t->s2[i] = 0;
	}
	// A pitch between two steps shares its power between them
	uint64_t side = best > 0 ? p[best - 1u] : 0;
	if (best + 1u < CW_TONE_BINS && p[best + 1u] > side)
		side = p[best + 1u];
	uint64_t power = p[best] + side;
	int moved = (int)best - (int)t->bin;
	t->peak -= t->peak >> 9;
	// A pure tone has 40 times the block's energy as power. 22 of 40 leaves room for noise under a weak signal
	bool on = power >= FLOOR && power >= 22u * t->energy && power >= t->peak / 4u &&
		  (!t->on || (moved >= -1 && moved <= 1));
	if (on) {
		if (power > t->peak)
			t->peak = power;
		t->bin = (uint8_t)best;
	}
	t->on = on;
	t->energy = 0;
	t->n = 0;
}

bool cw_tone_sample(cw_tone_t *t, int16_t pcm)
{
	int32_t x = pcm - (t->low_q8 >> 8);
	t->low_q8 += x * 64;	// a quarter of the way each sample: about 370 Hz
	t->energy += (uint64_t)((int64_t)x * x);
	for (unsigned i = 0; i < CW_TONE_BINS; i++) {
		int32_t s = (int32_t)(((int64_t)t->s1[i] * coef[i]) >> 14) - t->s2[i] + x;
		t->s2[i] = t->s1[i];
		t->s1[i] = s;
	}
	if (++t->n < CW_TONE_BLOCK)
		return false;
	block_end(t);
	return true;
}
