// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A ring of entries on the data flash (evring.h)
#include "config.h"
#if CONFIG_CALL_RECORD || CONFIG_ALERTS || CONFIG_TRACE_LOG
#include "storage/evring.h"
#include <string.h>
#include "board.h"
#include "storage/storage.h"

#define SECTOR	STORAGE_SECTOR
#define PER	(SECTOR / r->entry)	// entries of a sector
#define AHEAD	(PER / 2u)		// entries into a sector, the next one is erased

static uint32_t addr_of(const evring_t *r, uint32_t n) { return r->base + (n - 1u) % r->slots * r->entry; }
static void put(uint8_t *p, uint32_t v) { for (uint8_t i = 0; i < 4; i++, v >>= 8) p[i] = (uint8_t)v; }
static uint32_t get(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

// 1: whole; 0: blank; -1: neither
static int entry(const evring_t *r, uint32_t a, uint8_t b[EVRING_ENTRY_MAX])
{
	uint8_t end = (uint8_t)(r->entry - 4u);
	if (!board.flash->read(a, b, r->entry))
		return -1;
	for (uint8_t i = 0; i < r->entry; i++)
		if (b[i] != 0xFF)
			return get(&b[end]) == storage_crc32(r->seed, b, end) ? 1 : -1;
	return 0;
}

void evring_init(evring_t *r, uint32_t addr, uint32_t size, uint8_t bytes, uint32_t seed)
{
	uint8_t b[EVRING_ENTRY_MAX];
	*r = (evring_t){ .next = 1, .first = 1, .entry = bytes, .seed = seed };
	if (board.flash == NULL || size < 3u * SECTOR)
		return;
	storage_lock();
	r->base = addr;
	r->slots = size / SECTOR * PER;
	uint32_t top = 0;		// the first number of the newest sector
	for (uint32_t s = 0; s < r->slots; s += PER) {
		for (uint32_t k = 0; k < PER; k++) {
			int e = entry(r, r->base + (s + k) * r->entry, b);
			uint32_t n = get(b);
			if (e == 0)
				break;
			if (e == 1 && n > k && (n - 1u) % r->slots == s + k) {
				if (n - k > top)
					top = n - k;
				break;
			}
		}
	}
	if (top != 0) {
		uint32_t k = PER;	// after the last slot anything was put in
		while (k > 0 && entry(r, addr_of(r, top + k - 1u), b) == 0)
			k--;
		r->next = top + k;
		r->first = top + PER > r->slots ? top + PER - r->slots : 1u;
		// The oldest sector may be erased by now for what comes next
		if (r->first + PER < r->next && (entry(r, addr_of(r, r->first), b) != 1 || get(b) != r->first))
			r->first += PER;
	}
	storage_unlock();
}

// The sector of entry n is blank
static bool ready(const evring_t *r, uint32_t n)
{
	uint8_t b[EVRING_ENTRY_MAX];
	for (uint32_t k = 0; k < PER; k++)
		if (entry(r, addr_of(r, n + k), b) != 0)
			return false;
	return true;
}

static void prepare(evring_t *r, uint32_t n)
{
	if (!ready(r, n))
		(void)board.flash->erase(addr_of(r, n));
	if (n + PER > r->slots && n + PER - r->slots > r->first)
		r->first = n + PER - r->slots;
}

void evring_put(evring_t *r, const uint8_t *content)
{
	uint8_t b[EVRING_ENTRY_MAX];
	if (r->slots == 0 || r->clear || !storage_ready())
		return;
	storage_lock();
	if ((r->next - 1u) % PER == 0)
		prepare(r, r->next);
	put(b, r->next);
	memcpy(&b[4], content, r->entry - EVRING_EXTRA);
	put(&b[r->entry - 4u], storage_crc32(r->seed, b, r->entry - 4u));
	(void)board.flash->write(addr_of(r, r->next), b, r->entry);
	r->next++;
	storage_unlock();
}

bool evring_busy(const evring_t *r)
{
	return r->slots != 0 && (r->clear || ((r->next - 1u) % PER >= AHEAD && r->ahead != r->next - (r->next - 1u) % PER + PER));
}

void evring_poll(evring_t *r)
{
	if (r->slots == 0 || !storage_ready())
		return;
	storage_lock();
	uint32_t in = (r->next - 1u) % PER;
	if (r->clear) {
		uint8_t b[EVRING_ENTRY_MAX];
		for (uint32_t s = 0; s < r->slots; s += PER)
			if (entry(r, r->base + s * r->entry, b) != 0 || !ready(r, s + 1u))
				(void)board.flash->erase(r->base + s * r->entry);
		r->next = r->first = 1;
		r->ahead = 0;
		r->clear = false;
	} else if (in >= AHEAD && r->ahead != r->next - in + PER) {
		r->ahead = r->next - in + PER;
		prepare(r, r->ahead);
	}
	storage_unlock();
}

void evring_clear(evring_t *r) { r->clear = r->slots != 0; }
uint32_t evring_count(const evring_t *r) { return r->clear ? 0 : r->next - r->first; }
uint32_t evring_last(const evring_t *r) { return r->next - 1u; }

bool evring_get(evring_t *r, uint32_t n, uint8_t *content)
{
	uint8_t b[EVRING_ENTRY_MAX];
	if (r->slots == 0 || r->clear || n < r->first || n >= r->next)
		return false;
	storage_lock();
	bool ok = entry(r, addr_of(r, n), b) == 1 && get(b) == n;
	storage_unlock();
	if (ok)
		memcpy(content, &b[4], r->entry - EVRING_EXTRA);
	return ok;
}
#endif
