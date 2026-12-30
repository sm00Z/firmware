// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 lyra XE1POC
// Copyright (c) 2026 The sm00Z Authors (changes)
// Made-up AIS bursts as the FM discriminator gives them at 32 kHz, clean or through a noisy channel. The modulator and
// the channel are from lyra XE1POC's DM32-nxdn-p25, experimental/ais/test_ais_rx.c
#ifndef AIS_SIGNAL_H
#define AIS_SIGNAL_H

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ais/ais_rx.h"

#define ATX_OS	30		// modulator steps a bit: 288 kHz, 9 for each receiver sample
static uint8_t atx_bits[2048], atx_levels[2048];
static unsigned atx_n;
static void atx_put(unsigned b) { assert(atx_n < sizeof atx_bits); atx_bits[atx_n++] = b & 1u; }

static void atx_field(uint8_t *f, unsigned at, unsigned n, int32_t v)
{
	for (unsigned i = 0; i < n; i++)
		if ((uint32_t)v >> (n - 1u - i) & 1u)
			f[(at + i) / 8u] |= (uint8_t)(0x80u >> (at + i) % 8u);
}
static void atx_text(uint8_t *f, unsigned at, unsigned n, const char *s)
{
	for (unsigned i = 0; i < n; i++)
		atx_field(f, at + 6u * i, 6, *s ? *s++ & 63 : 0);
}

// A ship's position report (21 bytes) and its name and voyage (53 bytes); a small boat's name (21 bytes)
static void atx_position(uint8_t f[21], uint32_t mmsi, unsigned status, unsigned speed, int32_t lat_e7, int32_t lon_e7, unsigned course)
{
	memset(f, 0, 21);
	atx_field(f, 0, 6, 1); atx_field(f, 8, 30, (int32_t)mmsi); atx_field(f, 38, 4, (int32_t)status); atx_field(f, 50, 10, (int32_t)speed);
	atx_field(f, 61, 28, (int32_t)((int64_t)lon_e7 * 3 / 50)); atx_field(f, 89, 27, (int32_t)((int64_t)lat_e7 * 3 / 50));
	atx_field(f, 116, 12, (int32_t)course); atx_field(f, 128, 9, 511);
}
static void atx_voyage(uint8_t f[53], uint32_t mmsi, const char *call, const char *name, unsigned type, const char *dest)
{
	memset(f, 0, 53);
	atx_field(f, 0, 6, 5); atx_field(f, 8, 30, (int32_t)mmsi); atx_text(f, 70, 7, call); atx_text(f, 112, 20, name);
	atx_field(f, 232, 8, (int32_t)type); atx_text(f, 302, 20, dest);
}
static __attribute__((unused)) void atx_small(uint8_t f[21], uint32_t mmsi, const char *name)
{
	memset(f, 0, 21);
	atx_field(f, 0, 6, 24); atx_field(f, 8, 30, (int32_t)mmsi); atx_text(f, 40, 20, name);
}

// The burst's levels: training, flag, the message with its FCS and stuffing, flag; a change for each 0
static void atx_burst(const uint8_t *msg, unsigned len, unsigned damage)
{
	uint8_t d[64];
	memcpy(d, msg, len);
	uint16_t fcs = (uint16_t)~ais_fcs(msg, len);
	d[len] = (uint8_t)fcs;
	d[len + 1] = (uint8_t)(fcs >> 8);
	if (damage)
		d[5] ^= (uint8_t)damage;
	atx_n = 0;
	for (unsigned i = 0; i < 24; i++) atx_put(i);
	for (unsigned i = 0; i < 8; i++) atx_put(0x7eu >> i);
	unsigned ones = 0;
	for (unsigned i = 0; i < 8u * (len + 2u); i++) {
		unsigned b = d[i / 8u] >> i % 8u & 1u;
		atx_put(b);
		ones = b ? ones + 1u : 0;
		if (ones == 5u) {
			atx_put(0);
			ones = 0;
		}
	}
	for (unsigned i = 0; i < 8; i++) atx_put(0x7eu >> i);
	for (unsigned i = 0; i < 4; i++) atx_put(0);
	unsigned l = 0;
	for (unsigned i = 0; i < atx_n; i++)
		atx_levels[i] = (uint8_t)(l ^= !atx_bits[i]);
}

