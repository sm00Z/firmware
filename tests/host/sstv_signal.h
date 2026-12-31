// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures as a sender makes them and an FM radio gives them, for the tests of core/sstv: every format of sstv_rx.h, the sound at
// 48 kHz, FM with its emphasis, noise at the receiver, a narrow channel, the discriminator, 8 kHz sound
#ifndef SSTV_SIGNAL_H
#define SSTV_SIGNAL_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "sstv/sstv_rx.h"

#define TX_FS	48000.0
typedef struct {
	uint8_t rgb[256][320][3];
} tx_image_t;
typedef struct {		// what the radio path does
	double cnr_db;		// carrier to noise in 15 kHz; 99 none
	double dev;		// peak deviation, Hz (3000 at first)
	double shift;		// Hz the carrier is off
	double clock;		// the sender's clock, 1 as it should be
	double level;		// of the sound, 8 kHz side, peak
	int flat;		// no emphasis
	double ctcss;		// Hz of a tone under it, 0 none
	double gap_at, gap_s;	// the carrier gone for so long, s from the start
	double tone_off;	// Hz all tones are off
} tx_path_t;
#define TX_PATH	((tx_path_t){ .cnr_db = 99, .dev = 3000, .clock = 1, .level = 6000 })

typedef struct {
	double *s;
	size_t n, max;
	double phase, left, off;
} tx_sound_t;

static void tx_tone(tx_sound_t *o, double hz, double seconds)
{
	o->left += seconds * TX_FS;
	while (o->left >= 1.0) {
		if (o->n == o->max)
			o->s = realloc(o->s, (o->max = o->max * 2 + 1000000) * sizeof *o->s);
		o->phase += 2 * M_PI * (hz + o->off) / TX_FS;
		o->s[o->n++] = sin(o->phase);
		o->left -= 1.0;
	}
}

static double tx_level(double v) { return 1500.0 + 800.0 * (v < 0 ? 0 : v > 255 ? 255 : v) / 255.0; }

static void tx_code(tx_sound_t *o, uint8_t code, bool bad)
{
	int parity = bad;
	tx_tone(o, 1900, .3);
	tx_tone(o, 1200, .01);
	tx_tone(o, 1900, .3);
	tx_tone(o, 1200, .03);
	for (int b = 0; b < 7; b++) {
		parity ^= code >> b & 1;
		tx_tone(o, code >> b & 1 ? 1100 : 1300, .03);
	}
	tx_tone(o, parity ? 1100 : 1300, .03);
	tx_tone(o, 1200, .03);
}

// YCbCr as the PD and Robot formats send it
static double tx_y(const uint8_t *p) { return 16 + (65.738 * p[0] + 129.057 * p[1] + 25.064 * p[2]) / 256; }
static double tx_cr(const uint8_t *p) { return 128 + (112.439 * p[0] - 94.154 * p[1] - 18.285 * p[2]) / 256; }
static double tx_cb(const uint8_t *p) { return 128 + (-37.945 * p[0] - 74.494 * p[1] + 112.439 * p[2]) / 256; }

static const uint8_t tx_codes[SSTV_MODES] = { 99, 95, 96, 8, 12, 44, 40, 60, 56, 76 };

// The picture's lines from..to, with the code before it when from is 0. The formats' own numbers, written down a second time
static void tx_picture(tx_sound_t *o, const tx_image_t *im, uint8_t mode, int from, int to)
{
	static const double pd[3] = { .17024, .1216, .18304 };
	int rows = sstv_mode_rows(mode);
#define P(y, x) im->rgb[(y) < rows ? (y) : rows - 1][x]
	if (from == 0)
		tx_code(o, tx_codes[mode], false);
	if (mode <= SSTV_PD180) {
		int big = mode != SSTV_PD90, w = big ? 640 : 320;
		double dot = pd[mode] / w;
		int lines = big ? rows : rows / 2;
		for (int l = from; l < lines && l < to; l++) {
			int a = big ? l : 2 * l, b = big ? l : 2 * l + 1;
			tx_tone(o, 1200, .02);
			tx_tone(o, 1500, .00208);
			for (int x = 0; x < w; x++)
				tx_tone(o, tx_level(tx_y(P(a, big ? x / 2 : x))), dot);
			for (int x = 0; x < w; x++)
				tx_tone(o, tx_level((tx_cr(P(a, big ? x / 2 : x)) + tx_cr(P(b, big ? x / 2 : x))) / 2), dot);
			for (int x = 0; x < w; x++)
				tx_tone(o, tx_level((tx_cb(P(a, big ? x / 2 : x)) + tx_cb(P(b, big ? x / 2 : x))) / 2), dot);
			for (int x = 0; x < w; x++)
				tx_tone(o, tx_level(tx_y(P(b, big ? x / 2 : x))), dot);
		}
	} else if (mode == SSTV_ROBOT36 || mode == SSTV_ROBOT72) {
		for (int l = from; l < rows && l < to; l++) {
			tx_tone(o, 1200, .009);
			tx_tone(o, 1500, .003);
			for (int x = 0; x < 320; x++)
				tx_tone(o, tx_level(tx_y(P(l, x))), (mode == SSTV_ROBOT36 ? .088 : .138) / 320);
			int e = l & ~1;
			for (int half = 0; half < (mode == SSTV_ROBOT36 ? 1 : 2); half++) {
				bool blue = mode == SSTV_ROBOT36 ? l & 1 : half == 1;
				tx_tone(o, blue ? 2300 : 1500, .0045);
				tx_tone(o, mode == SSTV_ROBOT36 ? 1900 : 1500, .0015);
				for (int x = 0; x < 160; x++) {
					double v = 0;
					for (int k = 0; k < 4; k++) {
						const uint8_t *p = mode == SSTV_ROBOT36 ? P(e + k / 2, 2 * x + k % 2) : P(l, 2 * x + k % 2);
						v += (blue ? tx_cb(p) : tx_cr(p)) / 4;
					}
					tx_tone(o, tx_level(v), (mode == SSTV_ROBOT36 ? .044 : .069) / 160);
				}
			}
		}
	} else if (mode == SSTV_MARTIN1 || mode == SSTV_MARTIN2) {
		double len = mode == SSTV_MARTIN1 ? .146432 : .073216;
		for (int l = from; l < rows && l < to; l++) {
			tx_tone(o, 1200, .004862);
			tx_tone(o, 1500, .000572);
			for (int c = 0; c < 3; c++) {
				for (int x = 0; x < 320; x++)
					tx_tone(o, tx_level(P(l, x)[c == 0 ? 1 : c == 1 ? 2 : 0]), len / 320);
				tx_tone(o, 1500, .000572);
			}
		}
	} else {
		double len = mode == SSTV_SCOTTIE1 ? .13824 : mode == SSTV_SCOTTIE2 ? .088064 : .3456;
		if (from == 0)
			tx_tone(o, 1200, .009);
		for (int l = from; l < rows && l < to; l++) {
			for (int c = 0; c < 3; c++) {
				if (c == 2)
					tx_tone(o, 1200, .009);
				tx_tone(o, 1500, .0015);
				for (int x = 0; x < 320; x++)
					tx_tone(o, tx_level(P(l, x)[c == 0 ? 1 : c == 1 ? 2 : 0]), len / 320);
			}
		}
	}
#undef P
}

