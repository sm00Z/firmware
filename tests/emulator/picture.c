// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures as the samples the RF chip gives, from the sender of the host tests (tests/host/sstv_signal.h): color bars over a ball.
//
//   picture OUT.s16 DB FORMAT [FORMAT ...]
//
// DB is how strong the signal is (carrier to noise: 20 good, 9 weak), FORMAT a number of core/sstv/sstv_rx.h (1 PD120, 3 Robot 36).
// 14 seconds of a silent carrier come first, enough for the keys that open Tools > SSTV pictures, and 4 after each picture.
#include <stdio.h>
#include <stdlib.h>
#include "../host/sstv_signal.h"

static tx_image_t im;

int main(int argc, char **argv)
{
	if (argc < 4)
		return 2;
	for (int y = 0; y < 256; y++)
		for (int x = 0; x < 320; x++) {
			uint8_t *p = im.rgb[y][x];
			int bar = x / 40;
			int ball = hypot(x - 160, y - 160) < 60;
			for (int k = 0; k < 3; k++)
				p[k] = (uint8_t)(y < 64 ? (bar >> k & 1 ? 235 : 20) : k == 0 ? (ball ? 230 : 60 + y / 3) : k == 1 ? (ball ? 120 : 110 + x / 4) : (ball ? 40 : 200 - x / 3));
		}
	tx_sound_t o = { 0 };
	tx_path_t p = TX_PATH;
	p.cnr_db = atof(argv[2]);
	o.off = p.tone_off;
	tx_tone(&o, 0, 14);
	for (int i = 3; i < argc; i++) {
		tx_picture(&o, &im, (uint8_t)atoi(argv[i]), 0, 9999);
		tx_tone(&o, 0, 4);
	}
	size_t n;
	int16_t *pcm = tx_air(&o, &p, &n);
	FILE *f = fopen(argv[1], "wb");
	if (f == NULL)
		return 1;
	fwrite(pcm, 2, n, f);
	fclose(f);
	printf("%.1f s\n", (double)n / 8000);
	return 0;
}
