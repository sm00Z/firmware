// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A real P25 control channel, recorded with a USB receiver (rtl_sdr: 8 bit I and Q): prints every message with its time, found
// by the firmware's own receiver, and writes the channel as samples for the emulated radio (emu.c, Hz:file).
//
//   air recording.iq|/dev/stdin rate offset [samples.s16 [from seconds]]
//
// rate: samples a second, a multiple of 48000. offset: the channel's Hz above the frequency the receiver was tuned to; the
// summary says how far off that was. Recordings of real systems never go into the project.
#include <complex.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "air/air_framer.h"
#include "air/air_softmodem.h"
#include "air/air_syms.h"
#include "p25/p25.h"
#include "p25/p25_tsbk.h"

enum { OUT = 48000, HALF = 24, BLOCK = 1 << 18, SLOW = 6, SLOW_TAPS = 121 };

static double now;
static unsigned blocks[64][4], packets[64][4], bad_blocks, bad_packets, other_packets, nacs[4096];
static const char *const makers[] = { "standard", "MFID 90", "MFID A4", "other MFID" };

static int maker(uint8_t mfid) { return mfid == 0 ? 0 : mfid == 0x90 ? 1 : mfid == 0xA4 ? 2 : 3; }

static void hex(const uint8_t *b, int n)
{
	for (int i = 0; i < n; i++)
		printf("%02X", b[i]);
}

static bool read_block(const p25_rx_unit_t *u, int k, uint8_t *b)
{
	return p25_block_raw(u->air, k, b) >= 0 && p25_tsbk_crc(b) == (uint16_t)(b[10] << 8 | b[11]);
}

static void unit(const p25_rx_unit_t *u, void *ctx)
{
	uint8_t b[12], d[12];

	(void)ctx;
	nacs[u->nac & 4095]++;
	if (u->duid == P25_DUID_TSDU) {
		for (int k = 0; k < 3 && u->nsyms >= p25_blocks_syms(k + 1); k++) {
			if (!read_block(u, k, b)) {
				bad_blocks++;
				continue;
			}
			blocks[b[0] & 63][maker(b[1])]++;
			printf("%.3f block %02X %02X ", now, b[0] & 63, b[1]);
			hex(b, 10);
			puts("");
			if (b[0] & P25_TSBK_LB)
				break;
		}
	} else if (u->duid == P25_DUID_PDU) {
		p25_mbt_t h;

		if (!read_block(u, 0, b)) {
			bad_packets++;
			return;
		}
		if (!p25_mbt_parse(b, &h)) {
			other_packets++;
			return;
		}
		bool ok = h.blocks == 1 && u->nsyms >= p25_blocks_syms(2) && p25_block_raw(u->air, 1, d) >= 0 && p25_packet_crc_ok(d, 8);

		bad_packets += h.blocks == 1 && !ok;
		packets[h.opcode][maker(h.mfid)]++;
		printf("%.3f packet %02X %02X ", now, h.opcode, h.mfid);
		hex(b, 10);
		if (ok) {
			printf(" ");
			hex(d, 8);
		}
		if (ok && h.opcode == P25_OP_GRP_V_GRANT && h.mfid == 0)
			printf(" grant: channel %02X%02X group %u radio %u", d[2], d[3], d[6] << 8 | d[7], b[3] << 16 | b[4] << 8 | b[5]);
		puts("");
	}
}

static void lost(void *ctx) { (void)ctx; }
static void chunk(const air_chunk_t *c, void *ctx) { air_framer_rx(ctx, c); }

// A low pass, its gain 1
static void low_pass(double *h, int n, double cut)
{
	double s = 0;

	for (int i = 0; i < n; i++) {
		double x = i - (n - 1) / 2.0;

		h[i] = (x ? sin(M_PI * 2 * cut * x) / (M_PI * x) : 2 * cut) * (.42 + .5 * cos(2 * M_PI * x / n) + .08 * cos(4 * M_PI * x / n));
		s += h[i];
	}
	for (int i = 0; i < n; i++)
		h[i] /= s;
}

static int16_t clip(double x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : (int16_t)lrint(x); }

