// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The radio's own data after the codeplug store (docs/spec/codeplug-store.md 9, settings-store.md 1.1): the settings taken
// over from where earlier firmware kept them, over the stock firmware's data, with a power cut at every step; the journals
// used in turn, their wear, a worn one and cuts; and what earlier firmware left erased only once the store is whole and
// the settings are saved, with the ID database and the calibration copy between them left alone
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codeplug/codeplug.h"
#include "codeplug/cpstore.h"
#include "codeplug/cpstore_old.h"
#include "settings/settings.h"
#include "board.h"
#include "storage/storage.h"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define SEC	4096u
#define SIZE	0x200000u
#define A	0x280000u
#define B	0x480000u
#define FLASH	0x800000u
#define RING	0x680000u
#define JOUR	0x690000u
#define EE	0x700000u
#define CAL	0x710000u
#define OLDRING	0x711000u
#define OLDJOUR	0x719000u
#define FL	0x720000u
#define PLACES	.openfw_eeprom = EE, .openfw_flash = FL, .openfw_end = FLASH, .store_a = A, .store_b = B, .store_size = SIZE

static const hal_flash_map_t map_old = { .settings_addr = OLDRING, .settings_size = 0x8000u, .journal_addr = OLDJOUR, PLACES };
static const hal_flash_map_t map_new = { .settings_addr = RING, .settings_size = 0x10000u, .journal_addr = JOUR,
	.journal_size = 0x10000u, .old_settings_addr = OLDRING, .old_settings_size = 0x8000u, .old_journal_addr = OLDJOUR, PLACES };
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

#include "sim/cpstore_make.h"

static uint8_t keep[FLASH];	// a flash to start from

static void restore(const hal_flash_map_t *map)
{
	sim_flash_create(FLASH, map);
	memcpy(sim_flash_data, keep, FLASH);
}

static bool boot(void)
{
	sim_flash_power_on();
	bool ok = storage_init();
	settings_init();
	codeplug_init();
	return ok;
}

static void set_volume(uint8_t mark)
{
	settings_t *s = settings_begin();
	s->brightness = mark;
	settings_end(0);
	settings_flush();
}

static uint8_t volume(void)
{
	settings_t s;
	settings_read(&s);
	return s.brightness;
}

// A flash as firmware before the move left it: noise where the stock firmware's data was, some settings, a codeplug, and
// an ID database and a calibration copy in between
static void make_old(void)
{
	sim_flash_create(FLASH, &map_old);
	srand(5);
	for (uint32_t a = A; a < EE; a++) {
		sim_flash_data[a] = (uint8_t)rand();
	}
	memset(&sim_flash_data[EE], 0x42, 0x10000u);
	memset(&sim_flash_data[CAL], 0x5A, SEC);
	memset(&sim_flash_data[FL], 0x33, FLASH - FL);
	boot();
	for (uint8_t k = 1; k <= 75; k++) {
		set_volume(k);
	}
	memcpy(keep, sim_flash_data, FLASH);
}

static bool store_write(void)
{
	bool ok = cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < used; s++) {
		ok = cpstore_new_put(s, &img[s * SEC]);
	}
	return ok && cpstore_new_commit(img, (uint16_t)((img[6] | img[7] << 8) + 4));
}

