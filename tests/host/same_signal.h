// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Makes weather radio alerts (SAME) as a receiver's audio, for the decoder's test and to compare decoders on the same
// signals: 16 bits, 8000 samples a second. Everything is repeatable: the random numbers come from the seed.
//
// The signal-to-noise ratio is the tones' power over the noise's power in the whole band, 0 to 4000 Hz, before the
// channel's filters. In 300 to 3000 Hz white noise has 1.7 dB less. Eb/N0 is 8.9 dB more.
#ifndef SAME_SIGNAL_H
#define SAME_SIGNAL_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { SIG_TILT_NONE, SIG_TILT_FALLING, SIG_TILT_RISING } sig_tilt_t;	// 6 dB an octave

typedef struct {
	double snr_db;		// SIG_CLEAN: no noise
	bool fm_noise;		// noise rising with the frequency, as a discriminator's, not white
	sig_tilt_t tilt;	// the whole audio's: none, de-emphasis with no pre-emphasis sent, or the reverse
	bool narrow;		// the audio is cut to 300-3000 Hz
	double clock_ppm;	// the sender's clock against ours
	double level;		// the tones' peak, 32767 is full
	double clip;		// the audio is cut at this many times the level, 0: only at full
	double dc;
	double bit_errors;	// the share of a burst's bits turned over
	unsigned drop;		// bit n: burst n is not sent (silence, with the noise)
	double phase;		// the tones' phase at the start of a bit, in turns
} sig_cfg_t;

#define SIG_CLEAN	200.0
#define SIG_DEFAULT	((sig_cfg_t){ .snr_db = SIG_CLEAN, .level = 8000 })

typedef struct {
	sig_cfg_t cfg;
	uint64_t seed;
	double spare;
	bool have_spare;
	int16_t *pcm;
	size_t n, room;
	double at;		// the sender's time not yet sampled, in samples
	double noise_was, tilt_was, tilt_in, f[4][4];
} sig_t;

static void sig_init(sig_t *s, sig_cfg_t cfg, uint64_t seed)
{
	int16_t *pcm = s->pcm;
	size_t room = s->room;
	memset(s, 0, sizeof *s);
	s->pcm = pcm;
	s->room = room;
	s->cfg = cfg;
	s->seed = seed * 0x9E3779B97F4A7C15ull + 1;
}

static void sig_free(sig_t *s)
{
	free(s->pcm);
	s->pcm = NULL;
	s->n = s->room = 0;
}

static double sig_random(sig_t *s)	// 0 to 1
{
	s->seed ^= s->seed << 13;
	s->seed ^= s->seed >> 7;
	s->seed ^= s->seed << 17;
	return (double)(s->seed >> 11) / 9007199254740992.0;
}

static double sig_gauss(sig_t *s)
{
	if (s->have_spare) {
		s->have_spare = false;
		return s->spare;
	}
	double r = sqrt(-2 * log(1 - sig_random(s))), a = 2 * M_PI * sig_random(s);
	s->spare = r * sin(a);
	s->have_spare = true;
	return r * cos(a);
}

// A second order filter of the RBJ kind, Butterworth
static double sig_biquad(double *z, double x, double hz, bool high)
{
	double w = 2 * M_PI * hz / 8000, c = cos(w), al = sin(w) * M_SQRT1_2, a0 = 1 + al;
	double b1 = high ? -(1 + c) : 1 - c, b0 = fabs(b1) / 2;
	double y = (b0 * x + z[0]) / a0;
	z[0] = b1 * x + 2 * c * y + z[1];
	z[1] = b0 * x - (1 - al) * y;
	return y;
}

// One sample of the sender's audio (1 is the tones' peak) through the channel
static void sig_put(sig_t *s, double x)
{
	const sig_cfg_t *c = &s->cfg;
	if (c->snr_db < SIG_CLEAN) {
		double g = sig_gauss(s), rms = sqrt(0.5 / pow(10, c->snr_db / 10));
		x += rms * (c->fm_noise ? (g - s->noise_was) * M_SQRT1_2 : g);
		s->noise_was = g;
	}
	if (c->narrow) {
		x = sig_biquad(s->f[0], x, 300, true);
		x = sig_biquad(s->f[1], x, 3000, false);
	}
	if (c->tilt == SIG_TILT_FALLING) {	// 1 at 1800 Hz
		s->tilt_was += 0.2 * (x - s->tilt_was);
		x = s->tilt_was * 5.6;
	} else if (c->tilt == SIG_TILT_RISING) {
		double y = (x - s->tilt_in) / 1.3;
		s->tilt_in = x;
		x = y;
	}
	if (c->clip > 0)
		x = fmax(-c->clip, fmin(c->clip, x));
	x = x * c->level + c->dc;
	x = fmax(-32768, fmin(32767, x));
	if (s->n == s->room) {
		s->room = s->room ? s->room * 2 : 65536;
		s->pcm = realloc(s->pcm, s->room * sizeof *s->pcm);
		if (!s->pcm)
			abort();
	}
	s->pcm[s->n++] = (int16_t)lrint(x);
}

