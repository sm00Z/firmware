// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 lyra XE1POC
// Copyright (c) 2026 The sm00Z Authors
// The D-STAR receiver's bits (core/dstar/dv_stream.c): whole calls, weak ones, one entered late, noise.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dstar/dv_stream.h"
#include "dstar/dv_frame.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static struct {
	unsigned starts, late, voices, right, ends, late_headers;
	dstar_header_t header;
} got;
static const uint8_t voice[DSTAR_VOICE_BYTES] = { 0x37, 0xad, 0x7c, 0x4e, 0, 0x53, 0xdc, 0xee, 0xe9 };
static const dstar_header_t head = { .rpt2 = "DIRECT  ", .rpt1 = "DIRECT  ", .ur = "CQCQCQ  ", .my = "W1ABC   ", .suffix = "TEST" };

static void on_start(const dstar_header_t *h, void *ctx) { (void)ctx; got.starts++; if (h) got.header = *h; else got.late++; }
static void on_voice(const uint8_t *f, void *ctx) { (void)ctx; got.voices++; got.right += !memcmp(f, voice, sizeof voice); }
static void on_end(void *ctx) { (void)ctx; got.ends++; }
static void on_late(const dstar_header_t *h, void *ctx) { (void)ctx; got.late_headers++; got.header = *h; }
static const dstar_stream_ops_t ops = { on_start, on_voice, on_end, on_late };
static dstar_stream_t rx;

static double ber;
static bool invert;
static void feed(const uint8_t *data, unsigned bits)
{
	for (unsigned i = 0; i < bits; i++) {
		unsigned b = (data[i / 8] >> (i % 8)) & 1u;
		if (ber > 0 && rand() / (RAND_MAX + 1.0) < ber)
			b ^= 1u;
		dstar_stream_bit(&rx, b ^ invert);
	}
}

static void frames(unsigned from, unsigned n)
{
	uint8_t raw[DSTAR_HEADER_WITH_FCS], slow[DSTAR_SLOW_DATA_BYTES], air[DSTAR_FRAME_BYTES];
	dstar_header_pack(&head, raw);
	for (unsigned i = from; i < from + n; i++) {
		uint8_t seq = (uint8_t)(i % DSTAR_SUPERFRAME_FRAMES);
		dstar_slow_header(raw, seq, slow);
		dstar_frame_encode(air, voice, slow, seq);
		feed(air, DSTAR_FRAME_BITS);
	}
}

static void begin(void) { memset(&got, 0, sizeof got); dstar_stream_init(&rx, &ops, NULL); }
static void noise(unsigned bits) { for (unsigned i = 0; i < bits; i++) dstar_stream_bit(&rx, (unsigned)(rand() >> 7) & 1u); }

int main(void)
{
	uint8_t open[DSTAR_OPEN_BYTES];
	dstar_open_bits(&head, open);
	srand(5);
	for (int k = 0; k < 2; k++) {		// either polarity: the header at the start, every frame, one end
		invert = k != 0;
		ber = 0;
		begin();
		feed(open, DSTAR_OPEN_BITS);
		frames(0, 63);
		feed(dstar_end, DSTAR_END_BITS);
		CHECK(got.starts == 1 && got.late == 0 && got.ends == 1 && got.late_headers == 0);
		CHECK(got.right == 63 && !memcmp(got.header.my, "W1ABC   ", 8));

		begin();			// entered in the middle: no header, then who calls from the slow data
		frames(7, 21 * 4);
		CHECK(got.starts == 1 && got.late == 1 && got.late_headers == 1 && !memcmp(got.header.my, "W1ABC   ", 8));
		feed(dstar_end, DSTAR_END_BITS);
		CHECK(got.ends == 1);
	}
	invert = false;

	// 1 % of the bits wrong: 30 seconds stay one call, and its end is heard. Before, three missed syncs dropped it
	unsigned whole = 0, ended = 0;
	for (int k = 0; k < 40; k++) {
		begin();
		ber = 0;
		feed(open, DSTAR_OPEN_BITS);
		ber = 0.01;
		frames(0, 1500);
		whole += got.starts == 1 && got.ends == 0;
		feed(dstar_end, DSTAR_END_BITS);
		ended += got.ends == 1;
	}
	printf("1 %% wrong bits: %u of 40 calls stayed whole, %u of 40 ends heard\n", whole, ended);
	CHECK(whole >= 39 && ended >= 39);

	// The late header with wrong bits: a wrong call sign is never shown
	unsigned named = 0;
	for (int k = 0; k < 200; k++) {
		begin();
		ber = 0.005;
		frames((unsigned)k, 21 * 12);
		named += got.late_headers != 0;
		CHECK(got.late_headers == 0 || !memcmp(got.header.my, "W1ABC   ", 8));
	}
	printf("0.5 %% wrong bits, entered late: %u of 200 callers named\n", named);
	CHECK(named > 100);

	// An hour of noise: nothing is a call
	ber = 0;
	begin();
	noise(4800u * 3600u);
	printf("an hour of noise: %u calls\n", got.starts);
	CHECK(got.starts <= 1);

	// ... and after a call lost in noise the channel is let go within three superframes
	begin();
	feed(open, DSTAR_OPEN_BITS);
	frames(0, 21);
	noise(4 * 21 * DSTAR_FRAME_BITS);
	CHECK(got.ends == 1);
	printf("dstarStreamTest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
