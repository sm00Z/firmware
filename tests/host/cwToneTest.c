// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Morse sent as beeps (core/radio/cw_tone.c with cw_rx.c): every pitch and speed, noise, hum, a wrong speed setting,
// and what must give no letters: noise, voice-like sound, a steady tone.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "radio/cw_rx.h"
#include "radio/cw_tone.h"
#include "radio/morse.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint32_t seed = 1;
static double gauss(void)
{
	double s = 0;
	for (int i = 0; i < 12; i++) {
		seed = seed * 1664525u + 1013904223u;
		s += (seed >> 8) / 16777216.0;
	}
	return s - 6;
}
// Noise as the speaker gets it: de-emphasis takes the highs down
static double hiss(void)
{
	static double y;
	y += (gauss() * 2.5 - y) * 0.25;
	return y;
}

static char out[400];
// text at wpm and hz, amplitude a, noise and 100 Hz hum of those levels; the receiver set to set_wpm
static const char *hear(const char *text, unsigned wpm, double hz, double a, double noise, double hum, unsigned set_wpm)
{
	cw_tone_t t;
	struct cw_rx rx;
	morse_t m;
	cw_tone_init(&t);
	cw_rx_init(&rx, set_wpm, -105);
	rx.learns = true;
	morse_start(&m, text, (uint8_t)strlen(text), (uint8_t)wpm, 203);
	uint32_t end = 203u + (morse_units(text, (uint8_t)strlen(text)) + 9u) * m.dot_ms, clock = 0;
	unsigned n = 0;
	double level = 0;
	bool key = false;
	for (uint32_t i = 0; i < end * 8u; i++) {
		if (i % 8 == 0)
			key = morse_poll(&m, i / 8u);
		level += ((key ? 1.0 : 0.0) - level) * 0.05;	// soft edges, as an ID keyer makes them
		double v = a * level * sin(2 * M_PI * hz * i / 8000.0) + noise * hiss() + hum * sin(2 * M_PI * 100.0 * i / 8000.0);
		if (cw_tone_sample(&t, (int16_t)v)) {
			clock += CW_TONE_BLOCK_MS;
			char c = cw_rx_sample(&rx, clock, t.on ? -50 : -150, true);
			if (c != 0 && n < sizeof out - 1u)
				out[n++] = c;
		}
	}
	while (n > 0 && out[n - 1u] == ' ')
		n--;
	out[n] = 0;
	return out;
}
#define READS(...) (strcmp(hear("DE K7ABC/R 73", __VA_ARGS__), "DE K7ABC/R 73") == 0)

int main(void)
{
	for (unsigned wpm = 5; wpm <= 40; wpm += 5)
		for (double hz = 450; hz <= 1350; hz += 37)
			CHECK(READS(wpm, hz, 4000, 0, 0, wpm));
	// Quiet and loud, a CTCSS tone under it, the setting a little off
	CHECK(READS(20, 800, 300, 0, 0, 20));
	CHECK(READS(20, 800, 30000, 0, 0, 20));
	CHECK(READS(20, 800, 4000, 0, 2000, 20));
	CHECK(READS(18, 1000, 4000, 0, 0, 20));
	CHECK(READS(22, 1000, 4000, 0, 0, 20));
	// The speed learned from the beeps: from any setting, the callsign's end is right
	for (unsigned wpm = 7; wpm <= 35; wpm += 4)
		for (unsigned set = 5; set <= 40; set += 5) {
			const char *got = hear("DE K7ABC/R 73", wpm, 800, 4000, 0, 0, set);
			size_t n = strlen(got);
			CHECK(n >= 9 && strcmp(got + n - 9, "7ABC/R 73") == 0);
			if (n < 9 || strcmp(got + n - 9, "7ABC/R 73") != 0)
				printf("  %u wpm set %u: %s\n", wpm, set, got);
		}
	// Noise a quarter as loud as the beeps
	int good = 0;
	for (int i = 0; i < 40; i++)
		good += READS(20, 1000 - 10 * i, 4000, 700, 0, 20);
	printf("# with noise: %d of 40 whole\n", good);
	CHECK(good >= 36);

	// A minute each of noise, of voice-like sound and of a steady tone
	for (int kind = 0; kind < 3; kind++) {
		cw_tone_t t;
		struct cw_rx rx;
		cw_tone_init(&t);
		cw_rx_init(&rx, 20, -105);
		rx.learns = true;
		unsigned letters = 0, on = 0, blocks = 0;
		double ph = 0;
		for (uint32_t i = 0; i < 60u * 8000u; i++) {
			double s = i / 8000.0, v = 0;
			ph += 2 * M_PI * (120 + 30 * sin(2 * M_PI * 0.7 * s) + 12 * sin(2 * M_PI * 3.1 * s)) / 8000.0;
			if (kind == 0)
				v = 3000 * hiss();
			else if (kind == 1)	// a buzz with moving formants, in syllables
				for (int k = 1; k < 25; k++) {
					double f = 125.0 * k, f1 = 550 + 250 * sin(2 * M_PI * 1.7 * s), f2 = 1500 + 500 * sin(2 * M_PI * 1.1 * s);
					v += 2500 * (exp(-pow((f - f1) / 180, 2)) + 0.6 * exp(-pow((f - f2) / 250, 2))) *
					     sin(k * ph) * fmax(0, sin(2 * M_PI * 2.3 * s));
				}
			else
				v = 4000 * sin(2 * M_PI * 1000 * s);
			if (cw_tone_sample(&t, (int16_t)fmax(-32000, fmin(32000, v)))) {
				blocks++;
				on += t.on;
				char c = cw_rx_sample(&rx, blocks * CW_TONE_BLOCK_MS, t.on ? -50 : -150, true);
				letters += c != 0 && c != ' ';
			}
		}
		printf("# %s: %u letters in a minute, %u of %u blocks a tone\n",
		       kind == 0 ? "noise" : kind == 1 ? "voice" : "steady tone", letters, on, blocks);
		CHECK(letters <= (kind == 0 ? 3u : kind == 1 ? 12u : 0u));
	}
	printf("# cwToneTest: %d checks, %s\n", checks, failures ? "FAILED" : "PASSED");
	return failures != 0;
}
