// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The call history (callhist.h): a ring of 32-byte entries (evring.h)
#include "config.h"
#if CONFIG_CALL_RECORD
#include "storage/callhist.h"
#include "storage/evring.h"
#include "board.h"

#define ENTRY	32u

static evring_t h;

static void put(uint8_t *p, uint32_t v, uint8_t n) { while (n-- > 0) { *p++ = (uint8_t)v; v >>= 8; } }
static uint32_t get(const uint8_t *p, uint8_t n)
{
	uint32_t v = 0;
	while (n-- > 0)
		v = v << 8 | p[n];
	return v;
}

void callhist_init(void)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	evring_init(&h, m != NULL ? m->history_addr : 0, m != NULL ? m->history_size : 0, ENTRY, 0);
}

void callhist_put(const callrec_info_t *i)
{
	uint8_t b[ENTRY - EVRING_EXTRA];
	put(b, i->time, 4);
	put(&b[4], i->dst, 4);
	put(&b[8], i->src, 4);
	put(&b[12], i->channel, 2);
	put(&b[14], i->frames, 2);
	b[16] = i->codec;
	b[17] = i->flags;
	b[18] = i->prio;
	b[19] = i->rfss;
	b[20] = i->site;
	b[21] = i->system;
	b[22] = (uint8_t)i->tz;
	b[23] = 0;
	evring_put(&h, b);
}

void callhist_poll(void) { evring_poll(&h); }
void callhist_clear(void) { evring_clear(&h); }
uint32_t callhist_count(void) { return evring_count(&h); }
uint32_t callhist_last(void) { return evring_last(&h); }

bool callhist_get(uint32_t n, callrec_info_t *i)
{
	uint8_t b[ENTRY - EVRING_EXTRA];
	if (!evring_get(&h, n, b))
		return false;
	*i = (callrec_info_t){ .time = get(b, 4), .dst = get(&b[4], 4), .src = get(&b[8], 4), .channel = (uint16_t)get(&b[12], 2),
			       .frames = (uint16_t)get(&b[14], 2), .codec = b[16], .flags = b[17], .prio = b[18], .rfss = b[19],
			       .site = b[20], .system = b[21], .tz = (int8_t)b[22] };
	return true;
}
#endif
