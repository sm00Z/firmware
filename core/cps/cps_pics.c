// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The SSTV pictures read by a computer (cps_pics.h)
#include "config.h"
#if CONFIG_SSTV && CONFIG_CPS_FAST
#include <string.h>
#include "cps/cps_pics.h"
#include "debuglink/debuglink_proto.h"
#include "sstv/sstv_store.h"

static void put(uint8_t *p, uint32_t v, uint8_t n)
{
	for (; n != 0; n--, v >>= 8)
		*p++ = (uint8_t)v;
}

size_t cps_pics_cmd(const uint8_t *req, uint16_t len, uint8_t *out, size_t cap)
{
	uint32_t number = len >= 5u ? req[1] | (uint32_t)req[2] << 8 | (uint32_t)req[3] << 16 | (uint32_t)req[4] << 24 : 0;
	size_t w = 1;
	out[0] = DL_ST_OK;
	if (req[0] == CPSP_OP_LIST && len == 1u && cap >= 4u + SSTV_KEPT * CPSP_PIC) {
		sstv_pic_t p;
		uint8_t n = 0;
		for (w = 4; n < SSTV_KEPT && sstv_store_get(n, &p); n++, w += CPSP_PIC) {
			uint8_t *o = out + w;
			memset(o, 0, CPSP_PIC);
			put(o, p.number, 4);
			put(o + 4, p.time, 4);
			put(o + 8, p.hz, 4);
			put(o + 12, p.rows, 2);
			put(o + 14, sstv_mode_rows(p.mode), 2);
			o[16] = p.mode;
			o[17] = p.flags;
			o[18] = p.quality;
			o[19] = (uint8_t)p.tz;
			memcpy(o + 20, p.from, SSTV_FROM_LEN);
			memcpy(o + 36, sstv_mode_name(p.mode), strlen(sstv_mode_name(p.mode)));	// "Scottie DX" is the longest
		}
		out[1] = CPSP_VERSION;
		out[2] = sstv_store_room();
		out[3] = n;
	} else if (req[0] == CPSP_OP_READ && len == 7u && cap > SSTV_PAIR_BYTES) {
		uint16_t row = (uint16_t)(req[5] | req[6] << 8);
		// The pair's two rows, then their colors, which the second read brings as well as the first
		if ((row & 1u) != 0 || !sstv_store_row(number, row, out + 1, out + 1 + 2u * SSTV_WIDTH) ||
		    !sstv_store_row(number, (uint16_t)(row + 1u), out + 1 + SSTV_WIDTH, out + 1 + 2u * SSTV_WIDTH))
			out[0] = DL_ST_UNAVAILABLE;
		else
			w = 1u + SSTV_PAIR_BYTES;
	} else if (req[0] == CPSP_OP_DELETE && len == 5u) {
		if (!sstv_store_delete(number))
			out[0] = DL_ST_UNAVAILABLE;
	} else {
		out[0] = DL_ST_BAD_ARG;
	}
	return w;
}
#endif