static void sig_silence(sig_t *s, double seconds)
{
	for (double n = seconds * 8000; n >= 1; n--)
		sig_put(s, 0);
}

static void sig_tone(sig_t *s, double hz, double hz2, double seconds)
{
	size_t n = (size_t)(seconds * 8000);
	for (size_t k = 0; k < n; k++) {
		double t = (double)k / 8000 * (1 + s->cfg.clock_ppm / 1e6);
		double v = sin(2 * M_PI * hz * t);
		sig_put(s, hz2 > 0 ? (v + sin(2 * M_PI * hz2 * t)) / 2 : v);
	}
}

// Bytes as they are, lowest bit first. sent false: only the time they take
static void sig_bytes(sig_t *s, const uint8_t *b, size_t n, bool sent)
{
	double step = 3125.0 / 6 / 8000 * (1 + s->cfg.clock_ppm / 1e6), at = s->at;
	size_t was = (size_t)-1;
	bool one = false;
	for (; at < (double)n * 8; at += step) {
		size_t k = (size_t)at;
		if (k != was) {
			was = k;
			one = (b[k / 8] >> (k % 8)) & 1;
			if (s->cfg.bit_errors > 0 && sig_random(s) < s->cfg.bit_errors)
				one = !one;
		}
		sig_put(s, sent ? sin(2 * M_PI * ((at - (double)k) * (one ? 4 : 3) + s->cfg.phase)) : 0);
	}
	s->at = at - (double)n * 8;
}

static void sig_burst(sig_t *s, const char *text, bool sent)
{
	uint8_t b[400];
	size_t n = strlen(text);
	memset(b, 0xAB, 16);
	memcpy(b + 16, text, n);
	sig_bytes(s, b, n + 16, sent);
}

// A text three times, 1 s apart, less those the settings drop
static void sig_three(sig_t *s, const char *text)
{
	for (unsigned k = 0; k < 3; k++) {
		sig_burst(s, text, !((s->cfg.drop >> k) & 1));
		sig_silence(s, 1);
	}
}

// Something like speech: a voice with moving resonances in syllables, hissing sounds between them
static void sig_speech(sig_t *s, double seconds)
{
	size_t n = (size_t)(seconds * 8000);
	double ph = 0, f1 = 500, f2 = 1500, f3 = 2500, y[3][2] = { { 0 } }, amp = 0, goal = 0, hiss = 0, pitch = 120;
	size_t left = 0;
	for (size_t k = 0; k < n; k++) {
		if (left-- == 0) {
			left = (size_t)(400 + sig_random(s) * 1600);
			double what = sig_random(s);
			goal = what < 0.2 ? 0 : 0.3 + sig_random(s);
			hiss = what > 0.8 ? 0.6 : 0.02;
			pitch = 90 + 130 * sig_random(s);
			f1 = 250 + 550 * sig_random(s);
			f2 = 800 + 1500 * sig_random(s);
			f3 = 2200 + 900 * sig_random(s);
		}
		amp += (goal - amp) * 0.005;
		ph += pitch * (1 + 0.03 * sin((double)k * 0.004)) / 8000;
		double x = hiss * sig_gauss(s);
		if (ph >= 1) {
			ph -= 1;
			x += hiss > 0.5 ? 0 : 8;
		}
		double f[3] = { f1, f2, f3 }, out = 0;
		for (int j = 0; j < 3; j++) {
			double r = 0.97, v = x + 2 * r * cos(2 * M_PI * f[j] / 8000) * y[j][0] - r * r * y[j][1];
			y[j][1] = y[j][0];
			y[j][0] = v;
			out += v / (j + 1);
		}
		sig_put(s, amp * out * 0.05);
	}
}

// Chords and runs, with harmonics
static void sig_music(sig_t *s, double seconds)
{
	size_t n = (size_t)(seconds * 8000), left = 0;
	double f[4] = { 0 }, ph[4] = { 0 }, env = 0;
	for (size_t k = 0; k < n; k++) {
		if (left-- == 0) {
			left = (size_t)(500 + sig_random(s) * 3500);
			for (int j = 0; j < 4; j++)
				f[j] = 110 * pow(2, floor(sig_random(s) * 48) / 12);
			env = 1;
		}
		env *= 0.9998;
		double v = 0;
		for (int j = 0; j < 4; j++) {
			ph[j] += f[j] / 8000;
			v += sin(2 * M_PI * ph[j]) + 0.4 * sin(4 * M_PI * ph[j]) + 0.2 * sin(6 * M_PI * ph[j]);
		}
		sig_put(s, v * env * 0.25);
	}
}

#endif
