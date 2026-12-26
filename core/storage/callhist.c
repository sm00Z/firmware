// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The call history (callhist.h). Entry number n is always in slot (n - 1) of the ring, so any entry is read directly; one a
// power cut left half written keeps its number and is skipped
#include "config.h"
#if CONFIG_CALL_RECORD
#include "storage/callhist.h"
#include <string.h>
#include "board.h"
#include "storage/storage.h"

#define SECTOR	STORAGE_SECTOR
#define ENTRY	32u
#define PER	(SECTOR / ENTRY)
#define AHEAD	(PER / 2u)	// entries into a sector, the next one is erased

static struct {
	uint32_t base, slots;	// 0 slots: no area
	uint32_t next;		// the next entry's number, from 1
	uint32_t first;		// the oldest one there may be
	volatile bool clear;
} h;

static uint32_t addr_of(uint32_t n) { return h.base + (n - 1u) % h.slots * ENTRY; }
static void put(uint8_t *p, uint32_t v, uint8_t n) { while (n-- > 0) { *p++ = (uint8_t)v; v >>= 8; } }
static uint32_t get(const uint8_t *p, uint8_t n)
{
	uint32_t v = 0;
	while (n-- > 0)
		v = v << 8 | p[n];
	return v;
}

// 1: whole; 0: blank; -1: neither
static int entry(uint32_t a, uint8_t b[ENTRY])
{
	if (!board.flash->read(a, b, ENTRY))
		return -1;
	for (uint8_t i = 0; i < ENTRY; i++)
		if (b[i] != 0xFF)
			return get(&b[28], 4) == storage_crc32(0, b, 28) ? 1 : -1;
	return 0;
}

void callhist_init(void)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	uint8_t b[ENTRY];
	memset(&h, 0, sizeof h);
	h.next = h.first = 1;
	if (m == NULL || m->history_size < 3u * SECTOR)
		return;
	storage_lock();
	h.base = m->history_addr;
	h.slots = m->history_size / SECTOR * PER;
	uint32_t top = 0;		// the first number of the newest sector
	for (uint32_t s = 0; s < h.slots; s += PER) {
		for (uint32_t k = 0; k < PER; k++) {
			int e = entry(h.base + (s + k) * ENTRY, b);
			uint32_t n = get(b, 4);
			if (e == 0)
				break;
			if (e == 1 && n > k && (n - 1u) % h.slots == s + k) {
				if (n - k > top)
					top = n - k;
				break;
			}
		}
	}
	if (top != 0) {
		uint32_t k = PER;	// after the last slot anything was put in
		while (k > 0 && entry(addr_of(top + k - 1u), b) == 0)
			k--;
		h.next = top + k;
		h.first = top + PER > h.slots ? top + PER - h.slots : 1u;
		// The oldest sector may be erased by now for what comes next
		if (h.first + PER < h.next && (entry(addr_of(h.first), b) != 1 || get(b, 4) != h.first))
			h.first += PER;
	}
	storage_unlock();
}

// The sector of entry n is blank
static bool ready(uint32_t n)
{
	uint8_t b[ENTRY];
	for (uint32_t k = 0; k < PER; k++)
		if (entry(addr_of(n + k), b) != 0)
			return false;
	return true;
}

static void prepare(uint32_t n)
{
	if (!ready(n))
		(void)board.flash->erase(addr_of(n));
	if (n + PER > h.slots && n + PER - h.slots > h.first)
		h.first = n + PER - h.slots;
}

void callhist_put(const callrec_info_t *i)
{
	uint8_t b[ENTRY];
	if (h.slots == 0 || h.clear || !storage_ready())
		return;
	storage_lock();
	if ((h.next - 1u) % PER == 0)
		prepare(h.next);
	put(b, h.next, 4);
	put(&b[4], i->time, 4);
	put(&b[8], i->dst, 4);
	put(&b[12], i->src, 4);
	put(&b[16], i->channel, 2);
	put(&b[18], i->frames, 2);
	b[20] = i->codec;
	b[21] = i->flags;
	b[22] = i->prio;
	b[23] = i->rfss;
	b[24] = i->site;
	b[25] = i->system;
	b[26] = (uint8_t)i->tz;
	b[27] = 0;
	put(&b[28], storage_crc32(0, b, 28), 4);
	(void)board.flash->write(addr_of(h.next), b, ENTRY);
	h.next++;
	storage_unlock();
}

void callhist_poll(void)
{
	if (h.slots == 0 || !storage_ready())
		return;
	storage_lock();
	uint32_t in = (h.next - 1u) % PER;
	if (h.clear) {
		uint8_t b[ENTRY];
		for (uint32_t s = 0; s < h.slots; s += PER)
			if (entry(h.base + s * ENTRY, b) != 0 || !ready(s + 1u))
				(void)board.flash->erase(h.base + s * ENTRY);
		h.next = h.first = 1;
		h.clear = false;
	} else if (in == AHEAD) {
		prepare(h.next - in + PER);
	}
	storage_unlock();
}

void callhist_clear(void) { h.clear = h.slots != 0; }
uint32_t callhist_count(void) { return h.clear ? 0 : h.next - h.first; }
uint32_t callhist_last(void) { return h.next - 1u; }

bool callhist_get(uint32_t n, callrec_info_t *i)
{
	uint8_t b[ENTRY];
	if (h.slots == 0 || h.clear || n < h.first || n >= h.next)
		return false;
	storage_lock();
	bool ok = entry(addr_of(n), b) == 1 && get(b, 4) == n;
	storage_unlock();
	if (ok)
		*i = (callrec_info_t){ .time = get(&b[4], 4), .dst = get(&b[8], 4), .src = get(&b[12], 4),
				       .channel = (uint16_t)get(&b[16], 2), .frames = (uint16_t)get(&b[18], 2), .codec = b[20],
				       .flags = b[21], .prio = b[22], .rfss = b[23], .site = b[24], .system = b[25],
				       .tz = (int8_t)b[26] };
	return ok;
}
#endif
