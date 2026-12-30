// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The channel model of the soft modem's tests (airSoftmodemTest.c, ysfSignalTest.c): symbols through a mode's transmit
// pulse to a deviation waveform, a band-limited tap sampled at its own rate and phase, with an offset and noise.
// A test includes it once
#ifndef AIR_MODEL_H
#define AIR_MODEL_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "air/air_softmodem.h"
#include "air/air_syms.h"

static uint32_t rng_state = 0xC0FFEE;
static uint32_t rng(void)
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

static double gauss(void)
{
	double u = (rng() % 1000000 + 1) / 1000001.0, v = (rng() % 1000000) / 1000000.0;

	return sqrt(-2 * log(u)) * cos(2 * M_PI * v);
}

static void fill(uint8_t *p, size_t n)
{
	while (n--)
		*p++ = (uint8_t)rng();
}

// ── The channel model, at 240 kHz ──
#define FS		240000
#define SPAN		8			// symbols of pulse each side
#define SYMS_MAX	24000
#define WAVE_MAX	(SYMS_MAX * 100 + 4000)
#define LEAD		2000			// model samples before symbol 0
#define LPF_HALF	120

static double wave[WAVE_MAX];			// deviation, Hz
static uint32_t wave_n;
static uint8_t air[SYMS_MAX];			// one dibit per byte
static uint32_t air_n;
static double lpf[2 * LPF_HALF + 1];
static int16_t tap[WAVE_MAX / 5];
static uint32_t tap_n;

// The transmit pulse for one symbol level, osr model samples per symbol, DC gain 1 (a run of one symbol sits at
// its nominal deviation)
static void make_pulse(double *h, int osr, uint8_t shape, double alpha)
{
	int n = 2 * SPAN * osr + 1;
	double rate = (double)FS / osr, sum = 0;

	for (int i = 0; i < n; i++) {
		double t = (double)(i - SPAN * osr) / FS, v = 0;

		if (shape == AIR_SHAPE_C4FM) {
			// TIA-102.BAAA-A 9.3: the raised cosine H(f) times the shaper P(f) = (pi f T) / sin(pi f T)
			double f1 = rate * (1 - alpha) / 2, f2 = rate * (1 + alpha) / 2;

			for (double f = 2.5; f < f2; f += 5) {
				double hf = f < f1 ? 1 : 0.5 + 0.5 * cos(M_PI * (f - f1) / (f2 - f1));
				double x = M_PI * f / rate;

				v += hf * x / sin(x) * cos(2 * M_PI * f * t);
			}
		} else if (shape == AIR_SHAPE_RRC) {
			double x = t * rate;

			if (fabs(x) < 1e-9)
				v = 1 - alpha + 4 * alpha / M_PI;
			else if (fabs(fabs(4 * alpha * x) - 1) < 1e-6)
				v = alpha / sqrt(2) * ((1 + 2 / M_PI) * sin(M_PI / (4 * alpha)) + (1 - 2 / M_PI) * cos(M_PI / (4 * alpha)));
			else
				v = (sin(M_PI * x * (1 - alpha)) + 4 * alpha * x * cos(M_PI * x * (1 + alpha))) /
				    (M_PI * x * (1 - (4 * alpha * x) * (4 * alpha * x)));
		} else {
			v = abs(i - SPAN * osr) * 2 < osr ? 1 : 0;	// a square pulse
		}
		h[i] = v;
		sum += v;
	}
	for (int i = 0; i < n; i++)
		h[i] *= osr / sum;
}

// air[] to wave[]: the symbol clock ppm fast
static void modulate(const air_profile_t *p, double ppm)
{
	static double h[2 * SPAN * 100 + 1];
	int osr = FS / p->sym_rate;

	make_pulse(h, osr, p->shape, p->shape_param / 100.0);
	wave_n = LEAD + air_n * (uint32_t)osr + LEAD;
	memset(wave, 0, wave_n * sizeof(double));
	for (uint32_t k = 0; k < air_n; k++) {
		long at = LEAD + lround(k * osr / (1 + ppm * 1e-6)) - SPAN * osr;
		double lv = air_sym_level(air[k]) * (p->dev_outer_hz / 3.0);

		for (int i = 0; i <= 2 * SPAN * osr; i++)
			if (at + i >= 0 && at + i < (long)wave_n)
				wave[at + i] += lv * h[i];
	}
}

// The model sample of symbol k's center
static double sym_at(const air_profile_t *p, uint32_t k)
{
	return LEAD + (double)k * (FS / p->sym_rate);
}

// wave[] through the tap: its low-pass (hi_hz), sampled at rate from model sample phase on, counts_per_khz, an
// offset in counts and noise (sigma, counts)
static void sample_tap(uint32_t rate, uint32_t phase, double hi_hz, double counts_per_khz, double off, double sigma)
{
	uint32_t dec = FS / rate;
	double sum = 0;

	for (int i = -LPF_HALF; i <= LPF_HALF; i++) {
		double x = 2 * M_PI * hi_hz / FS * i, w = 0.54 + 0.46 * cos(M_PI * i / LPF_HALF);

		lpf[i + LPF_HALF] = (i ? sin(x) / x : 1) * w;
		sum += lpf[i + LPF_HALF];
	}
	tap_n = 0;
	for (uint32_t j = phase + LPF_HALF; j + LPF_HALF < wave_n; j += dec) {
		double v = 0;

		for (int i = -LPF_HALF; i <= LPF_HALF; i++)
			v += wave[j + (uint32_t)i] * lpf[i + LPF_HALF];
		v = v / sum / 1000 * counts_per_khz + off + sigma * gauss();
		tap[tap_n++] = (int16_t)lround(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
}
#endif
