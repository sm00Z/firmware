// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Made-up aircraft messages (ACARS) as an AM receiver gives them: 2400 bit/s MSK, 1200 Hz where the bit changes and 2400 Hz
// where it doesn't, at 8 kHz
#ifndef ACARS_SIGNAL_H
#define ACARS_SIGNAL_H
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef struct {
	double level, noise, dc;	// peak, RMS noise, offset
	double first;			// how far into the first sample's time it begins, 0 to 1
	int damage;			// a bit to turn over, -1 none
	uint32_t seed;
} ctx_t;
#define CTX_CLEAN	((ctx_t){ .level = 9000, .damage = -1, .seed = 1 })

static double ctx_random(uint32_t *s)	// about normal, 1 RMS
{
	double v = 0;
	for (int i = 0; i < 12; i++) {
		*s = *s * 1664525u + 1013904223u;
		v += (*s >> 8) / 16777216.0;
	}
	return v - 6.0;
}

// block: from the mode's character to the last one of the text, without STX's or ETX's parity; its samples in pcm
static int ctx_block(const char *block, int len, const ctx_t *t, int16_t *pcm, int max)
{
	static uint8_t bits[3000];
	int n = 0, k = 0;
	uint16_t crc = 0;
	uint32_t seed = t->seed;
#define BITS(v, c)	for (int j_ = 0; j_ < (c); j_++) bits[n++] = (uint8_t)((uint32_t)(v) >> j_ & 1u)
	for (int i = 0; i < 128; i++)
		bits[n++] = 1;
	BITS(0x011616, 24);
	int start = n;
	for (int i = 0; i <= len; i++) {
		uint8_t c = i == len ? 3 : (uint8_t)block[i];
		if (!__builtin_parity(c))
			c |= 0x80;
		BITS(c, 8);
		crc ^= c;
		for (int b = 0; b < 8; b++)
			crc = (uint16_t)(crc & 1u ? crc >> 1 ^ 0x8408u : crc >> 1);
	}
	BITS(crc, 16);
	BITS(0x7F, 8);
#undef BITS
	if (t->damage >= 0)
		bits[start + t->damage] ^= 1u;
	double phase = 0, at = -t->first;	// in samples: a bit is 10/3 of them
	for (int i = 0; k < max; k++) {
		while (i < n && k >= at + 10.0 / 3.0) {
			phase += (i > 0 && bits[i] != bits[i - 1] ? 0.5 : 1.0);
			at += 10.0 / 3.0;
			i++;
		}
		if (i >= n)
			break;
		double p = phase + (i > 0 && bits[i] != bits[i - 1] ? 0.5 : 1.0) * (k - at) * 0.3;
		double v = t->level * sin(6.283185307179586 * p) + t->dc + (t->noise != 0 ? t->noise * ctx_random(&seed) : 0);
		pcm[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
	return k;
}

// From an aircraft: its registration, the message's label, number and flight, and the text
static int ctx_message(const char *aircraft, const char *label, const char *flight, const char *text, const ctx_t *t, int16_t *pcm, int max)
{
	char b[300];
	int n = 0;
	b[n++] = '2';
	for (int i = (int)strlen(aircraft); i < 7; i++)
		b[n++] = '.';
	for (const char *p = aircraft; *p != '\0';)
		b[n++] = *p++;
	b[n++] = 0x15;
	b[n++] = label[0];
	b[n++] = label[1];
	b[n++] = flight != NULL ? '4' : 'C';
	b[n++] = 2;
	if (flight != NULL) {
		memcpy(b + n, "M01A", 4);
		n += 4;
		memcpy(b + n, flight, 6);
		n += 6;
	}
	for (const char *p = text; *p != '\0' && n < 290;)
		b[n++] = *p++;
	return ctx_block(b, n, t, pcm, max);
}
#endif
