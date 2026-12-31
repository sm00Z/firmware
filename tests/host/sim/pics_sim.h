// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// cpsSim's SSTV pictures (--pics N): the firmware's store and its requests (cps/cps_pics.c) with made-up pictures in them. Picture k's
// pair of rows r has the bytes (7 k + 3 r + i) & 255; its format is k % 10, every third is cut after 100 rows
#ifndef PICS_SIM_H
#define PICS_SIM_H

#include "sstv/sstv_store.h"

#define PICS_AT		0xB80000u

static void pics_make(unsigned n)
{
	for (int i = 0; i < 40; i++)
		sstv_store_poll(false);
	for (unsigned k = 1; k <= n; k++) {
		sstv_pic_t p = { .time = 1798036200u + k * 600u, .hz = 145800000u, .mode = (uint8_t)(k % SSTV_MODES), .tz = -28, .quality = (uint8_t)k };
		uint16_t rows = k % 3u == 0 ? 100u : sstv_mode_rows(p.mode);
		snprintf(p.from, sizeof p.from, "ISS %u", k);
		if (!sstv_store_open(&p))
			fprintf(stderr, "cpsSim: no picture %u\n", k);
		for (uint16_t r = 0; r < rows / 2u; r++) {
			uint8_t b[SSTV_PAIR_BYTES];
			for (uint16_t i = 0; i < sizeof b; i++)
				b[i] = (uint8_t)(7u * k + 3u * r + i);
			for (uint16_t i = 0; i < sizeof b; i = (uint16_t)(i + 64u))
				(void)sstv_store_put((uint16_t)(2u * r), i, b + i, 64);
		}
		sstv_store_rows(rows);
		sstv_store_close(rows, k % 3u == 0 ? SSTV_CUT : 0, p.quality);
		for (int i = 0; i < 80; i++)
			sstv_store_poll(false);
	}
}
#endif
