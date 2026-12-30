// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The call log on the data flash (docs/spec/call-recording.md 7): in order, over restarts at every place in a sector, round the
// area more than once, a power cut at every step, cleared
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage/callhist.h"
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
#define PER	128u		// entries of a sector
#define AHEAD	(PER / 2u)
#define SLOTS	(SECTORS * PER)
static const hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x10000u, .openfw_end = 0x20000u, .history_addr = AT, .history_size = SECTORS * 4096u };
const board_t board = { .name = "test", .flash = &sim_flash };

static void boot(void)
{
	sim_flash_power_on();
	CHECK(storage_init());
	callhist_init();
}

static void put_one(uint32_t k)
{
	callhist_put(&(callrec_info_t){ .time = k, .dst = k * 3u, .src = k * 5u, .frames = 50, .codec = 1, .site = 7, .tz = -28 });
	callhist_poll();
}

// The newest entries are calls top, top - 1, ...; how many are whole
static uint32_t check(uint32_t top)
{
	uint32_t last = callhist_last(), n = callhist_count(), k = 0;
	callrec_info_t i;
	for (; k < n && callhist_get(last - k, &i); k++)
		CHECK(i.time == top - k && i.dst == i.time * 3u && i.src == i.time * 5u && i.site == 7 && i.tz == -28);
	return k;
}

// The area as another firmware may leave it: noise, or a real chip's bytes (a read of the whole chip and the address)
static void test_start(const char *file, uint32_t from)
{
	FILE *f = file ? fopen(file, "rb") : NULL;
	CHECK(file == NULL || (f != NULL && fseek(f, (long)from, SEEK_SET) == 0));
	for (uint32_t round = 0; round < 20; round++) {
		if (f == NULL)
			for (uint32_t a = 0; a < SECTORS * 4096u; a++)
				sim_flash_data[AT + a] = (uint8_t)rand();
		else if (fread(sim_flash_data + AT, 1, SECTORS * 4096u, f) != SECTORS * 4096u)
			break;
		boot();
		CHECK(callhist_count() == 0);
		for (uint32_t k = 1; k <= SLOTS + 5u; k++)
			put_one(k);
		boot();
		CHECK(callhist_last() == SLOTS + 5u && check(SLOTS + 5u) == callhist_count() && callhist_count() >= SLOTS - 2u * PER);
	}
	if (f != NULL) fclose(f);
}

int main(int argc, char **argv)
{
	callrec_info_t i;
	sim_flash_create(0x40000u, &map);
	test_start(NULL, 0);
	if (argc == 3)
		test_start(argv[1], (uint32_t)strtoul(argv[2], NULL, 0));
	memset(sim_flash_data + AT, 0x5A, SECTORS * 4096u);	// what was there before
	boot();
	CHECK(callhist_count() == 0 && !callhist_get(1, &i));
	// More than two rounds, a restart after each
	for (uint32_t k = 1; k <= 2u * SLOTS + 77u; k++) {
		put_one(k);
		uint32_t have = check(k), n = callhist_count();
		CHECK(have == n && callhist_last() == k && n >= (k < SLOTS - PER ? k : SLOTS - 2u * PER) && n <= SLOTS);
		boot();
		CHECK(callhist_last() == k && callhist_count() == n && check(k) == n);
	}
	CHECK(!callhist_get(callhist_last() + 1u, &i) && !callhist_get(callhist_last() - callhist_count(), &i));

	// A power cut at every flash step around a sector's end: the calls before it are all there, and the next is kept
	uint32_t cuts = 0;
	for (uint32_t start = AHEAD - 2u; start < PER + 3u; start += start < AHEAD + 2u ? 1u : start < PER - 3u ? PER - 3u - start : 1u) {
		static const uint8_t at[] = { 1, 2, 16, 31, 32, 33, 34 };
		for (unsigned c = 0; c < sizeof at; c++) {
			memset(sim_flash_data + AT, 0xFF, SECTORS * 4096u);
			boot();
			uint32_t base = 3u * PER + start;		// the area has gone round: the next sector holds old calls
			for (uint32_t k = 1; k <= base; k++)
				put_one(k);
			sim_flash_cut_after(at[c]);
			put_one(base + 1u);
			bool was = sim_flash_is_cut();
			cuts += was;
			boot();
			uint32_t last = callhist_last();
			CHECK(last == base || last == base + 1u);
			uint32_t whole = callhist_get(last, &i) ? last : last - 1u;
			uint32_t n = 0;
			while (n < SLOTS - 2u * PER && callhist_get(whole - n, &i) && i.time == whole - n)
				n++;
			CHECK(n >= SLOTS - 2u * PER);
			put_one(5000);
			CHECK(callhist_get(callhist_last(), &i) && i.time == 5000);
			boot();
			CHECK(callhist_get(callhist_last(), &i) && i.time == 5000);
		}
	}
	CHECK(cuts > 10);

	callhist_clear();
	CHECK(callhist_count() == 0);
	callhist_poll();
	put_one(9);
	CHECK(callhist_count() == 1 && check(9) == 1);
	boot();
	CHECK(callhist_count() == 1 && check(9) == 1);
	printf("callhistTest: %s (%u cuts)\n", failures ? "FAILED" : "all passed", cuts);
	return failures != 0;
}