static void test_move(void)
{
	make_old();
	restore(&map_new);
	uint32_t u = sim_flash_units();
	CHECK(boot() && volume() == 75 && !settings_stored());
	settings_poll(100000);
	CHECK(settings_stored());
	const uint32_t total = sim_flash_units() - u;
	CHECK(memcmp(&sim_flash_data[EE], &keep[EE], FLASH - EE) == 0);	// nothing of the old place changed
	CHECK(boot() && volume() == 75 && settings_stored());
	set_volume(9);
	CHECK(boot() && volume() == 9);

	for (uint32_t cut = 1; cut <= total; cut++) {
		restore(&map_new);
		sim_flash_cut_after(cut);
		if (storage_init()) {
			settings_init();
			settings_poll(100000);
		}
		CHECK(boot() && volume() == 75);
		// the setting is changed before the save of the move is made again
		set_volume(33);
		CHECK(settings_stored() && boot() && volume() == 33 && settings_stored());
		if (failures) {
			printf("(cut after %u of %u)\n", cut, total);
			return;
		}
	}
	CHECK(sim_flash_violations() == 0);
	printf("settings moved: %u cuts, always the settings as they were\n", total);

	// Another firmware's data in the old place: hands off, as before
	memset(&keep[OLDRING], 0x77, 0x8000u);
	restore(&map_new);
	CHECK(!boot() && storage_region() == STORAGE_REGION_FOREIGN && memcmp(sim_flash_data, keep, FLASH) == 0);
	// A blank old place (a radio straight from the stock firmware): the new one is taken
	memset(&keep[OLDRING], 0xFF, 0xA000u);
	restore(&map_new);
	CHECK(boot() && settings_flush());
	set_volume(12);
	CHECK(boot() && volume() == 12);
}

// A rewrite that a cut left in the old journal is finished before the move
static void test_old_journal(void)
{
	uint8_t was[SEC], now[SEC];
	unsigned olds = 0, news = 0;
	make_old();
	memset(was, 0x42, SEC);
	memset(now, 0x24, SEC);
	for (uint32_t cut = 4097; cut < 3u * SEC + 40u; cut += cut % 700 < 40 ? 1 : 131) {
		restore(&map_old);
		boot();
		sim_flash_cut_after(cut);
		storage_sector_write(EE + 2 * SEC, now);
		sim_flash.map = &map_new;
		CHECK(boot() && volume() == 75);
		bool n = memcmp(&sim_flash_data[EE + 2 * SEC], now, SEC) == 0;
		CHECK(n || memcmp(&sim_flash_data[EE + 2 * SEC], was, SEC) == 0);
		news += n;
		olds += !n;
	}
	CHECK(olds > 0 && news > 0);
}

