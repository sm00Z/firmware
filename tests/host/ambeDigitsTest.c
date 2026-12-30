// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Touch tones in AMBE+2 voice frames (core/dtmf/ambe_digits.h): every digit through the frame's own error correction,
// strings, damaged and lost frames, and that nothing else is one: voice, the other tones, frames made of errors
#include <stdio.h>
#include <string.h>

#include "dmr/ambe/ambeFec.h"
#include "dtmf/ambe_digits.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t seed = 0x5EED1234;
static uint32_t rng(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

// TIA-102.BABA-1 7.2: the frame of a tone, its level in bits 6-11 and 44, its number four times
static void tone_bits(uint8_t *b, uint8_t id, uint8_t level)
{
	uint64_t v = 63;				// bits 0-5
	v = v << 6 | (level >> 1);			// 6-11
	v = v << 8 | id;				// 12-19
	v = v << 8 | id;				// 20-27
	v = v << 8 | id;				// 28-35
	v = v << 8 | id;				// 36-43
	v = v << 1 | (level & 1u);			// 44
	v = v << 4;					// 45-48
	for (int i = 0; i < 49; i++)
		b[i] = (uint8_t)(v >> (48 - i) & 1);
}

static ambe_digits_t d;
static char got[64][AMBE_DIGITS_MAX + 1];
static int n_got;

static void frame(const uint8_t *bits)
{
	if (ambe_digits_frame(&d, bits)) {
		if (n_got < 64)
			strcpy(got[n_got], d.str);
		n_got++;
		ambe_digits_reset(&d);
	}
}

// Through the air: the frame's codes, `errors` wrong bits of its 72
static void air(const uint8_t *bits, int errors)
{
	uint8_t f[AMBE_FRAME_BYTES], out[AMBE_PARAM_BITS];
	ambe_fec_result_t r;
	ambeFecEncode(bits, f);
	for (int i = 0; i < errors; i++) {
		uint32_t at = rng() % 72;
		f[at / 8] ^= (uint8_t)(1u << (at % 8));
	}
	ambeFecDecode(f, out, &r);
	frame(r.c0_failed ? NULL : out);
}

static void voice_bits(uint8_t *b)
{
	for (int i = 0; i < 49; i++)
		b[i] = (uint8_t)(rng() & 1);
	b[rng() % 6] = 0;	// a voice frame's pitch never has all six
}

static const char order[] = "0123456789ABCD*#";
static void dial(const char *s, int on, int off, int errors)
{
	uint8_t b[49];
	for (; *s; s++) {
		tone_bits(b, (uint8_t)(128 + (strchr(order, *s) - order)), 90);
		for (int i = 0; i < on; i++)
			air(b, errors);
		for (int i = 0; i < off; i++) {
			voice_bits(b);
			air(b, errors);
		}
	}
}

static void speech(int frames)
{
	uint8_t b[49];
	for (int i = 0; i < frames; i++) {
		voice_bits(b);
		air(b, 0);
	}
}

static void fresh(void)
{
	ambe_digits_reset(&d);
	n_got = 0;
}

int main(void)
{
	uint8_t b[49];
	for (int id = 0; id < 256; id++) {
		tone_bits(b, (uint8_t)id, (uint8_t)(id % 128));
		char want = id >= 128 && id < 144 ? order[id - 128] : 0;
		CHECK(ambe_digit(b) == want, "tone %d is '%c'", id, ambe_digit(b));
	}
	// From one frame a digit and one between to slow ones; the same digit twice; more than one string
	for (int on = 1; on <= 10; on++) {
		for (int off = 1; off <= 10; off++) {
			fresh();
			speech(50);
			dial("1134", on, off, 0);
			speech(29 - off);
			CHECK(n_got == 0, "%d/%d ended early", on, off);
			speech(2);
			CHECK(n_got == 1 && strcmp(got[0], "1134") == 0, "%d/%d: %d, %s", on, off, n_got, got[0]);
			dial("*A#", on, off, 0);
			speech(60);
			CHECK(n_got == 2 && strcmp(got[1], "*A#") == 0, "%d/%d: the second, %s", on, off, got[1]);
		}
	}
	// A lost frame inside a digit doesn't make it two, and lost ones end a string too
	fresh();
	tone_bits(b, 133, 90);
	frame(b); frame(NULL); frame(NULL); frame(b);
	for (int i = 0; i < 30; i++)
		frame(NULL);
	CHECK(n_got == 1 && strcmp(got[0], "5") == 0, "lost frames: %d, %s", n_got, got[0]);
	// Longer than any code: it isn't the page it starts with
	fresh();
	dial("12345678901234567", 3, 3, 0);
	speech(40);
	CHECK(n_got == 1 && got[0][0] == '?', "too long: %s", got[0]);
	// A weak signal: 100 pages of five digits, 100 ms on and 100 ms off, with 2 of 72 bits wrong, then 4
	for (int wrong = 2; wrong <= 4; wrong += 2) {
		int whole = 0;
		for (int i = 0; i < 100; i++) {
			fresh();
			dial("41729", 5, 5, wrong);
			speech(40);
			whole += n_got == 1 && strcmp(got[0], "41729") == 0;
		}
		printf("# %d of 72 bits wrong: %d of 100 pages whole\n", wrong, whole);
		CHECK(whole >= (wrong == 2 ? 100 : 90), "weak, %d wrong: %d", wrong, whole);
	}
	// Nothing in 3 hours of frames made of errors alone, but a digit now and then; never two in a string
	fresh();
	int strings = 0, longer = 0, frames = 3 * 3600 * 50;
	for (int i = 0; i < frames; i++) {
		uint8_t f[AMBE_FRAME_BYTES], out[AMBE_PARAM_BITS];
		ambe_fec_result_t r;
		for (int k = 0; k < AMBE_FRAME_BYTES; k++)
			f[k] = (uint8_t)rng();
		ambeFecDecode(f, out, &r);
		if (ambe_digits_frame(&d, r.c0_failed ? NULL : out)) {
			strings++;
			longer += d.len > 1;
			ambe_digits_reset(&d);
		}
	}
	printf("# 3 hours of errors alone: %d single digits, %d strings of two or more\n", strings, longer);
	CHECK(strings <= 40 && longer == 0, "errors: %d, %d", strings, longer);
	printf("%s: ambeDigitsTest, %d checks, %d failed\n", failures ? "FAILED" : "PASSED", checks, failures);
	return failures != 0;
}
