// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The codeplug store (core/codeplug/cpstore.c, docs/spec/codeplug-store.md) on a simulated NOR flash: opening, records
// and later formats, the contact index, edits and their CRCs, the log going round, damage, and a power cut at every
// step of an edit and of a new codeplug. With a file named: a store the editor made is opened and checked whole
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "codeplug/cpstore.h"
#include "board.h"
#include "storage/storage.h"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}

#define SEC	4096u
#define SIZE	0x200000u
#define A	0x100000u
#define B	0x300000u
#define FLASH	0x600000u

static const hal_flash_map_t map = {
	.settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u,
	.openfw_eeprom = 0, .openfw_flash = 0x20000u, .openfw_end = 0x100000u,
};
static band_t bands[] = { { 136000000, 174000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 1, .power_count = 1, .flash = &sim_flash };

static uint8_t img[SIZE], hdr[SEC];
static uint16_t hdr_len, used;

static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

typedef struct { uint16_t type, rec; uint32_t cap; uint16_t first, sectors; } tab_t;
static tab_t tabs[20];
static unsigned ntabs;

static void table(uint16_t type, uint16_t rec, uint32_t cap)
{
	uint32_t per = SEC / rec;
	tabs[ntabs] = (tab_t){ type, rec, cap, used, (uint16_t)((cap + per - 1u) / per) };
	used = (uint16_t)(used + tabs[ntabs++].sectors);
}

static uint8_t *rec(uint16_t type, uint32_t n)
{
	for (unsigned i = 0; i < ntabs; i++) {
		if (tabs[i].type == type) {
			uint32_t per = SEC / tabs[i].rec;
			return &img[(tabs[i].first + n / per) * SEC + n % per * tabs[i].rec];
		}
	}
	abort();
}

static void seal(void)
{
	for (uint32_t s = 1; s < used; s++) {
		bool none = false;
		for (unsigned i = 0; i < ntabs; i++) {
			none |= (tabs[i].type == CPSTORE_SUMS || tabs[i].type == CPSTORE_LOG || tabs[i].type == CPSTORE_CONTACT_EDITED) &&
				s >= tabs[i].first && s < (uint32_t)tabs[i].first + tabs[i].sectors;
		}
		put32(rec(CPSTORE_SUMS, s), none ? 0 : storage_crc32(0, &img[s * SEC], SEC));
	}
	memset(hdr, 0, sizeof(hdr));
	put32(hdr, CPSTORE_MAGIC);
	put16(&hdr[4], CPSTORE_VERSION);
	hdr_len = (uint16_t)(CPSTORE_HDR + ntabs * CPSTORE_ENTRY);
	put16(&hdr[6], hdr_len);
	put16(&hdr[12], used);
	put16(&hdr[14], ntabs);
	put32(&hdr[16], storage_crc32(0, rec(CPSTORE_SUMS, 0), SEC));
	for (unsigned i = 0; i < ntabs; i++) {
		uint8_t *e = &hdr[CPSTORE_HDR + i * CPSTORE_ENTRY];
		put16(e, tabs[i].type);
		put16(&e[2], tabs[i].rec);
		put32(&e[4], tabs[i].cap);
		put16(&e[8], tabs[i].first);
		put16(&e[10], tabs[i].sectors);
		put16(&e[12], SEC / tabs[i].rec);
	}
	put32(&hdr[hdr_len], storage_crc32(0, hdr, hdr_len));
	hdr_len = (uint16_t)(hdr_len + 4u);
}

// A small store: contact i (from 1) has ID 100 + 10 i, fill marks its channels
static void build(uint8_t fill, uint16_t ch_rec)
{
	memset(img, 0xFF, sizeof(img));
	ntabs = 0;
	used = 1;
	table(CPSTORE_SUMS, 4, 512);
	table(CPSTORE_LOG, SEC, 2);
	table(CPSTORE_CHANNELS, ch_rec, 60);
	table(99, 100, 50);	// a table of a later format
	table(CPSTORE_CONTACTS, 32, 200);
	table(CPSTORE_CONTACT_INDEX, 6, 200);
	table(CPSTORE_CONTACT_EDITED, 2, 2048);
	for (uint32_t i = 0; i < 60; i++) {
		memset(rec(CPSTORE_CHANNELS, i), fill + (int)i, ch_rec);
	}
	for (uint32_t i = 0; i < 150; i++) {
		put32(rec(CPSTORE_CONTACTS, i), 110u + 10u * i);
		put32(rec(CPSTORE_CONTACT_INDEX, i), 110u + 10u * i);
		put16(rec(CPSTORE_CONTACT_INDEX, i) + 4, i + 1u);
	}
	seal();
}

static bool put_all(void)
{
	bool ok = cpstore_new_begin(A, B, SIZE);
	for (uint16_t s = 1; ok && s < used; s++) {
		ok = cpstore_new_put(s, &img[s * SEC]);
	}
	return ok && cpstore_new_commit(hdr, hdr_len);
}

static void fresh(void)
{
	sim_flash_create(FLASH, &map);
	CHECK(storage_init());
	CHECK(!cpstore_open(A, B, SIZE) && !cpstore_active() && cpstore_capacity(CPSTORE_CHANNELS) == 0);
}

static bool all_ok(void)
{
	bool ok = true;
	for (uint16_t s = 0; s < used; s++) {
		ok = ok && cpstore_sector_ok(s);
	}
	return ok;
}

static uint8_t first_byte(uint16_t ch)
{
	uint8_t b = 0;
	CHECK(cpstore_read(CPSTORE_CHANNELS, ch, 0, &b, 1));
	return b;
}

static void test_open(void)
{
	uint8_t b[8];
	fresh();
	build(1, 128);
	CHECK(put_all() && cpstore_seq() == 1 && all_ok());
	CHECK(cpstore_open(A, B, SIZE) && cpstore_seq() == 1 && cpstore_capacity(CPSTORE_CHANNELS) == 60);
	CHECK(first_byte(0) == 1 && first_byte(59) == 60 && !cpstore_read(CPSTORE_CHANNELS, 60, 0, b, 1));
	CHECK(cpstore_capacity(CPSTORE_ZONES) == 0 && !cpstore_read(CPSTORE_ZONES, 0, 0, b, 1));
	// The next one goes to the other copy, with a bigger record a reader here knows less of
	build(100, 200);
	CHECK(put_all() && cpstore_seq() == 2 && first_byte(3) == 103);
	CHECK(cpstore_open(A, B, SIZE) && cpstore_seq() == 2 && first_byte(3) == 103);
	// Its header damaged: the older one is used
	sim_flash_data[B + 40] ^= 1;
	CHECK(cpstore_open(A, B, SIZE) && cpstore_seq() == 1 && first_byte(3) == 4);
	// A shorter record: the bytes it lacks read 0
	build(7, 64);
	CHECK(put_all() && cpstore_read(CPSTORE_CHANNELS, 0, 62, b, 4) && b[0] == 7 && b[1] == 7 && b[2] == 0 && b[3] == 0);
	CHECK(!cpstore_write(CPSTORE_CHANNELS, 0, 62, b, 4));
	// Bad geometry
	CHECK(!cpstore_open(A, A + SEC, SIZE) && !cpstore_open(A, B, SIZE + SEC) && !cpstore_open(A, FLASH - SEC, SIZE));
	// A sector that isn't what SUMS says, or a header cut: no commit, and the active copy stays
	CHECK(cpstore_open(A, B, SIZE));
	uint32_t seq = cpstore_seq();
	build(9, 128);
	img[5 * SEC] ^= 1;
	CHECK(!put_all() && cpstore_seq() == seq && first_byte(0) == 7);
	img[5 * SEC] ^= 1;
	hdr[70] ^= 1;
	CHECK(!put_all() && first_byte(0) == 7 && cpstore_open(A, B, SIZE) && first_byte(0) == 7);
	CHECK(!cpstore_new_put(1, img) && !cpstore_new_commit(hdr, hdr_len));	// nothing begun
	sim_flash_free();
}

static void test_index(void)
{
	uint32_t key;
	uint16_t n;
	fresh();
	build(1, 128);
	CHECK(put_all());
	for (uint32_t i = 0; i < 150; i++) {
		CHECK(cpstore_index_at(cpstore_index_find(110u + 10u * i), &key, &n) && key == 110u + 10u * i && n == i + 1u);
	}
	CHECK(cpstore_index_at(cpstore_index_find(111), &key, &n) && key == 120);
	CHECK(!cpstore_index_at(cpstore_index_find(5000), &key, &n) && !cpstore_index_at(cpstore_index_find(CPSTORE_PRIVATE | 110u), &key, &n));
	uint32_t r = sim_flash_reads();
	(void)cpstore_index_find(700);
	CHECK(sim_flash_reads() - r <= 9);
	uint8_t v[4];
	put32(v, 77);
	CHECK(cpstore_edited(0) == 0 && cpstore_write(CPSTORE_CONTACTS, 4, 0, v, 4) && cpstore_edited(0) == 5 && cpstore_edited(1) == 0);
	put32(v, 78);
	CHECK(cpstore_write(CPSTORE_CONTACTS, 4, 0, v, 4) && cpstore_write(CPSTORE_CONTACTS, 9, 0, v, 4));
	CHECK(cpstore_edited(0) == 5 && cpstore_edited(1) == 10 && cpstore_edited(2) == 0 && all_ok());
	CHECK(!cpstore_write(CPSTORE_CONTACT_INDEX, 0, 0, v, 4) && !cpstore_write(CPSTORE_SUMS, 0, 0, v, 4));
	sim_flash_free();
}

static void test_edits(void)
{
	fresh();
	build(1, 128);
	CHECK(put_all());
	uint32_t before = sim_flash_erases(A + 2 * SEC) + sim_flash_erases(A + 3 * SEC);
	for (unsigned i = 0; i < 3000; i++) {
		uint8_t v = (uint8_t)(i * 7u + 1u);
		if (first_byte((uint16_t)(i % 60u)) == v) {
			continue;
		}
		if (!cpstore_write(CPSTORE_CHANNELS, (uint16_t)(i % 60u), 0, &v, 1)) {
			CHECK(!"write");
			break;
		}
		CHECK(first_byte((uint16_t)(i % 60u)) == v);
	}
	CHECK(all_ok() && cpstore_open(A, B, SIZE) && all_ok());
	uint32_t la = sim_flash_erases(A + 2 * SEC), lb = sim_flash_erases(A + 3 * SEC);
	CHECK(la + lb - before >= 5 && la + lb - before <= 8 && la <= lb + 1 && lb <= la + 1);	// the log goes round
	// The same content again writes nothing
	uint32_t u = sim_flash_units();
	uint8_t v = first_byte(0);
	CHECK(cpstore_write(CPSTORE_CHANNELS, 0, 0, &v, 1) && sim_flash_units() == u);
	// Damage is seen, and a damaged sector isn't edited into looking right
	sim_flash_data[A + 4 * SEC + 1000] ^= 4;
	v++;
	CHECK(!cpstore_sector_ok(4) && cpstore_sector_ok(5) && !cpstore_write(CPSTORE_CHANNELS, 0, 0, &v, 1));
	CHECK(sim_flash_violations() == 0);
	sim_flash_free();
}

// A write that fails with the power on (someone else holds the sector buffer), over and over
static void test_refused(void)
{
	fresh();
	build(1, 128);
	CHECK(put_all());
	uint8_t *b = storage_buffer_acquire();
	for (uint8_t v = 200; v < 206; v++) {
		CHECK(!cpstore_write(CPSTORE_CHANNELS, 0, 0, &v, 1) && all_ok() && first_byte(0) == 1);
	}
	CHECK(b != NULL);
	storage_buffer_release();
	uint8_t v = 210;
	CHECK(cpstore_write(CPSTORE_CHANNELS, 0, 0, &v, 1) && all_ok() && first_byte(0) == 210);
	sim_flash_free();
}

// Cut an edit after every number of steps, twice in a row at the same place; log_full: while the log moves on
static void test_edit_cuts(bool log_full)
{
	static uint8_t start[FLASH];
	fresh();
	build(1, 128);
	CHECK(put_all());
	uint8_t v = 0;
	if (log_full) {
		for (unsigned i = 0; i < 511; i++) {
			v = (uint8_t)(i + 1u);
			CHECK(cpstore_write(CPSTORE_CHANNELS, (uint16_t)(i % 2u * 40u), 1, &v, 1));
		}
	}
	memcpy(start, sim_flash_data, FLASH);
	v = 222;
	uint32_t u = sim_flash_units();
	CHECK(cpstore_write(CPSTORE_CHANNELS, 7, 0, &v, 1));
	u = sim_flash_units() - u;
	unsigned kept = 0, done = 0;
	for (uint32_t cut = 0; cut <= u; cut += cut < 80 || cut + 80 > u ? 1 : 37) {
		memcpy(sim_flash_data, start, FLASH);
		CHECK(cpstore_open(A, B, SIZE));
		for (int again = 0; again < 2; again++) {
			v = (uint8_t)(222 + again);
			sim_flash_cut_after(cut);
			(void)cpstore_write(CPSTORE_CHANNELS, 7, 0, &v, 1);
			sim_flash_cut_after(0);
			sim_flash_power_on();
			CHECK(storage_init() && cpstore_open(A, B, SIZE));
			if (!all_ok()) {
				printf("cut %u, time %d: a good sector looks damaged\n", (unsigned)cut, again + 1);
				failures++;
			}
		}
		uint8_t is = first_byte(7);
		CHECK(is == 8 || is == 222 || is == 223);
		CHECK(first_byte(6) == 7 && first_byte(8) == 9);
		kept += is == 8;
		done += is != 8;
		v = 230;
		CHECK(cpstore_write(CPSTORE_CHANNELS, 7, 0, &v, 1) && first_byte(7) == 230 && all_ok());
	}
	CHECK(kept > 0 && done > 0);
	sim_flash_free();
}

// Every cut starts from the same chip. again: the copy written to holds an older codeplug, whose sectors that are right
// already aren't written, so the write is short; else it is as the stock firmware left it
static void test_new_cuts(bool again)
{
	static uint8_t start[FLASH];
	fresh();
	build(1, 128);
	CHECK(put_all());
	if (again) {
		build(20, 128);
		CHECK(put_all());
	} else {
		memset(sim_flash_data + B, 0x5A, SIZE);
	}
	memcpy(start, sim_flash_data, FLASH);
	CHECK(cpstore_open(A, B, SIZE));
	uint8_t had = first_byte(0);
	uint32_t seq = cpstore_seq(), u = sim_flash_units();
	build(50, 128);
	CHECK(put_all() && first_byte(0) == 50 && cpstore_seq() == seq + 1);
	u = sim_flash_units() - u;
	unsigned was = 0, is_new = 0;
	for (uint32_t cut = 1; cut <= u + 1; cut += cut + 400 > u ? 1 : u / 100 + 1) {
		memcpy(sim_flash_data, start, FLASH);
		CHECK(storage_init() && cpstore_open(A, B, SIZE));
		sim_flash_cut_after(cut);
		(void)put_all();
		sim_flash_cut_after(0);
		sim_flash_power_on();
		CHECK(storage_init() && cpstore_open(A, B, SIZE) && all_ok());
		uint8_t now = first_byte(0);
		CHECK((now == had && cpstore_seq() == seq) || (now == 50 && cpstore_seq() == seq + 1));
		was += now == had;
		is_new += now == 50;
	}
	CHECK(was > 90 && is_new > 0 && sim_flash_violations() == 0);
	sim_flash_free();
}

// A store the editor made (static/js/codeplug/cpstore.js)
static int check_file(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (f == NULL) {
		printf("can't open %s\n", path);
		return 1;
	}
	memset(img, 0xFF, sizeof(img));
	size_t n = fread(img, 1, sizeof(img), f);
	fclose(f);
	fresh();
	used = (uint16_t)(n / SEC);
	hdr_len = (uint16_t)((img[6] | img[7] << 8) + 4);
	memcpy(hdr, img, sizeof(hdr));
	CHECK(n % SEC == 0 && put_all() && all_ok());
	uint32_t key, last = 0;
	uint16_t num, lastn = 0, contacts = 0;
	uint8_t c[24], bits[1];
	for (; cpstore_index_at(contacts, &key, &num); contacts++) {
		CHECK(key > last || (key == last && num > lastn));
		CHECK(cpstore_read(CPSTORE_CONTACTS, (uint16_t)(num - 1u), 0, c, sizeof(c)) && c[0] != 0xFF);
		last = key;
		lastn = num;
	}
	unsigned ch = 0, sys = 0, ent = 0;
	for (uint16_t i = 0; i < cpstore_capacity(CPSTORE_CHANNELS); i++) {
		CHECK(cpstore_read(CPSTORE_CH_USED, 0, i / 8u, bits, 1));
		ch += (bits[0] >> (i % 8u)) & 1u;
	}
	for (uint16_t s = 0; s < cpstore_capacity(CPSTORE_SYSTEMS); s++) {
		uint8_t h[6];
		CHECK(cpstore_read(CPSTORE_SYSTEMS, s, 0, h, sizeof(h)));
		if ((h[0] | h[1] << 8) == 0) {
			continue;
		}
		sys++;
		for (uint16_t e = (uint16_t)(h[4] | h[5] << 8); e != 0 && ent < 5000; ent++) {
			uint8_t v[13];
			CHECK(cpstore_read(CPSTORE_ENTRIES, (uint16_t)(e - 1u), 0, v, sizeof(v)) && v[12] == s);
			e = (uint16_t)(v[2] | v[3] << 8);
		}
	}
	printf("%s: %u sectors, %u channels, %u contacts by ID, %u systems, %u entries\n", failures ? "FAILED" : "ok", used, ch,
	       contacts, sys, ent);
	sim_flash_free();
	return failures != 0;
}

int main(int argc, char **argv)
{
	if (argc > 1) {
		return check_file(argv[1]);
	}
	test_open();
	test_index();
	test_edits();
	test_refused();
	test_edit_cuts(false);
	test_edit_cuts(true);
	test_new_cuts(false);
	test_new_cuts(true);
	printf("cpstoreTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
