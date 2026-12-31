// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures on the data flash (core/sstv/sstv_store.h, docs/spec/sstv.md 4)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "board.h"
#include "sim/sim_flash.h"
#include "sstv/sstv_store.h"
#include "storage/storage.h"

static int failures, checks;
#define CHECK(c) do { checks++; if (!(c)) { failures++; if (failures < 30) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
void sstv_store_restart(void);

#define PLACE_B		(SSTV_PLACE_SECTORS * 4096u)
#define MAP_AT		0x100000u
#define MAP_END		0x300000u
#define END		0x3FB000u
static const hal_flash_map_t flash_map = {
	.settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u, .openfw_flash = 0x20000u,
	.openfw_end = MAP_END, .sstv_addr = END - SSTV_AREA_BYTES, .sstv_size = SSTV_AREA_BYTES,
};
const board_t board = { .name = "test", .flash = &sim_flash };
static int locked;
void storage_lock(void) { CHECK(locked++ == 0); }
void storage_unlock(void) { CHECK(--locked == 0); }
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

static void fresh(void)
{
	sim_flash_free();
	sim_flash_create(0x400000u, &flash_map);
	storage_init();
	sstv_store_restart();
}

static void polls(int n)
{
	for (int i = 0; i < n; i++)
		sstv_store_poll(false);
}

static uint8_t dot(uint32_t pic, uint32_t i) { return (uint8_t)(16u + (pic * 31u + i * 7u + i / 960u * 3u) % 220u); }

// A picture as radio_sstv.c hands it over: in parts of 64 bytes
static bool picture(uint32_t tag, uint8_t mode, uint16_t rows, uint8_t flags, bool wait)
{
	sstv_pic_t p = { .time = 1000000u + tag, .hz = 145800000u + tag, .mode = mode, .tz = -28 };
	snprintf(p.from, sizeof p.from, "From %u", (unsigned)tag);
	if (!sstv_store_open(&p))
		return false;
	for (uint16_t r = 0; r < rows; r = (uint16_t)(r + 2u)) {
		for (uint16_t at = 0; at < SSTV_PAIR_BYTES; at = (uint16_t)(at + 64u)) {
			uint8_t b[64];
			for (uint8_t k = 0; k < 64u; k++)
				b[k] = dot(tag, r / 2u * SSTV_PAIR_BYTES + at + k);
			(void)sstv_store_put(r, at, b, 64);
		}
		sstv_store_rows((uint16_t)(r + 2u < rows ? r + 2u : rows));
		if (wait)
			sstv_store_poll(false);
	}
	sstv_store_close(rows, flags, 93);
	return true;
}

// The picture is there, whole
static bool whole(const sstv_pic_t *p)
{
	uint32_t tag = p->time - 1000000u;
	uint8_t y[SSTV_WIDTH], c[SSTV_WIDTH];
	char from[20];
	snprintf(from, sizeof from, "From %u", (unsigned)tag);
	if (p->hz != 145800000u + tag || strcmp(from, p->from) != 0 || p->tz != -28 || p->quality != 93)
		return false;
	for (uint16_t r = 0; r < p->rows; r++) {
		if (!sstv_store_row(p->number, r, y, c))
			return false;
		uint32_t at = r / 2u * SSTV_PAIR_BYTES;
		for (uint16_t x = 0; x < SSTV_WIDTH; x++)
			if (y[x] != dot(tag, at + (r & 1u) * SSTV_WIDTH + x) || c[x] != dot(tag, at + 2u * SSTV_WIDTH + x))
				return false;
	}
	return true;
}

static void check_all(uint32_t newest, uint8_t count)
{
	sstv_pic_t p;
	CHECK(sstv_store_count() == count);
	for (uint8_t i = 0; i < count; i++) {
		CHECK(sstv_store_get(i, &p) && p.time == 1000000u + newest - i && whole(&p));
	}
	CHECK(!sstv_store_get(count, &p));
}

static void test_rounds(void)
{
	sstv_pic_t p;
	fresh();
	CHECK(sstv_store_count() == 0 && !sstv_store_get(0, &p) && !sstv_store_live(&p));
	for (uint32_t t = 1; t <= 27; t++) {	// more than two rounds; every third right after the one before
		if (t % 3u != 0)
			polls(40);
		CHECK(picture(t, (uint8_t)(t % SSTV_MODES), 200, 0, t % 2u != 0));
		polls(1);
		if (t == 5 || t == 11 || t == 12 || t == 27)
			check_all(t, t < 10 ? (uint8_t)t : 10);
	}
	CHECK(sim_flash_violations() == 0);
	CHECK(sstv_store_room() == 10);
	// A start finds them again
	sstv_store_restart();
	CHECK(sstv_store_count() == 0);
	polls(2);
	check_all(27, 10);
	// Nothing outside
	for (uint32_t a = MAP_AT; a < END - SSTV_AREA_BYTES; a++)
		if (sim_flash_data[a] != 0xFF) {
			CHECK(!"written before its area");
			break;
		}
	for (uint32_t a = END; a < 0x400000u; a++)
		if (sim_flash_data[a] != 0xFF) {
			CHECK(!"written after its area");
			break;
		}
	// Idle: nothing more is erased
	polls(60);
	uint32_t before = sim_flash_units();
	polls(200);
	CHECK(sim_flash_units() == before);
}

