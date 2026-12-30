// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The debugging log (docs/spec/debug-log.md): what is kept and in what order, what a site repeats once, more than fits while a sector is
// erased, off and on, cleared also in a call, more than two rounds, a power cut at every step
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage/tracelog.h"
#include "storage/storage.h"
#include "board.h"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); if (++failures > 20) exit(1); } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define AT	0x20000u
#define SECTORS	4u
#define PER	128u
#define SLOTS	(SECTORS * PER)
static const hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x10000u, .openfw_end = 0x20000u, .trace_addr = AT, .trace_size = SECTORS * 4096u };
const board_t board = { .name = "test", .flash = &sim_flash };
static uint32_t now;

static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void boot(void)
{
	sim_flash_power_on();
	CHECK(storage_init());
	tracelog_init();
}
static void put(uint32_t k) { tracelog_put(TRACE_P25_TUNE, 90, &k, 4, now); }
static void poll(bool call) { tracelog_poll(call, 1000 + now / 1000, now); now += 100; }
static bool get(uint32_t back, uint8_t c[TRACE_CONTENT]) { return tracelog_get(tracelog_last() - back, c); }

int main(void)
{
	uint8_t c[TRACE_CONTENT];
	sim_flash_create(0x40000u, &map);
	memset(sim_flash_data + AT, 0x5A, SECTORS * 4096u);	// what was there before: a recording's
	boot();
	// Off: nothing, and nothing comes later
	put(1);
	poll(false);
	CHECK(tracelog_count() == 0 && !tracelog_on());
	// On: the beginning with the time, then what was put, in order, with its time, level and data; what follows it is 0
	tracelog_set(true);
	now = 5000;
	put(7);
	now = 5050;
	put(8);
	poll(false);
	CHECK(tracelog_count() == 3 && get(2, c) && c[4] == TRACE_ON && u32(c + 6) == 1005);
	CHECK(get(1, c) && u32(c) == 5000 && c[4] == TRACE_P25_TUNE && c[5] == 90 && u32(c + 6) == 7 && c[10] == 0 && c[23] == 0);
	CHECK(get(0, c) && u32(c) == 5050 && u32(c + 6) == 8);
	// The same once: by its key bytes and what it is; after 48 others it is told again
	uint32_t was = tracelog_last();
	uint8_t m[18] = { 0x3A, 1, 2, 3 };
	for (int k = 0; k < 50; k++) {
		m[17] = (uint8_t)k;		// past the key
		tracelog_once(TRACE_P25_BLOCK, 80, m, 18, 17, now);
		tracelog_once(TRACE_P25_PACKET, 80, m, 18, 17, now);
	}
	poll(false);
	CHECK(tracelog_last() == was + 2);
	for (uint8_t k = 1; k <= 48; k++) {
		m[1] = (uint8_t)(k + 1);
		tracelog_once(TRACE_P25_BLOCK, 80, m, 18, 17, now);
		if (k % 16 == 0)
			poll(false);
	}
	was = tracelog_last();
	m[1] = 1;
	tracelog_once(TRACE_P25_BLOCK, 80, m, 18, 17, now);
	poll(false);
	CHECK(tracelog_last() == was + 1);
	// A call that goes on, repeated four times a second for a minute, beside another one: every 8 s, and each change at once
	now = (now | 8191u) + 1u;
	was = tracelog_last();
	for (uint32_t k = 0; k < 240; k++, now += 250) {
		uint8_t a[12] = { 2, 0, 1, 1, 0, (uint8_t)(k < 120 ? 7 : 8) }, b[12] = { 2, 0, 1, 2, 0, 9 };
		tracelog_again(TRACE_P25_BLOCK, 80, a, 12, now);
		tracelog_again(TRACE_P25_BLOCK, 80, b, 12, now);
		if (k % 8 == 7)
			poll(false);
	}
	CHECK(tracelog_last() == was + 17);	// eight parts of 8.2 s for each, and the change
	// More than fits before the next poll: the first 32 are there, the others are counted at the next time entry
	was = tracelog_last();
	for (uint32_t k = 0; k < 40; k++)
		put(100 + k);
	poll(false);
	CHECK(tracelog_last() == was + 32 && get(0, c) && u32(c + 6) == 131 && get(31, c) && u32(c + 6) == 100);
	now += 600000;
	poll(false);
	CHECK(get(0, c) && c[4] == TRACE_TIME && (c[10] | c[11] << 8) == 8);
	// Off and on again: another beginning, and what the site repeats is told again
	tracelog_set(false);
	put(5);
	tracelog_set(true);
	tracelog_set(true);
	tracelog_once(TRACE_P25_BLOCK, 80, m, 18, 17, now);
	poll(false);
	CHECK(get(1, c) && c[4] == TRACE_ON && get(0, c) && c[4] == TRACE_P25_BLOCK);
	// Cleared in a call: gone at once, done when the call is over; nothing of before comes back, the new beginning is kept
	tracelog_clear();
	CHECK(tracelog_count() == 0 && !get(0, c));
	put(6);
	poll(true);
	CHECK(tracelog_count() == 0);
	poll(false);
	CHECK(tracelog_count() == 2 && tracelog_get(1, c) && c[4] == TRACE_ON && tracelog_get(2, c) && u32(c + 6) == 6);
	boot();
	CHECK(tracelog_count() == 2);
	tracelog_clear();
	poll(false);
	boot();
	poll(false);
	CHECK(tracelog_count() == 2 && tracelog_get(1, c) && c[4] == TRACE_ON && tracelog_get(2, c) && c[4] == TRACE_ON);	// one more start
	// More than two rounds, some of it in calls (a sector is erased ahead when there is time, else when it is needed)
	for (uint32_t k = 0; k < 2u * SLOTS + 77u; k++) {
		put(k);
		poll(k % 300 < 150);
		CHECK(get(0, c));
		if (c[4] == TRACE_TIME)
			CHECK(get(1, c));
		CHECK(u32(c + 6) == k);
		CHECK(tracelog_count() >= (k < SLOTS - PER ? k : SLOTS - 2u * PER) && tracelog_count() <= SLOTS);
		if (k % 97 == 0) {
			was = tracelog_last();
			boot();
			CHECK(tracelog_last() == was);
			poll(false);		// ... and begins again
			CHECK(tracelog_last() == was + 1 && get(0, c) && c[4] == TRACE_ON);
		}
	}
	// A power cut at every step around a sector's end
	uint32_t cuts = 0;
	for (uint32_t cut = 1; cut < 60; cut++) {
		boot();
		while (tracelog_last() % PER != PER - 1u) {
			put(9);
			poll(false);
		}
		was = tracelog_last();
		sim_flash_cut_after(cut);
		for (uint32_t k = 0; k < 3; k++) {
			put(4000 + k);
			poll(false);
		}
		cuts += sim_flash_is_cut();
		boot();
		CHECK(tracelog_last() >= was && tracelog_last() <= was + 5 && tracelog_get(was, c));
		put(77);
		poll(false);
		CHECK(get(0, c) && u32(c + 6) == 77);
	}
	CHECK(cuts > 10);
	// A flash without room for it
	static const hal_flash_map_t none = { .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u, .openfw_flash = 0x10000u,
		.openfw_end = 0x20000u };
	sim_flash_create(0x40000u, &none);
	boot();
	put(1);
	poll(false);
	CHECK(tracelog_count() == 0 && !tracelog_get(1, c));
	tracelog_clear();
	poll(false);
	printf("tracelogTest: %s (%u cuts)\n", failures ? "FAILED" : "all passed", cuts);
	return failures != 0;
}