static const double *atx_pulse(void)
{
	static double g[ATX_OS * 3 + 1];
	if (g[0] == 0) {
		double sum = 0, s = sqrt(log(2)) / (2 * M_PI * 0.4);
		for (int i = 0; i <= ATX_OS * 3; i++) {
			double t = (i - ATX_OS * 1.5) / ATX_OS;
			sum += g[i] = exp(-t * t / (2 * s * s));
		}
		for (int i = 0; i <= ATX_OS * 3; i++) g[i] /= sum;
	}
	return g;
}
// The modulator's frequency at step k of the burst, -1 to 1
static double atx_at(int k)
{
	const double *g = atx_pulse();
	double f = 0;
	if (k < 0 || k >= (int)atx_n * ATX_OS)
		return 0;
	for (int i = 0; i <= ATX_OS * 3; i++) {
		int b = k - i + ATX_OS * 3 / 2;
		b = b < 0 ? 0 : b / ATX_OS;
		f += g[i] * (atx_levels[b < (int)atx_n ? b : (int)atx_n - 1] ? 1 : -1);
	}
	return f;
}

// The burst as a clean signal gives it, silence around it. The samples written
static inline size_t atx_clean(int16_t *pcm, size_t max)
{
	size_t n = 0;
	for (int k = -20 * ATX_OS; k < (int)(atx_n + 20u) * ATX_OS && n < max; k += ATX_OS * 3 / 10)
		pcm[n++] = (int16_t)(3840 * atx_at(k));
	return n;
}
static inline size_t atx_message(const uint8_t *msg, unsigned len, int16_t *pcm, size_t max)
{
	atx_burst(msg, len, 0);
	return atx_clean(pcm, max);
}

static inline double atx_gauss(void)
{
	double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = rand() / (double)RAND_MAX;
	return sqrt(-2 * log(u)) * cos(2 * M_PI * v);
}

// The burst after and before noise alone, into each(). cn: carrier to noise in 25 kHz, dB; offset in Hz; sign: the
// discriminator's; shift: steps before it
static inline void atx_noisy(double cn, double offset, int sign, unsigned shift, void (*each)(void *ctx, int x), void *ctx)
{
	enum { TAPS = 91 };
	static double h[TAPS], ring[TAPS][2];
	if (h[0] == 0) {
		double sum = 0;
		for (int i = 0; i < TAPS; i++) {	// the channel filter: 8.5 kHz each side
			double t = i - (TAPS - 1) / 2.0, w = 2 * 8500.0 / (9600 * ATX_OS);
			sum += h[i] = (t == 0 ? w : sin(M_PI * w * t) / (M_PI * t)) * (0.54 + 0.46 * cos(2 * M_PI * t / (TAPS - 1)));
		}
		for (int i = 0; i < TAPS; i++) h[i] /= sum;
	}
	double noise = sqrt(0.5 * pow(10, -cn / 10) * (9600.0 * ATX_OS / 25000.0)), phase = 0, li = 1, lq = 0;
	int lead = 60 * ATX_OS + (int)shift, total = lead + (int)(atx_n + 60u) * ATX_OS;
	for (int t = 0; t < total; t++) {
		int k = t - lead;
		bool on = k >= 0 && k < (int)atx_n * ATX_OS;
		phase += 2 * M_PI * (2400 * atx_at(k) + offset) / (9600.0 * ATX_OS);
		ring[t % TAPS][0] = (on ? cos(phase) : 0) + noise * atx_gauss();
		ring[t % TAPS][1] = (on ? sin(phase) : 0) + noise * atx_gauss();
		if (t % (ATX_OS * 3 / 10))
			continue;
		double i0 = 0, q0 = 0;
		for (int i = 0; i < TAPS; i++) {
			const double *z = ring[((t - i) % TAPS + TAPS) % TAPS];
			i0 += h[i] * z[0];
			q0 += h[i] * z[1];
		}
		double d = atan2(q0 * li - i0 * lq, i0 * li + q0 * lq) * AIS_RATE / (2 * M_PI);	// Hz
		li = i0; lq = q0;
		double x = sign * d * 1.6;
		each(ctx, (int)(x > 32767 ? 32767 : x < -32768 ? -32768 : x));
	}
}

#endif
