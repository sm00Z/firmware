// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A codeplug store for the host tests: empty, with the standard tables (docs/spec/codeplug-store.md), made in img. SEC and
// SIZE (one copy) are the test's
#ifndef RFOUNDRY_CPSTORE_MAKE_H
#define RFOUNDRY_CPSTORE_MAKE_H

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

static uint8_t img[SIZE];
static uint16_t used;

static uint8_t store_h[1024];	// its header
static unsigned store_tables;

// The tables, empty; store_finish makes it whole
static void store_begin(void)
{
	static const struct { uint16_t type, rec; uint32_t cap; } t[] = {
		{ CPSTORE_SUMS, 4, 512 }, { CPSTORE_LOG, SEC, 4 }, { CPSTORE_CHANNELS, 128, 4000 }, { CPSTORE_CH_USED, SEC, 1 },
		{ CPSTORE_ZONES, 256, 500 }, { CPSTORE_CONTACTS, 32, 10000 }, { CPSTORE_CONTACT_INDEX, 6, 10000 },
		{ CPSTORE_CONTACT_EDITED, 2, 2048 }, { CPSTORE_LISTS, 544, 250 }, { CPSTORE_SYSTEMS, 512, 128 },
		{ CPSTORE_ENTRIES, 80, 4000 }, { CPSTORE_SCANLISTS, 640, 100 }, { CPSTORE_SETTINGS, SEC, 8 },
		{ CPSTORE_EEPROM, SEC, 16 }, { CPSTORE_REDO, SEC, 1 },
	};
	const unsigned n = store_tables = sizeof(t) / sizeof(t[0]);
	uint8_t *h = store_h;
	memset(h, 0, sizeof(store_h));
	memset(img, 0xFF, sizeof(img));
	used = 1;
	for (unsigned i = 0; i < n; i++) {
		uint32_t per = SEC / t[i].rec, s = (t[i].cap + per - 1u) / per;
		uint8_t *e = &h[32 + 16 * i], *at = &img[used * SEC];
		put16(e, t[i].type);
		put16(&e[2], t[i].rec);
		put32(&e[4], t[i].cap);
		put16(&e[8], used);
		put16(&e[10], s);
		put16(&e[12], per);
		bool zero = t[i].type != CPSTORE_CONTACT_INDEX && t[i].type != CPSTORE_CONTACT_EDITED && t[i].type != CPSTORE_LOG &&
			    t[i].type != CPSTORE_SETTINGS && t[i].type != CPSTORE_EEPROM && t[i].type != CPSTORE_REDO;
		for (uint32_t r = 0; zero && r < t[i].cap; r++) {
			memset(&at[r / per * SEC + r % per * t[i].rec], 0, t[i].rec);
			if (t[i].type == CPSTORE_CONTACTS) {
				memset(&at[r / per * SEC + r % per * t[i].rec], 0xFF, 24);
			}
		}
		used = (uint16_t)(used + s);
	}
}

// Record n of a table, for a test that fills it
static inline uint8_t *store_rec(uint16_t type, uint32_t n)
{
	for (unsigned i = 0; i < store_tables; i++) {
		const uint8_t *e = &store_h[32 + 16 * i];
		if ((e[0] | e[1] << 8) == type) {
			uint32_t per = (uint32_t)(e[12] | e[13] << 8);
			return &img[((uint32_t)(e[8] | e[9] << 8) + n / per) * SEC + n % per * (uint32_t)(e[2] | e[3] << 8)];
		}
	}
	return NULL;
}

static void store_finish(void)
{
	const unsigned n = store_tables;
	uint8_t *h = store_h, *sums = &img[SEC];
	for (uint32_t s = 0; s < used; s++) {
		put32(&sums[4 * s], 0);
	}
	for (unsigned i = 0; i < n; i++) {
		uint16_t type = (uint16_t)(h[32 + 16 * i] | h[33 + 16 * i] << 8);
		uint32_t first = h[40 + 16 * i] | h[41 + 16 * i] << 8, k = h[42 + 16 * i] | h[43 + 16 * i] << 8;
		for (uint32_t s = first; s < first + k; s++) {
			if (type != CPSTORE_SUMS && type != CPSTORE_LOG && type != CPSTORE_CONTACT_EDITED && type != CPSTORE_REDO) {
				put32(&sums[4 * s], storage_crc32(0, &img[s * SEC], SEC));
			}
		}
	}
	put32(h, CPSTORE_MAGIC);
	put16(&h[4], CPSTORE_VERSION);
	put16(&h[6], 32 + 16 * n);
	put16(&h[12], used);
	put16(&h[14], n);
	put32(&h[16], storage_crc32(0, sums, SEC));
	put32(&h[32 + 16 * n], storage_crc32(0, h, 32 + 16 * n));
	memcpy(img, h, 32 + 16 * n + 4);
}

static inline void empty_store(void)
{
	store_begin();
	store_finish();
}

#endif
