// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The alerts on the data flash (alertlog.h)
#include "config.h"
#if CONFIG_ALERTS
#include "storage/alertlog.h"
#include "storage/evring.h"
#include <string.h>
#include "board.h"

#define ENTRY	64u
#define SEED	0x54524C41u	// "ALRT": the area was the call history's

static evring_t ring;
static alert_t next;
static volatile bool waits;

static void put(uint8_t *p, uint32_t v, uint8_t n) { while (n-- > 0) { *p++ = (uint8_t)v; v >>= 8; } }
static uint32_t get(const uint8_t *p, uint8_t n)
{
	uint32_t v = 0;
	while (n-- > 0)
		v = v << 8 | p[n];
	return v;
}

void alertlog_init(void)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	waits = false;
	evring_init(&ring, m != NULL ? m->alerts_addr : 0, m != NULL ? m->alerts_size : 0, ENTRY, SEED);
}

bool alertlog_add(const alert_t *a)
{
	if (waits)
		return false;
	next = *a;
	__atomic_store_n(&waits, true, __ATOMIC_RELEASE);
	return true;
}

void alertlog_poll(bool in_call)
{
	if (!in_call || !evring_busy(&ring))
		evring_poll(&ring);
	if (!__atomic_load_n(&waits, __ATOMIC_ACQUIRE))
		return;
	uint8_t b[ENTRY - EVRING_EXTRA];
	memset(b, 0, sizeof b);
	put(b, next.time, 4);
	put(&b[4], next.dst, 4);
	put(&b[8], next.src, 4);
	put(&b[12], next.place, 4);
	put(&b[16], next.channel, 2);
	put(&b[18], next.minutes, 2);
	b[20] = next.kind;
	b[21] = next.flags;
	b[22] = (uint8_t)next.tz;
	memcpy(&b[24], next.text, ALERT_TEXT);
	evring_put(&ring, b);
	__atomic_store_n(&waits, false, __ATOMIC_RELEASE);
}

void alertlog_clear(void) { evring_clear(&ring); }
uint32_t alertlog_count(void) { return evring_count(&ring); }
uint32_t alertlog_last(void) { return evring_last(&ring); }

bool alertlog_get(uint32_t n, alert_t *a)
{
	uint8_t b[ENTRY - EVRING_EXTRA];
	if (!evring_get(&ring, n, b))
		return false;
	*a = (alert_t){ .time = get(b, 4), .dst = get(&b[4], 4), .src = get(&b[8], 4), .place = get(&b[12], 4),
			.channel = (uint16_t)get(&b[16], 2), .minutes = (uint16_t)get(&b[18], 2), .kind = b[20], .flags = b[21],
			.tz = (int8_t)b[22] };
	memcpy(a->text, &b[24], ALERT_TEXT);
	return true;
}
#endif
