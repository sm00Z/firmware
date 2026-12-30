// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A small POCSAG transmission as samples, for the radio's test and the simulator (pocsagTest.c has the harder signals)
#ifndef POCSAG_SIGNAL_H
#define POCSAG_SIGNAL_H
#include <stdint.h>
#include <string.h>

typedef struct { uint8_t bit[16384]; unsigned n; uint32_t frame[192]; unsigned slot; } pocsag_tx_t;

static uint32_t ptx_coded(uint32_t d)	// 21 bits
{
	uint32_t r = d << 10;
	for (int i = 30; i >= 10; i--) if (r >> i & 1) r ^= 0x769u << (i - 10);
	uint32_t w = (d << 10 | r) << 1;
	return w | (uint32_t)__builtin_parity(w);
}
static void ptx_text(pocsag_tx_t *t, uint32_t address, unsigned fn, const char *s)
{
	while (t->slot % 16 != (address & 7) * 2) t->frame[t->slot++] = 0x7A89C197u;
	t->frame[t->slot++] = ptx_coded((address >> 3) << 2 | fn);
	uint32_t d = 0;
	unsigned len = (unsigned)strlen(s) * 7;
	for (unsigned i = 0; i < len || i % 20; i++) {
		d = d << 1 | (i < len ? (uint32_t)s[i / 7] >> (i % 7) & 1 : 0);
		if (i % 20 == 19) { t->frame[t->slot++] = ptx_coded(1u << 20 | (d & 0xFFFFF)); d = 0; }
	}
}
static void ptx_word(pocsag_tx_t *t, uint32_t w) { for (int i = 31; i >= 0; i--) t->bit[t->n++] = w >> i & 1; }
// Samples at 8 kHz; returns how many
static size_t ptx_samples(pocsag_tx_t *t, unsigned rate, int16_t *out, size_t max)
{
	while (t->slot % 16) t->frame[t->slot++] = 0x7A89C197u;
	for (int i = 0; i < 576; i++) t->bit[t->n++] = !(i & 1);
	for (unsigned i = 0; i < t->slot; i++) { if (i % 16 == 0) ptx_word(t, 0x7CD215D8u); ptx_word(t, t->frame[i]); }
	size_t k = 0;
	for (; k < max && k * rate / 8000 < t->n; k++) out[k] = t->bit[k * rate / 8000] ? -5000 : 5000;
	for (int i = 0; i < 400 && k < max; i++) out[k++] = 0;
	return k;
}
#endif
