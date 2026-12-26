// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Site memory (docs/spec/p25-sites.md): what is kept and in which order, over a power-off, a cut at every step of a save,
// damage, a worn sector, the wear of years of driving, forgetting, and the hunt order made from it
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p25/p25_sites.c"
#include "board.h"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define SEC	4096u
#define FLASH	0x40000u
#define AREA	0x20000u
#define NSEC	16u
#define NET	0x12345u, 0x123u
static const hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x30000u, .openfw_end = FLASH, .sites_addr = AREA, .sites_size = NSEC * SEC };
const board_t board = { .name = "test", .flash = &sim_flash };

// Power off and on: the module's RAM as at a start
static void boot(void)
{
	sim_flash_power_on();
	memset(notes, 0, sizeof notes);
	nnotes = 0;
	fresh = hold = forget = saved_once = looked = false;
	enabled = true;
	seq = 0;
	stored = 0;
	cur = NONE;
	CHECK(storage_init());
}

static void format(void)
{
	sim_flash_create(FLASH, &map);
	for (uint32_t a = AREA; a < AREA + NSEC * SEC; a++)	// the first owner's data
		sim_flash_data[a] = (uint8_t)(a * 7u + (a >> 9));
	boot();
}

static void note(uint32_t wacn, uint16_t sysid, uint8_t rfss, uint8_t site, uint32_t hz, int dbm, bool here)
{
	p25_sites_note(&(p25_site_mem_t){ .wacn = wacn, .sysid = sysid, .rfss = rfss, .site = site, .hz = hz, .dbm = (int8_t)dbm }, here);
}

static uint32_t list[P25_SITES_MAX];
static uint8_t get(void) { return p25_sites_list(NET, list, 255); }
static bool is(uint8_t n, const uint32_t *want)
{
	bool ok = get() == n && memcmp(list, want, n * 4u) == 0;
	if (!ok) {
		for (uint8_t i = 0; i < get(); i++)
			printf(" %u", (unsigned)list[i]);
		printf("\n");
	}
	return ok;
}
#define IS(...) is((uint8_t)(sizeof((uint32_t[]){ __VA_ARGS__ }) / 4u), (const uint32_t[]){ __VA_ARGS__ })

static void test_order(void)
{
	format();
	CHECK(get() == 0 && p25_sites_count() == 0);
	// Home (39), then a drive to 46 and on to 45
	note(NET, 1, 39, 1000, -80, true);
	note(NET, 1, 31, 1100, 0, false);
	note(NET, 1, 46, 1200, 0, false);
	CHECK(IS(1000, 1200, 1100));
	note(NET, 1, 46, 1200, -75, true);
	note(NET, 1, 45, 1300, 0, false);
	note(NET, 1, 45, 1300, -90, true);
	note(NET, 1, 46, 1200, 0, false);
	note(NET, 2, 1, 1400, 0, false);
	CHECK(IS(1300, 1400, 1200, 1000, 1100));	// not saved yet: from RAM
	p25_sites_flush();
	CHECK(p25_sites_count() == 5);
	boot();
	CHECK(IS(1300, 1200, 1400, 1000, 1100));	// the site held, its neighbors by level, the ones before it, never heard last
	// The same site again changes nothing on the flash; so does a neighbor known already
	uint32_t u = sim_flash_units();
	note(NET, 1, 45, 1300, -85, true);
	note(NET, 1, 46, 1200, 0, false);
	p25_sites_poll(0, false);
	p25_sites_poll(P25_SITES_SAVE_MS * 2u, false);
	p25_sites_flush();
	CHECK(sim_flash_units() == u);
	// Another network keeps its own; "any" in one of the two is every network with the other
	note(0x92000u, 0x1A4u, 1, 1, 5000, -60, true);
	note(0x92000u, 0x123u, 1, 1, 6000, -60, true);
	CHECK(IS(1300, 1200, 1400, 1000, 1100) || get() == 5);
	CHECK(p25_sites_list(P25_SITES_ANY_WACN, 0x123u, list, 255) == 6 && p25_sites_list(0x92000u, P25_SITES_ANY_SYSID, list, 255) == 2);
	CHECK(p25_sites_list(P25_SITES_ANY_WACN, P25_SITES_ANY_SYSID, list, 255) == 0);
	p25_sites_flush();
	boot();
	CHECK(get() == 5 && p25_sites_list(0x92000u, 0x123u, list, 255) == 1 && list[0] == 6000);
	// A frequency two sites use is listed once, and both sites are kept
	note(NET, 2, 7, 1300, -70, true);
	p25_sites_flush();
	CHECK(p25_sites_count() == 8 && get() == 5 && list[0] == 1300);
	// Off: nothing noted, nothing used, nothing lost
	p25_sites_enable(false);
	note(NET, 9, 9, 9999, -70, true);
	CHECK(get() == 0);
	p25_sites_enable(true);
	CHECK(get() == 5);
	// What can't be a site
	note(NET, 1, 1, 0, -70, true);
	note(0xFFFFFFu, 0x1A4u, 1, 1, 1, -70, true);
	CHECK(get() == 5);
}

