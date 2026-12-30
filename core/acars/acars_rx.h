// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (changes)
// ACARS reception: 2400 bit/s MSK in the audio of an AM receiver, 8 kHz. By lyra XE1POC, from DM32-nxdn-p25,
// experimental/data-rx/data_rx.h (commit ddd4f2f6). sm00Z: ACARS alone, the block given whole. Integers only
#ifndef ACARS_RX_H
#define ACARS_RX_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define ACARS_RATE	8000u
#define ACARS_LANES	5u
#define ACARS_BYTES	236u	// mode, address 7, acknowledgment, label 2, block; STX, text 220 at most, ETX or ETB

// Seven taps of a raised cosine at 1800 Hz give the audio in quadrature; a second set is a third of a sample late. Three
// samples on, that one is a whole bit (10/3 samples) behind, where a repeated bit (2400 Hz) has turned 360 degrees and a
// changed one (1200 Hz) 180. The sign of the dot product tells them apart. A difference of samples for the quadrature
// leaves too little margin for the receiver's audio filters.
typedef struct {
	uint32_t shift, quality;
	int phase;
} acars_lane_t;

typedef struct {
	acars_lane_t lane[ACARS_LANES];
	int16_t x[7], xi[3], xq[3];
	int pos, soft;
	uint16_t crc;
	uint8_t lock, bits, bytes, bcs, at;
	uint8_t len;		// of the last whole block, in block[]
	uint8_t block[ACARS_BYTES];
} acars_rx_t;

static inline void acars_reset(acars_rx_t *a)
{
	memset(a, 0, sizeof *a);
	for (unsigned i = 0; i < ACARS_LANES; i++)
		a->lane[i].phase = (int)(2 * i);
}

static inline unsigned acars_parity(uint32_t x)
{
	x ^= x >> 4;
	return (0x6996u >> (x & 15u)) & 1u;
}

static inline uint16_t acars_crc(uint16_t v, uint8_t b)
{
	v ^= b;
	for (unsigned i = 0; i < 8; i++)
		v = (uint16_t)((v >> 1) ^ ((v & 1u) ? 0x8408u : 0));
	return v;
}

// True: a block came through whole
static inline bool acars_byte(acars_rx_t *a, uint8_t b)
{
	a->crc = acars_crc(a->crc, b);
	if (a->bcs) {
		if (--a->bcs)
			return false;
		a->lock = 0;
		return a->crc == 0;
	}
	uint8_t c = b & 127u;
	if (!acars_parity(b) || a->bytes >= ACARS_BYTES - 1u) {
		a->lock = 0;
		return false;
	}
	unsigned n = a->bytes++;
	a->block[n] = c;
	if (n >= 12 && (c == 3 || c == 23)) {
		a->bcs = 2;
		a->len = (uint8_t)n;		// without the end's character
	} else if (n == 12 && c != 2) {
		a->lock = 0;
	}
	return false;
}

static inline bool acars_sample(acars_rx_t *a, int x)
{
	static const int16_t tap[4][7] = {
		{ -6, -95, 33, 256, 33, -95, -6 },
		{ 11, -31, -205, 0, 205, 31, -11 },
		{ 0, -63, -54, 223, 137, -97, -28 },
		{ 1, 10, -166, -114, 189, 97, -20 },
	};
	bool got = false;
	int v[4];
	a->x[a->at] = (int16_t)x;
	for (unsigned f = 0; f < 4; ++f) {
		int32_t sum = 0;
		for (unsigned k = 0; k < 7; ++k)
			sum += a->x[(a->at + 7 - k) % 7] * tap[f][k];
		v[f] = sum >> 12;
	}
	a->at = (uint8_t)((a->at + 1) % 7);
	int k = a->pos;
	int dot = (v[0] * a->xi[k] >> 3) + (v[1] * a->xq[k] >> 3);
	a->xi[k] = (int16_t)v[2];
	a->xq[k] = (int16_t)v[3];
	a->pos = (k + 1) % 3;
	for (unsigned i = 0; i < ACARS_LANES; ++i) {
		acars_lane_t *m = &a->lane[i];
		// The five phases are staggered by 2/10 of a bit.
		m->phase += 3;
		if (m->phase < 10)
			continue;
		m->phase -= 10;
		int soft = (3 - m->phase) * dot + m->phase * a->soft;
		m->quality += (unsigned)(soft < 0 ? -soft : soft) - (m->quality >> 4);
		unsigned bit = (m->shift >> 31) ^ (soft < 0);
		m->shift = (m->shift >> 1) | (bit << 31);
		uint32_t sync = m->shift >> 8;
		if (!a->bytes && !a->bits && (sync == 0x011616 || sync == 0xfee9e9) &&
		    (!a->lock || m->quality > a->lane[a->lock - 1].quality)) {
			if (sync != 0x011616)
				m->shift = ~m->shift;
			a->lock = (uint8_t)(i + 1);
			a->crc = 0;
			a->bcs = 0;
		} else if (a->lock == i + 1 && ++a->bits == 8) {
			a->bits = 0;
			got |= acars_byte(a, (uint8_t)(m->shift >> 24));
			if (!a->lock)
				a->bytes = 0;
		}
	}
	a->soft = dot;
	return got;
}

#endif