int main(int ac, char **av)
{
	if (ac < 4)
		return 2;
	double rate = atof(av[2]), offset = atof(av[3]), from = ac > 5 ? atof(av[5]) : 0;
	int step = (int)(rate / OUT + .5), taps = 12 * step + 1;

	if (step < 1 || fabs(step * (double)OUT - rate) > 1) {
		fprintf(stderr, "the rate must be a multiple of %d\n", OUT);
		return 2;
	}
	FILE *f = fopen(av[1], "rb"), *o = ac > 4 ? fopen(av[4], "wb") : NULL;

	if (!f || (ac > 4 && !o))
		return 1;
	double *wide = malloc(taps * sizeof *wide), narrow[2 * HALF + 1], slow[SLOW_TAPS];
	float *h = malloc(taps * sizeof *h);

	low_pass(wide, taps, 7000 / rate);
	for (int i = 0; i < taps; i++)
		h[i] = (float)wide[i];
	low_pass(narrow, 2 * HALF + 1, 3400.0 / OUT);
	low_pass(slow, SLOW_TAPS, 3600.0 / OUT);

	static air_softmodem_t modem;
	static air_framer_t framer;
	static p25_rx_t rx;
	static uint8_t hard[P25_UNIT_BYTES_MAX * 2], raw[2 * BLOCK];
	static int8_t soft[P25_UNIT_SYMS_MAX];

	p25_rx_init(&rx, P25_NAC_ANY, unit, lost, NULL);
	rx.trunk = true;
	air_framer_init(&framer, &p25_air_mode, &rx, hard, soft, P25_UNIT_SYMS_MAX);
	if (!air_softmodem_rx_open(&modem, &p25_air_mode.profile, OUT, 2000, 0, chunk, &framer))
		return 3;
	float *re = calloc(taps + BLOCK, sizeof *re), *im = calloc(taps + BLOCK, sizeof *im);
	double turn = -2 * M_PI * offset / rate, phase = 0, power = 0, middle = 0, hz[2 * HALF + 1] = { 0 }, last[SLOW_TAPS] = { 0 };
	float complex before = 1;
	int at = 0, lat = 0, n = 0;
	size_t got, skip = 0;
	long count = 0;
	int16_t s[240];

	while ((got = fread(raw, 2, BLOCK, f)) > 0) {
		for (size_t i = 0; i < got; i++) {
			float x = raw[2 * i] - 127.4f, y = raw[2 * i + 1] - 127.4f, c = cosf((float)phase), z = sinf((float)phase);

			re[taps - 1 + i] = x * c - y * z;
			im[taps - 1 + i] = x * z + y * c;
			phase = remainder(phase + turn, 2 * M_PI);
		}
		size_t i = skip;

		for (; i < got; i += step) {
			float p = 0, q = 0;

			for (int k = 0; k < taps; k++) {
				p += h[k] * re[i + k];
				q += h[k] * im[i + k];
			}
			float complex c = p + I * q;
			double t = 0;

			power += p * p + q * q;
			hz[at] = cargf(c * conjf(before)) * OUT / 2 / M_PI;
			before = c;
			at = (at + 1) % (2 * HALF + 1);
			for (int k = 0; k <= 2 * HALF; k++)
				t += narrow[k] * hz[(at + k) % (2 * HALF + 1)];
			middle += t;
			s[n++] = clip(2 * t);
			last[lat] = 2 * t;
			lat = (lat + 1) % SLOW_TAPS;
			now = ++count / (double)OUT;
			if (o && count % SLOW == 0 && now >= from) {	// what the RF chip gives: 8000 samples a second
				double y = 0;

				for (int k = 0; k < SLOW_TAPS; k++)
					y += slow[k] * last[(lat + k) % SLOW_TAPS];
				int16_t w = clip(.95 * y);

				fwrite(&w, 2, 1, o);
			}
			if (n == 240) {
				air_softmodem_rx(&modem, s, n, (uint32_t)((count - n) * 1e6 / OUT));
				n = 0;
			}
		}
		skip = i - got;
		memmove(re, re + got, (taps - 1) * sizeof *re);
		memmove(im, im + got, (taps - 1) * sizeof *im);
	}
	if (!count || (o && fclose(o)))
		return 1;
	fprintf(stderr, "%.1f s, level %.1f dB, %+.0f Hz off, damaged: %u blocks, %u packets; other packets %u\n", now,
		10 * log10(power / count + 1e-9), middle / count, bad_blocks, bad_packets, other_packets);
	for (int i = 0; i < 4096; i++)
		if (nacs[i] > 5)
			fprintf(stderr, "NAC %03X: %u units\n", i, nacs[i]);
	for (int k = 0; k < 4; k++)
		for (int i = 0; i < 64; i++) {
			if (blocks[i][k])
				fprintf(stderr, "  block %02X %s: %u\n", i, makers[k], blocks[i][k]);
			if (packets[i][k])
				fprintf(stderr, "  packet %02X %s: %u\n", i, makers[k], packets[i][k]);
		}
	return 0;
}