static void test_when(void)
{
	format();
	uint32_t u = sim_flash_units();
	note(NET, 1, 39, 1000, -80, true);
	p25_sites_poll(5000, false);
	p25_sites_poll(5000 + P25_SITES_FIRST_MS - 100u, false);
	CHECK(sim_flash_units() == u);
	p25_sites_poll(5000 + P25_SITES_FIRST_MS, true);	// during a call: later
	CHECK(sim_flash_units() == u);
	p25_sites_poll(5100 + P25_SITES_FIRST_MS, false);
	CHECK(sim_flash_units() > u && p25_sites_count() == 1);
	u = sim_flash_units();
	uint32_t t = 5100 + P25_SITES_FIRST_MS;
	note(NET, 1, 46, 1200, -80, true);
	p25_sites_poll(t + P25_SITES_SAVE_MS - 1u, false);
	CHECK(sim_flash_units() == u);
	p25_sites_poll(t + P25_SITES_SAVE_MS, false);
	CHECK(sim_flash_units() > u && p25_sites_count() == 2);
}

static uint8_t keep[FLASH];

static void test_cuts(void)
{
	format();
	for (uint8_t i = 0; i < 40; i++)
		note(NET, 1, i, 1000u + i, -60 - i, true);
	p25_sites_flush();
	boot();
	uint8_t n0 = get();
	uint32_t first0 = list[0];
	memcpy(keep, sim_flash_data, FLASH);
	uint32_t u = sim_flash_units();
	note(NET, 3, 3, 7777, -50, true);
	p25_sites_flush();
	uint32_t total = sim_flash_units() - u;
	uint32_t old = 0, new = 0;
	for (uint32_t c = 1; c <= total; c++) {
		memcpy(sim_flash_data, keep, FLASH);
		boot();
		note(NET, 3, 3, 7777, -50, true);
		sim_flash_cut_after(c);
		p25_sites_flush();
		boot();
		uint8_t n = get();
		if (n == n0 && list[0] == first0)
			old++;
		else if (n == n0 + 1u && list[0] == 7777)
			new++;
		else
			CHECK(!"neither the old list nor the new one");
		// and it goes on from there
		note(NET, 3, 4, 8888, -50, true);
		p25_sites_flush();
		boot();
		CHECK(get() >= n && list[0] == 8888);
	}
	printf("cuts: %u, the list before %u, after %u\n", (unsigned)total, (unsigned)old, (unsigned)new);
	CHECK(old > 0 && new > 0);
	// A sector that takes nothing any more is passed over
	format();
	note(NET, 1, 1, 1000, -60, true);
	p25_sites_flush();
	sim_flash_bad_range(AREA + SEC, SEC);
	note(NET, 1, 2, 2000, -60, true);
	p25_sites_flush();
	sim_flash_bad_range(0, 0);
	CHECK(cur == 2);
	boot();
	CHECK(IS(2000, 1000));
	// A damaged newest list: the one before it
	format();
	note(NET, 1, 1, 1000, -60, true);
	p25_sites_flush();
	note(NET, 1, 2, 2000, -60, true);
	p25_sites_flush();
	sim_flash_data[AREA + cur * SEC + REC + 5] ^= 1u;
	boot();
	CHECK(IS(1000));
}

