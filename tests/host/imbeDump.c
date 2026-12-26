// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The sm00Z Authors
// The P25 voice decoder's samples, for the editor's copy of it to be compared with (its tools/check_calls.mjs):
//     imbeDump frames pcm [make]
// frames: 12 bytes each, 1 for a lost one or 0, then the frame's 11. With "make" it is written first: coded speech-like sound,
// random bits, silence frames and losses
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbe/imbe.h"
#include "mbe/mbe_est.h"

static void make(const char *name)
{
	static imbe_state_t s;
	static mbe_est_state_t est;
	static mbe_params_t p;
	static int32_t buf[MBE_BUF_WORDS];
	imbe_enc_mem_t e = { &s, &est, &p, buf };
	FILE *f = fopen(name, "wb");
	double ph = 0;
	if (f == NULL)
		exit(1);
	imbe_enc_init(&e);
	srand(7);
	for (int i = 0; i < 4000; i++) {
		uint8_t fr[12] = { 0 };
		int16_t in[160];
		for (int n = 0; n < 160; n++) {
			double x = 0;
			ph += (90 + 60 * sin(i * .03)) / 8000;
			for (int h = 1; h < 20; h++)
				x += sin(2 * M_PI * h * ph) / h * (1 + cos(h * .7 + i * .05));
			in[n] = (int16_t)(x * 2500 * (i / 50 % 3 != 2) + (rand() % 800 - 400) * (i / 40 % 4));
		}
		imbe_enc_frame(&e, in, fr + 1);
		if (i % 7 == 0 || i > 3000)
			for (int k = 1; k < 12; k++)
				fr[k] = (uint8_t)rand();
		if (i % 211 > 200) {
			memset(fr + 1, 0, 11);
			memcpy(fr + 1, imbe_silence, IMBE_BYTES);
		}
		fr[0] = i % 97 > 90;
		fwrite(fr, 1, sizeof fr, f);
	}
	fclose(f);
}

int main(int argc, char **argv)
{
	static imbe_dec_state_t s;
	static mbe_params_t p;
	static mbe_state_t ms;
	static mbe_frame_t prev, cur;
	static int32_t buf[MBE_BUF_WORDS];
	imbe_mem_t m = { &s, &p, { &ms, &prev, &cur, buf } };
	uint8_t fr[12];
	int16_t pcm[160];
	if (argc < 3)
		return 2;
	if (argc > 3)
		make(argv[1]);
	FILE *in = fopen(argv[1], "rb"), *out = fopen(argv[2], "wb");
	if (in == NULL || out == NULL)
		return 1;
	imbe_dec_init(&m);
	while (fread(fr, 1, sizeof fr, in) == sizeof fr) {
		imbe_dec_frame(&m, fr + 1, fr[0] ? IMBE_ERRS_LOST : 0, pcm);
		fwrite(pcm, 2, 160, out);
	}
	return fclose(out) != 0;
}