static void test_turns(void)
{
	static uint8_t want[8 * SEC];
	const uint32_t at = A + 0x10000u;
	make_old();
	restore(&map_new);
	boot();
	memcpy(want, &sim_flash_data[at], sizeof(want));
	uint8_t b[600];
	srand(1);
	for (unsigned k = 0; k < 800; k++) {	// edits of both kinds, starts in between
		uint32_t off = (uint32_t)rand() % (sizeof(want) - sizeof(b));
		if (k % 3 == 0) {
			off &= ~(SEC - 1u);
			memset(&want[off], (int)k, SEC);
			CHECK(storage_sector_write(at + off, &want[off]));
		} else {
			memset(b, (int)k, sizeof(b));
			memcpy(&want[off], b, sizeof(b));
			CHECK(storage_write(at + off, b, sizeof(b)));
		}
		if (k % 7 == 0) {
			CHECK(boot());
		}
		if (memcmp(want, &sim_flash_data[at], sizeof(want)) != 0) {
			CHECK(!"an edit undone or lost");
			return;
		}
	}
	uint32_t least = ~0u, most = 0;
	for (uint32_t a = JOUR; a < JOUR + 0x10000u; a += 2 * SEC) {
		uint32_t e = sim_flash_erases(a);
		least = e < least ? e : least;
		most = e > most ? e : most;
	}
	printf("journals: 800 edits, each erased %u to %u times\n", least, most);
	CHECK(least >= 99 && most <= 101 && sim_flash_violations() == 0);

	// One that takes no more writes is passed over, wherever the turn is
	sim_flash_bad_range(JOUR + 3 * 2 * SEC, 2 * SEC);
	for (unsigned k = 0; k < 40; k++) {
		memset(b, (int)(k + 1), sizeof(b));
		memcpy(&want[SEC - 300], b, sizeof(b));
		CHECK(storage_write(at + SEC - 300, b, sizeof(b)));
		memset(&want[2 * SEC], (int)(k + 7), SEC);
		CHECK(storage_sector_write(at + 2 * SEC, &want[2 * SEC]));
	}
	sim_flash_bad_range(0, 0);
	CHECK(boot() && memcmp(want, &sim_flash_data[at], sizeof(want)) == 0);

	// A cut anywhere in an edit, from each place of the turn: done or not done, and the earlier ones never undone
	unsigned olds = 0, news = 0;
	memcpy(keep, sim_flash_data, FLASH);
	for (unsigned kind = 0; kind < 2; kind++) {
		for (uint32_t cut = 1; cut < 5u * SEC; cut += cut % 1024 < 60 ? 1 : 97) {
			static uint8_t was[8 * SEC], now[8 * SEC];
			restore(&map_new);
			boot();
			for (unsigned k = 0; k < cut % 9; k++) {
				memset(b, (int)(k + 90), sizeof(b));
				storage_write(at + SEC - 300, b, sizeof(b));	// the same two sectors as the one that is cut
			}
			memcpy(was, &sim_flash_data[at], sizeof(was));
			memcpy(now, was, sizeof(now));
			memset(b, 0xC3, sizeof(b));
			sim_flash_cut_after(cut);
			if (kind == 0) {
				memcpy(&now[SEC - 200], b, sizeof(b));
				storage_write(at + SEC - 200, b, sizeof(b));
			} else {
				memset(&now[SEC], 0xC3, SEC);
				storage_sector_write(at + SEC, &now[SEC]);
			}
			CHECK(boot());
			bool n = memcmp(&sim_flash_data[at], now, sizeof(now)) == 0;
			CHECK(n || memcmp(&sim_flash_data[at], was, sizeof(was)) == 0);
			news += n;
			olds += !n;
		}
	}
	printf("journals: cuts %u, not done %u, done %u\n", olds + news, olds, news);
	CHECK(olds > 20 && news > 20);

	// An edit that fails half way (the target is worn), then others: the start after them doesn't bring it back
	restore(&map_new);
	boot();
	sim_flash_bad_range(at, SEC);
	memset(b, 0x11, sizeof(b));
	CHECK(!storage_write(at + 100, b, sizeof(b)));
	sim_flash_bad_range(0, 0);
	memset(b, 0x22, sizeof(b));
	memcpy(want, keep + at, sizeof(want));
	memset(want, 0x22, SEC);
	CHECK(storage_sector_write(at, want));
	CHECK(boot() && memcmp(want, &sim_flash_data[at], SEC) == 0);
}

static bool blank_at(uint32_t a, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		if (sim_flash_data[a + i] != 0xFF) {
			return false;
		}
	}
	return true;
}

static bool old_gone(void)
{
	return blank_at(EE, 0x10000u) && blank_at(FL + 0x7B000u, 0x14000u) && blank_at(OLDRING, 0xA000u);
}

static bool others_kept(void)
{
	return memcmp(&sim_flash_data[CAL], &keep[CAL], SEC) == 0 && memcmp(&sim_flash_data[FL], &keep[FL], 0x7B000u) == 0 &&
	       memcmp(&sim_flash_data[FL + 0x8F000u], &keep[FL + 0x8F000u], FLASH - FL - 0x8F000u) == 0;
}

static cpstore_old_t polls(unsigned n)
{
	cpstore_old_t s = CPSTORE_OLD_NONE;
	while (n-- > 0) {
		s = cpstore_old_poll();
	}
	return s;
}

// cpstore_old.c keeps what it saw since the start in statics: each run of it is a process of its own
#include <sys/wait.h>
#include <unistd.h>
static bool apart(bool (*fn)(uint32_t), uint32_t arg)
{
	fflush(stdout);
	pid_t p = fork();
	if (p == 0) {
		failures = 0;
		bool ok = fn(arg) && failures == 0;
		fflush(stdout);
		_exit(ok ? 0 : 1);
	}
	int st = 1;
	waitpid(p, &st, 0);
	return st == 0;
}