static void test_live(void)
{
	sstv_pic_t p = { .time = 1000007u, .hz = 1, .mode = SSTV_PD120 }, q;
	uint8_t b[64], y[SSTV_WIDTH], c[SSTV_WIDTH];
	fresh();
	CHECK(picture(6, SSTV_PD120, 248, 0, false));
	CHECK(sstv_store_open(&p) && !sstv_store_open(&p));
	for (uint16_t at = 0; at < SSTV_PAIR_BYTES; at = (uint16_t)(at + 64u)) {
		for (uint8_t k = 0; k < 64u; k++)
			b[k] = dot(7, at + k);
		CHECK(sstv_store_put(0, at, b, 64));
	}
	sstv_store_rows(2);
	CHECK(sstv_store_live(&q) && q.rows == 2 && q.number == 2 && sstv_store_count() == 1);
	CHECK(sstv_store_row(q.number, 1, y, c) && y[5] == dot(7, 325) && c[319] == dot(7, 959));
	CHECK(!sstv_store_put(256, 0, b, 64) && !sstv_store_put(0, 900, b, 64));
	// The one before can be deleted meanwhile, and this one isn't one of the kept yet
	CHECK(sstv_store_delete(1) && !sstv_store_delete(1) && !sstv_store_delete(2) && !sstv_store_delete(0));
	polls(3);
	sstv_store_close(0, 0, 0);		// it was none
	CHECK(sstv_store_count() == 0 && !sstv_store_live(&q) && !sstv_store_row(2, 0, y, c));
	CHECK(!sstv_store_put(0, 0, b, 64));
	sstv_store_close(100, 0, 0);		// nothing is open
	polls(80);
	CHECK(picture(8, SSTV_PD90, 60, SSTV_CUT, false) && sstv_store_get(0, &q) && q.rows == 60 && q.flags == SSTV_CUT && whole(&q));
	CHECK(sim_flash_violations() == 0);
	// Every one deleted in turn, from the middle
	for (uint32_t t = 10; t < 20; t++)
		CHECK(picture(t, SSTV_ROBOT36, 40, 0, false));
	CHECK(sstv_store_count() == 10);
	for (uint8_t n = 10; n > 0; n--) {
		CHECK(sstv_store_get(n / 2u, &q) && sstv_store_delete(q.number) && sstv_store_count() == n - 1u);
		sstv_store_restart();
		polls(1);
		CHECK(sstv_store_count() == n - 1u);
	}
	CHECK(picture(30, SSTV_ROBOT36, 40, 0, false));
	check_all(30, 1);
}

// The power goes at a step: the pictures before are whole, the one being written is there whole or not at all
static void test_cuts(void)
{
	static uint8_t image[0x400000u];
	fresh();
	for (uint32_t t = 1; t <= 10; t++)
		CHECK(picture(t, SSTV_PD120, 40, 0, false));
	polls(1);			// (the first of the spare's sectors)
	memcpy(image, sim_flash_data, sizeof image);
	uint32_t from = sim_flash_units();
	CHECK(picture(11, SSTV_PD120, 40, 0, false));
	polls(60);
	CHECK(picture(12, SSTV_PD120, 40, 0, false));
	polls(60);
	uint32_t steps = sim_flash_units() - from;
	int cuts = 0;
	for (uint32_t at = 1; at < steps; at += at % 19200u < 90u || at % 19200u > 19100u ? 1 : 41) {
		memcpy(sim_flash_data, image, sizeof image);
		sstv_store_restart();
		polls(1);
		sim_flash_cut_after(at);
		(void)picture(11, SSTV_PD120, 40, 0, false);
		polls(60);
		(void)picture(12, SSTV_PD120, 40, 0, false);
		polls(60);
		sim_flash_power_on();
		sim_flash_cut_after(0);
		sstv_store_restart();
		polls(1);
		sstv_pic_t p;
		uint8_t n = sstv_store_count();
		CHECK(n >= 9 && n <= 10);
		uint32_t was = 13;
		for (uint8_t i = 0; i < n; i++) {
			CHECK(sstv_store_get(i, &p) && p.time - 1000000u < was && whole(&p));
			if (i > 0)
				CHECK(p.time - 1000000u == was - 1u);
			was = p.time - 1000000u;
		}
		CHECK(picture(13, SSTV_PD120, 40, 0, false) && sstv_store_get(0, &p) && p.time == 1000013u && whole(&p));
		cuts++;
	}
	CHECK(sim_flash_violations() == 0);
	printf("%d power cuts\n", cuts);
}