static void test_wear(void)
{
	format();
	uint32_t e0 = 0;
	// A year of driving six hours a day, a save every ten minutes: another site each time
	for (uint32_t k = 0; k < 365u * 36u; k++) {
		uint8_t s = (uint8_t)(k * 37u % 98u);
		note(NET, 1, s, 1000u + s, -60 - (int)(k % 50u), true);
		note(NET, 1, (uint8_t)((s + 1u) % 98u), 1000u + (s + 1u) % 98u, 0, false);
		p25_sites_flush();
		(void)e0;
	}
	uint32_t lo = UINT32_MAX, hi = 0;
	for (uint32_t i = 0; i < NSEC; i++) {
		uint32_t e = sim_flash_erases(AREA + i * SEC);
		lo = e < lo ? e : lo;
		hi = e > hi ? e : hi;
	}
	printf("wear: a year of saves erases each sector %u to %u times\n", (unsigned)lo, (unsigned)hi);
	CHECK(hi - lo <= 1u && hi < 1000u);
	CHECK(p25_sites_count() == 98);
	boot();
	CHECK(get() == 98);
	// More sites than there is room for: the oldest go
	format();
	for (uint32_t k = 0; k < 400; k++) {
		note(NET, (uint8_t)(k >> 8), (uint8_t)k, 1000u + k, -60, true);
		if (k % 10u == 9u)
			p25_sites_flush();
	}
	boot();
	CHECK(get() == P25_SITES_MAX && p25_sites_count() == P25_SITES_MAX);
	CHECK(list[0] == 1399);
	for (uint16_t i = 0; i < P25_SITES_MAX; i++)
		CHECK(list[i] >= 1000u + 400u - 255u - 10u);
}

static void test_forget(void)
{
	format();
	for (uint8_t i = 0; i < 20; i++) {
		note(NET, 1, i, 1000u + i, -60, true);
		p25_sites_flush();
	}
	p25_sites_forget();
	CHECK(get() == 0);
	p25_sites_poll(0, true);
	p25_sites_poll(0, false);
	CHECK(get() == 0 && p25_sites_count() == 0);
	boot();
	CHECK(get() == 0);
	note(NET, 1, 1, 1000, -60, true);
	p25_sites_flush();
	boot();
	CHECK(IS(1000));
	for (uint32_t a = 0; a < AREA; a++)
		CHECK(sim_flash_data[a] == 0xFF || a < 0x10000u);	// nothing outside the area
}

static void test_hunt_order(void)
{
	p25_follow_cc_t cc[3] = { { .hz = 10, .site = 1 }, { .hz = 20, .site = 2 }, { .hz = 30, .site = 3 } };
	uint32_t more[6] = { 40, 50 };
	const uint32_t known[] = { 50, 99, 20, 98 };
	uint8_t n = p25_sites_order(cc, 3, more, 2, 6, known, 4);
	CHECK(n == 4 && cc[0].hz == 50 && cc[1].hz == 20 && cc[1].site == 2 && cc[2].hz == 10 && cc[2].site == 1 && more[0] == 30 &&
	      more[1] == 40 && more[2] == 99 && more[3] == 98);
	CHECK(p25_sites_order(cc, 3, more, n, 5, (const uint32_t[]){ 1, 2, 3 }, 3) == 5 && more[4] == 1);	// no room for all
	p25_follow_cc_t num[2] = { { .hz = 10 }, { .chan = 0x1004 } };
	CHECK(p25_sites_order(num, 2, more, 0, 6, known, 4) == 0 && num[0].hz == 10);
	// Nothing lost or doubled, whatever is known
	srand(3);
	for (int k = 0; k < 2000; k++) {
		p25_follow_cc_t c[32];
		uint32_t m[218], kn[64];
		uint8_t nm = (uint8_t)(rand() % 180), nk = (uint8_t)(rand() % 64), out;
		for (uint8_t i = 0; i < 32; i++)
			c[i] = (p25_follow_cc_t){ .hz = 1u + i };
		for (uint8_t i = 0; i < nm; i++)
			m[i] = 33u + i;
		uint32_t at = 1u + (uint32_t)rand() % 5u;
		for (uint8_t i = 0; i < nk; i++, at += 1u + (uint32_t)rand() % 8u)
			kn[i] = at;
		out = p25_sites_order(c, 32, m, nm, 218, kn, nk);
		static uint8_t seen[1024];
		memset(seen, 0, sizeof seen);
		uint32_t unknown = 0, own = 32u + nm;
		for (uint16_t i = 0; i < 32u + out; i++)
			seen[i < 32 ? c[i].hz : m[i - 32]]++;
		for (uint32_t h = 1; h <= own; h++)
			CHECK(seen[h] == 1);
		for (uint8_t i = 0; i < nk; i++) {
			CHECK(seen[kn[i]] == 1);
			unknown += kn[i] > own;
		}
		CHECK(out == nm + unknown);
		for (uint8_t i = 0; i + unknown < nk && i < 32; i++)
			CHECK(c[i].hz == kn[i]);
	}
}

int main(void)
{
	test_order();
	test_when();
	test_cuts();
	test_wear();
	test_forget();
	test_hunt_order();
	printf(failures ? "p25SitesTest: %d FAILED\n" : "p25SitesTest: all passed\n", failures);
	return failures != 0;
}
