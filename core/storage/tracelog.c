// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The debugging log (tracelog.h)
#include "config.h"
#if CONFIG_TRACE_LOG
#include "storage/tracelog.h"
#include "storage/evring.h"
#include <string.h>
#include "board.h"

#define ENTRY		32u
#define SEED		0x43415254u	// "TRAC"
#define QUEUE		32u		// what comes while a sector is erased (0.1 s or more); a power of two
#define KNOWN		48u		// a site's different messages that say the same all day
#define RECENT		8u		// ... that say it for as long as a call lasts
#define CLOCK_MS	600000u

typedef struct { uint32_t ms; uint8_t kind, level, data[TRACE_DATA]; } item_t;
_Static_assert(sizeof(item_t) == ENTRY - EVRING_EXTRA && sizeof(item_t) == TRACE_CONTENT, "an entry's content");

static evring_t ring;
static struct { item_t i[QUEUE]; uint8_t head, tail; uint16_t lost; } q;
static uint32_t known[KNOWN], recent[RECENT];
static uint8_t oldest, oldest_recent;
static uint32_t t_clock;
static volatile bool on, fresh, forget;

void tracelog_init(void)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	memset(&q, 0, sizeof q);
	evring_init(&ring, m != NULL ? m->trace_addr : 0, m != NULL ? m->trace_size : 0, ENTRY, SEED);
	fresh = forget = true;
}

void tracelog_set(bool v)
{
	if (v && !on)
		fresh = forget = true;
	on = v;
}

bool tracelog_on(void) { return on; }

void tracelog_put(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint32_t now)
{
	if (!on)
		return;
	uint8_t h = q.head;
	if ((uint8_t)(h - __atomic_load_n(&q.tail, __ATOMIC_ACQUIRE)) >= QUEUE) {
		q.lost++;
		return;
	}
	item_t *i = &q.i[h % QUEUE];
	*i = (item_t){ .ms = now, .kind = kind, .level = level };
	memcpy(i->data, data, len);
	__atomic_store_n(&q.head, (uint8_t)(h + 1u), __ATOMIC_RELEASE);
}

// Whether set, the latest n, lacks data; it has it then. seed: a part of what is compared
static bool is_new(uint32_t *set, uint8_t *at, uint8_t n, const uint8_t *p, uint8_t len, uint32_t seed)
{
	uint32_t h = 2166136261u ^ seed;
	if (forget) {
		forget = false;
		memset(known, 0, sizeof known);
		memset(recent, 0, sizeof recent);
	}
	for (uint8_t i = 0; i < len; i++)
		h = (h ^ p[i]) * 16777619u;
	for (uint8_t i = 0; i < n; i++)
		if (set[i] == h)
			return false;
	set[*at] = h;
	*at = (uint8_t)((*at + 1u) % n);
	return true;
}

void tracelog_once(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint8_t key, uint32_t now)
{
	if (on && is_new(known, &oldest, KNOWN, data, key, kind))
		tracelog_put(kind, level, data, len, now);
}

void tracelog_again(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint32_t now)
{
	if (on && is_new(recent, &oldest_recent, RECENT, data, len, kind ^ (now >> 13) << 8))	// 8.2 s
		tracelog_put(kind, level, data, len, now);
}

void tracelog_poll(bool in_call, uint32_t utc, uint32_t now)
{
	if (!in_call || !evring_busy(&ring))
		evring_poll(&ring);
	if (!on || ring.clear)	// (clearing waits for the call's end)
		return;
	if (fresh || now - t_clock >= CLOCK_MS) {
		item_t i = { .ms = now, .kind = fresh ? TRACE_ON : TRACE_TIME };
		uint16_t lost = q.lost;
		memcpy(i.data, &utc, 4);
		memcpy(&i.data[4], &lost, 2);
		evring_put(&ring, (const uint8_t *)&i);
		fresh = false;
		t_clock = now;
	}
	while (q.tail != __atomic_load_n(&q.head, __ATOMIC_ACQUIRE)) {
		evring_put(&ring, (const uint8_t *)&q.i[q.tail % QUEUE]);
		__atomic_store_n(&q.tail, (uint8_t)(q.tail + 1u), __ATOMIC_RELEASE);
	}
}

void tracelog_clear(void)
{
	evring_clear(&ring);
	fresh = forget = true;
}
uint32_t tracelog_count(void) { return evring_count(&ring); }
uint32_t tracelog_last(void) { return evring_last(&ring); }
bool tracelog_get(uint32_t n, uint8_t content[TRACE_CONTENT]) { return evring_get(&ring, n, content); }
#endif