static void map(uint32_t len)
{
	const uint8_t h[12] = { 'N', '2', 'M', 'P', 1, 0, 0, 0, (uint8_t)len, (uint8_t)(len >> 8), (uint8_t)(len >> 16), (uint8_t)(len >> 24) };
	memcpy(sim_flash_data + MAP_AT, h, sizeof h);
}

static void test_map(void)
{
	fresh();
	CHECK(sstv_store_low() == END - SSTV_AREA_BYTES);
	for (uint32_t t = 1; t <= 12; t++)
		CHECK(picture(t, SSTV_PD120, 40, 0, false));
	polls(40);
	// A map as big as there is room for, written by a computer
	sstv_store_poll(true);
	map(MAP_END - MAP_AT);
	memset(sim_flash_data + MAP_AT + 12, 0x55, MAP_END - MAP_AT - 12);
	polls(60);
	uint8_t places = (END - MAP_END) / PLACE_B;
	CHECK(sstv_store_room() == places - 1u && sstv_store_low() == END - places * PLACE_B && sstv_store_low() >= MAP_END);
	printf("beside the biggest map: %u pictures\n", sstv_store_room());
	CHECK(sstv_store_count() <= places);
	for (uint32_t t = 21; t <= 40; t++) {
		CHECK(picture(t, SSTV_PD120, 40, 0, false));
		polls(t % 40u);
	}
	check_all(40, sstv_store_room());
	for (uint32_t a = MAP_AT + 12; a < MAP_END; a++)
		if (sim_flash_data[a] != 0x55) {
			CHECK(!"the map is hurt");
			break;
		}
	// A small one
	sstv_store_poll(true);
	map(0x20000u);
	polls(1);
	CHECK(sstv_store_room() == 10);
	// While a picture is being received nothing is looked at again
	sstv_pic_t p = { .time = 5, .mode = SSTV_PD90 };
	CHECK(sstv_store_open(&p));
	sstv_store_poll(true);
	CHECK(sstv_store_live(&p));
	sstv_store_close(0, 0, 0);
}

static void test_bad(void)
{
	sstv_pic_t p;
	fresh();
	// What was there before (recordings): erased where a picture comes
	for (uint32_t a = END - SSTV_AREA_BYTES; a < END; a++)
		sim_flash_data[a] = (uint8_t)(a * 13u >> 3);
	for (uint32_t t = 1; t <= 12; t++)
		CHECK(picture(t, SSTV_PD120, 40, 0, false));
	check_all(12, 10);
	CHECK(sim_flash_violations() == 0);
	// A worn head: the picture isn't kept, nothing hangs, the next is
	polls(60);
	uint32_t spare = 0;
	for (uint32_t k = 0; k <= SSTV_KEPT; k++)
		if (memcmp(sim_flash_data + END - (k + 1u) * PLACE_B, "\xFF\xFF\xFF\xFF", 4) == 0)
			spare = END - (k + 1u) * PLACE_B;
	CHECK(spare != 0);
	sim_flash_bad_range(spare, 64);
	(void)picture(13, SSTV_PD120, 40, 0, false);
	CHECK(sstv_store_get(0, &p) && p.time == 1000012u);
	sim_flash_bad_range(0, 0);
	CHECK(picture(14, SSTV_PD120, 40, 0, false) && sstv_store_get(0, &p) && p.time == 1000014u && whole(&p));
	// Damaged heads are no pictures
	uint32_t number = p.number;
	for (uint32_t k = 0; k <= SSTV_KEPT; k++) {
		uint8_t *h = sim_flash_data + END - (k + 1u) * PLACE_B;
		if (h[4] == (uint8_t)number)
			h[18] ^= 1u;
	}
	sstv_store_restart();
	polls(1);
	CHECK(sstv_store_get(0, &p) && p.number == number - 2u);
	// No area
	static const hal_flash_map_t none = { .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
					      .openfw_flash = 0x20000u, .openfw_end = MAP_END };
	sim_flash_free();
	sim_flash_create(0x400000u, &none);
	storage_init();
	sstv_store_restart();
	polls(3);
	CHECK(!picture(1, SSTV_PD120, 40, 0, false) && sstv_store_room() == 0 && sstv_store_low() == UINT32_MAX && !sstv_store_get(0, &p));
}

int main(void)
{
	test_rounds();
	test_live();
	test_cuts();
	test_map();
	test_bad();
	printf(failures ? "FAILED: %d checks, %d failures\n" : "PASSED: %d checks, %d failures\n", checks, failures);
	return failures != 0;
}