static uint32_t tx_seed = 1;
static double tx_gauss(void)
{
	double s = 0;
	for (int i = 0; i < 12; i++) {
		tx_seed = tx_seed * 1664525u + 1013904223u;
		s += tx_seed / 4294967296.0;
	}
	return s - 6;
}

// A low pass, windowed
static void tx_lowpass(double *h, int n, double hz)
{
	double sum = 0;
	for (int i = 0; i < n; i++) {
		double k = i - (n - 1) / 2.0, x = 2 * M_PI * hz / TX_FS * k;
		h[i] = (k == 0 ? 1 : sin(x) / x) * (.54 + .46 * cos(2 * M_PI * k / (n - 1)));
		sum += h[i];
	}
	for (int i = 0; i < n; i++)
		h[i] /= sum;
}

// The sound through the air, 8 kHz. Returns the samples; the caller frees
static int16_t *tx_air(const tx_sound_t *o, const tx_path_t *p, size_t *count)
{
	enum { N = 41 };
	double chan[N], voice[N], zi[N] = { 0 }, zq[N] = { 0 }, au[N] = { 0 }, ph = 0, was = 0, de = 0, li = 1, lq = 0, pre = 0;
	tx_lowpass(chan, N, 7000);
	tx_lowpass(voice, N, 3300);
	double noise = p->cnr_db > 90 ? 0 : sqrt(pow(10, -p->cnr_db / 10) / 2 * TX_FS / 15000);
	double step = TX_FS * p->clock / 8000.0, next = 0;
	int16_t *out = malloc((size_t)(o->n / step + 10) * sizeof *out);
	size_t n = 0;
	const double a = exp(-2 * M_PI * 300 / TX_FS);		// 6 dB an octave from 300 Hz
	double loud = p->flat ? 1 : 1 / 7.0, pr = 0;
	for (size_t i = 0; i < o->n; i++) {
		double x = o->s[i];
		if (!p->flat) {
			double y = (x - a * pr) / (1 - a);
			pr = x;
			x = y;
		}
		(void)pre;
		(void)was;
		x *= loud;
		x = x > 1 ? 1 : x < -1 ? -1 : x;
		if (p->ctcss > 0)
			x = x * .85 + .15 * sin(2 * M_PI * p->ctcss * (double)i / TX_FS);
		ph += 2 * M_PI * (p->dev * x + p->shift) / TX_FS;
		bool gone = p->gap_s > 0 && (double)i / TX_FS >= p->gap_at && (double)i / TX_FS < p->gap_at + p->gap_s;
		double c = gone ? 0 : 1, ns = gone && noise == 0 ? .3 : noise;
		memmove(zi + 1, zi, sizeof zi - sizeof zi[0]);
		memmove(zq + 1, zq, sizeof zq - sizeof zq[0]);
		zi[0] = c * cos(ph) + (ns > 0 ? ns * tx_gauss() : 0);
		zq[0] = c * sin(ph) + (ns > 0 ? ns * tx_gauss() : 0);
		double fi = 0, fq = 0;
		for (int k = 0; k < N; k++) {
			fi += chan[k] * zi[k];
			fq += chan[k] * zq[k];
		}
		double d = atan2(fq * li - fi * lq, fi * li + fq * lq) * TX_FS / (2 * M_PI) / 3000;
		li = fi;
		lq = fq;
		if (!p->flat) {
			de = a * de + (1 - a) * d;
			d = de * 7;
		}
		memmove(au + 1, au, sizeof au - sizeof au[0]);
		au[0] = d;
		if ((double)i >= next) {
			double v = 0;
			for (int k = 0; k < N; k++)
				v += voice[k] * au[k];
			v *= p->level * 3000 / p->dev;
			out[n++] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
			next += step;
		}
	}
	*count = n;
	return out;
}
#endif