static bool run_no_store(uint32_t arg)
{
	(void)arg;
	make_old();
	restore(&map_new);
	boot();
	settings_flush();
	CHECK(polls(2000) == CPSTORE_OLD_WAIT && memcmp(&sim_flash_data[EE], &keep[EE], FLASH - EE) == 0);
	// the store is written while the radio runs: then it goes
	store_begin();
	store_finish();
	CHECK(store_write());
	codeplug_reload();
	CHECK(polls(700) == CPSTORE_OLD_NONE && old_gone() && others_kept());
	return true;
}

static bool run_unsaved(uint32_t arg)
{
	(void)arg;
	boot();
	CHECK(cpstore_active() && !settings_stored());
	CHECK(polls(700) == CPSTORE_OLD_WAIT && memcmp(&sim_flash_data[EE], &keep[EE], FLASH - EE) == 0);
	settings_poll(100000);
	CHECK(polls(700) == CPSTORE_OLD_NONE && old_gone() && others_kept());
	return true;
}

static bool run_damaged(uint32_t arg)
{
	boot();
	settings_poll(100000);
	sim_flash_data[cpstore_sector_addr(arg) + 77] ^= 0x10;
	CHECK(polls(2000) == CPSTORE_OLD_KEPT && memcmp(&sim_flash_data[EE], &keep[EE], FLASH - EE) == 0);
	return true;
}

static uint8_t *shared_n;
static bool run_cut(uint32_t arg)
{
	if (arg != 0) {
		restore(&map_new);
		boot();
		settings_poll(100000);
		sim_flash_cut_after(arg);
		polls(700);
		if (!sim_flash_is_cut()) {
			*shared_n = 1;
		}
		FILE *f = fopen("cpstoreOldTest.tmp", "wb");
		CHECK(f != NULL && fwrite(sim_flash_data, 1, FLASH, f) == FLASH);
		fclose(f);
		return true;
	}
	FILE *f = fopen("cpstoreOldTest.tmp", "rb");
	sim_flash_create(FLASH, &map_new);
	CHECK(f != NULL && fread(sim_flash_data, 1, FLASH, f) == FLASH);
	fclose(f);
	CHECK(boot() && volume() == 75 && cpstore_active());
	// (a cut in the very last erase can leave half a sector of the old ring, with no whole record in it)
	CHECK(polls(700) == CPSTORE_OLD_NONE && others_kept() && blank_at(EE, 0x10000u) && blank_at(FL + 0x7B000u, 0x14000u) &&
	      (old_gone() || !storage_ring_held(OLDRING, 0x8000u)));
	CHECK(boot() && volume() == 75 && cpstore_active());
	return true;
}

#include <sys/mman.h>
static void test_release(void)
{
	CHECK(apart(run_no_store, 0));
	make_old();
	restore(&map_old);
	boot();
	store_begin();
	store_finish();
	CHECK(store_write());
	memcpy(keep, sim_flash_data, FLASH);
	restore(&map_new);
	CHECK(apart(run_unsaved, 0));
	CHECK(apart(run_damaged, 20) && apart(run_damaged, (uint32_t)used - 3u));
	shared_n = mmap(NULL, 1, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	unsigned cuts = 0;
	for (uint32_t cut = 1; *shared_n == 0 && cut < 200 && failures == 0; cut++, cuts++) {
		CHECK(apart(run_cut, cut) && apart(run_cut, 0));
	}
	remove("cpstoreOldTest.tmp");
	printf("release: %u cuts, finished at the next start each time\n", cuts);
	CHECK(cuts == 44);
}

int main(void)
{
	test_move();
	test_old_journal();
	test_turns();
	test_release();
	printf(failures ? "%d FAILED\n" : "cpstoreOldTest: all passed\n", failures);
	return failures != 0;
}
