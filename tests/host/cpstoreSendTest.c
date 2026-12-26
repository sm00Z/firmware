// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A codeplug store written and read over the fast codeplug protocol (docs/spec/cps-fast.md 13): the whole of it, what is
// refused, a sector that arrived wrong, a power cut at any point, the open-firmware codeplug left alone and the VFO
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cps/cps_fast.h"
#include "cps/cps_lz4.h"
#include "codeplug/codeplug.h"
#include "codeplug/cpstore.h"
#include "settings/settings.h"
#include "storage/storage.h"
#include "debuglink/debuglink_proto.h"
#include "sim/sim_flash.h"

static int failures;
uint32_t hal_millis(void) { return 100; }
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define SEC	4096u
#define SIZE	0x200000u
#define A	0x200000u
#define B	0x400000u
#define FLASH	0x600000u

static const hal_flash_map_t map = {
	.settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u, .openfw_flash = 0x20000u, .openfw_end = 0x1C0000u,
	.store_a = A, .store_b = B, .store_size = SIZE,
};
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

#include "sim/cpstore_make.h"

static uint8_t rep[DL_REPLY_MAX];
static uint32_t now = 1000;

static uint8_t call(const uint8_t *r, size_t n)
{
	memset(rep, 0xEE, sizeof(rep));
	cps_fast_cmd(r, (uint16_t)n, rep, sizeof(rep), now++);
	return rep[0];
}
static uint8_t op(uint8_t o) { return call(&o, 1); }
static uint8_t begin(uint8_t mode) { return call((uint8_t[]){ CPSF_OP_BEGIN, mode }, 2); }
static uint8_t at_op(uint8_t o, uint32_t addr, uint8_t count)
{
	uint8_t r[7] = { o };
	put32(&r[1], addr);
	r[5] = count;
	r[6] = 0;
	return call(r, o == CPSF_OP_SUMS ? 6 : 7);
}
static bool send(uint32_t addr, const uint8_t *data)
{
	static uint8_t z[2 * SEC];
	uint32_t n = cps_lz4_encode(data, SEC, z, 0, sizeof(z));
	uint8_t r[64] = { CPSF_OP_BLOCK };
	put32(&r[1], addr);
	r[5] = CPSF_FMT_LZ4;
	put16(&r[6], n);
	put32(&r[8], storage_crc32(0, data, SEC));
	if (call(r, 12) != DL_ST_OK) {
		return false;
	}
	for (uint32_t o = 0; o < n; ) {
		uint32_t k = n - o < CPSF_DATA_MAX ? n - o : CPSF_DATA_MAX;
		r[0] = CPSF_OP_DATA;
		put16(&r[1], o);
		memcpy(&r[3], z + o, k);
		if (call(r, 3 + k) != DL_ST_OK) {
			return false;
		}
		o += k;
	}
	return op(CPSF_OP_END) == DL_ST_OK;
}
static bool sector(uint32_t s) { return send(CPSF_STORE + s * SEC, &img[s * SEC]); }
static uint8_t finish(void)
{
	if (op(CPSF_OP_COMMIT) != DL_ST_OK) {
		return 0xFF;
	}
	for (unsigned i = 0; i < 2000; i++) {
		cps_fast_tick(now++);
		CHECK(op(CPSF_OP_STATUS) == DL_ST_OK);
		if (rep[1] != CPSF_ST_COMMITTING) {
			break;
		}
	}
	return rep[1];
}
static bool whole(void)
{
	bool ok = begin(CPSF_MODE_STORE) == DL_ST_OK;
	for (uint32_t s = 1; ok && s < used; s++) {
		ok = sector(s);
	}
	return ok && sector(0) && finish() == CPSF_ST_DONE;
}

static void boot(void)
{
	storage_buffer_release();
	CHECK(storage_init());
	cps_fast_resume();
	settings_init();
	codeplug_init();
}

// img again with one channel of that name, VFO A at vfo Hz (0: none)
static void make(const char *name, uint32_t vfo)
{
	channel_t c = { .rx_hz = 155000000, .tx_hz = 155000000, .squelch = 5, .power = CODEPLUG_POWER_DEFAULT, .timeslot = 1 };
	uint8_t r[56];
	empty_store();
	uint32_t ch = 0, use = 0, ee = 0, sums = SEC;
	for (unsigned i = 32; i < (img[6] | (unsigned)img[7] << 8); i += 16) {
		uint32_t first = (img[i + 8] | (uint32_t)img[i + 9] << 8) * SEC;
		ch = img[i] == CPSTORE_CHANNELS ? first : ch;
		use = img[i] == CPSTORE_CH_USED ? first : use;
		ee = img[i] == CPSTORE_EEPROM ? first : ee;
	}
	snprintf(c.name, sizeof(c.name), "%s", name);
	codeplug_openfw_encode(&c, r);
	memcpy(&img[ch], r, sizeof(r));
	img[use] = 1;
	if (vfo != 0) {
		c.rx_hz = c.tx_hz = vfo;
		codeplug_openfw_encode(&c, r);
		memcpy(&img[ee + 0x7590], r, sizeof(r));
	}
	uint32_t s[] = { ch / SEC, use / SEC, ee / SEC + 7 };
	for (unsigned i = 0; i < 3; i++) {
		put32(&img[sums + 4 * s[i]], storage_crc32(0, &img[s[i] * SEC], SEC));
	}
	uint32_t n = img[6] | (uint32_t)img[7] << 8;
	put32(&img[16], storage_crc32(0, &img[sums], SEC));
	put32(&img[n], storage_crc32(0, img, n));
}
static bool named(const char *name)
{
	channel_t c;
	return cpstore_active() && codeplug_channel(1, &c) && strcmp(c.name, name) == 0;
}

static void test_transfer(void)
{
	sim_flash_create(FLASH, &map);
	boot();
	CHECK(op(CPSF_OP_INFO) == DL_ST_OK && (rep[2] & 12) == 4 && rep[27] == 0 && rep[28] == 2 && rep[29] == 0);
	// ... and the most a codeplug may hold: channels, zones, contacts, lists, a list's contacts
	CHECK(rep[51] == 0xEE && (rep[35] | rep[36] << 8) == CODEPLUG_CHANNELS_MAX && (rep[37] | rep[38] << 8) == CODEPLUG_ZONES_MAX);
	CHECK((rep[39] | rep[40] << 8) == CODEPLUG_CONTACTS_MAX && (rep[41] | rep[42] << 8) == CODEPLUG_LISTS_MAX);
	CHECK((rep[43] | rep[44] << 8) == CODEPLUG_LIST_LEN && (rep[47] | rep[48] << 8) == 4096);
	CHECK(at_op(CPSF_OP_SUMS, CPSF_STORE, 1) == DL_ST_REFUSED && rep[1] == CPSF_R_RANGE);
	CHECK(at_op(CPSF_OP_SUMS, 0, 16) == DL_ST_OK);
	// The open-firmware codeplug can be written while no store is in use, and never inside the store's areas
	static uint8_t b[SEC];
	memset(b, 0x5A, sizeof(b));
	CHECK(begin(CPSF_MODE_DIRECT) == DL_ST_OK && send(0x20000 + 0x7B000, b) && !sector(3) && rep[1] == CPSF_R_RANGE);
	CHECK(op(CPSF_OP_COMMIT) == DL_ST_OK);
	static uint8_t before[A];
	memcpy(before, sim_flash_data, A);

	make("One", 0);
	uint32_t serial = codeplug_serial();
	CHECK(whole() && named("One") && codeplug_serial() != serial);
	CHECK(op(CPSF_OP_INFO) == DL_ST_OK && (rep[2] & 12) == 12 && (rep[29] | rep[30] << 8) == used);
	// Read back: every sector but the header as sent
	for (uint32_t s = 1; s < used; s++) {
		CHECK(at_op(CPSF_OP_SUMS, CPSF_STORE + s * SEC, 1) == DL_ST_OK);
		CHECK((rep[8] | rep[9] << 8 | rep[10] << 16 | (uint32_t)rep[11] << 24) == storage_crc32(0, &img[s * SEC], SEC));
	}
	CHECK(at_op(CPSF_OP_READ, CPSF_STORE, 0) == DL_ST_OK);
	CHECK(at_op(CPSF_OP_READ, CPSF_STORE + used * SEC, 0) == DL_ST_REFUSED);
	// Now the open-firmware codeplug is neither shown nor written; what isn't codeplug still is (the ID database)
	static const uint32_t old[] = { 0, 0x7000, 0xE000, 0x9B000, 0xAE000 };
	CHECK(begin(CPSF_MODE_DIRECT) == DL_ST_OK);
	for (unsigned i = 0; i < 5; i++) {
		CHECK(at_op(CPSF_OP_READ, old[i], 0) == DL_ST_REFUSED && rep[1] == CPSF_R_STORE);
		CHECK(!send(old[i], b) && rep[1] == CPSF_R_STORE);
	}
	CHECK(at_op(CPSF_OP_READ, 0x50000, 0) == DL_ST_OK && send(0x50000, b) && op(CPSF_OP_COMMIT) == DL_ST_OK);
	memset(&before[0x50000], 0x5A, SEC);
	bool kept = true;
	for (uint32_t i = 0; i < A; i++) {
		kept = kept && (sim_flash_data[i] == before[i] || (i >= 0x11000 && i < 0x1B000));
	}
	CHECK(kept && named("One"));

	// The next one goes to the other copy. What is wrong is refused and "One" stays
	make("Two", 0);
	CHECK(begin(CPSF_MODE_STORE) == DL_ST_OK && op(CPSF_OP_COMMIT) == DL_ST_REFUSED && rep[1] == CPSF_R_STATE);
	CHECK(!send(0x50000, b) && rep[1] == CPSF_R_RANGE && !send(CPSF_STORE + SIZE, b) && rep[1] == CPSF_R_RANGE);
	for (uint32_t s = 1; s < used; s++) {
		CHECK(sector(s));
	}
	CHECK(send(CPSF_STORE + 40 * SEC, b));		// a sector that isn't what SUMS says
	CHECK(sector(0) && finish() == CPSF_ST_FAILED && named("One"));
	boot();
	CHECK(named("One"));
	CHECK(begin(CPSF_MODE_STORE) == DL_ST_OK && sector(1) && sector(0));	// most of it missing
	CHECK(finish() == CPSF_ST_FAILED && named("One"));
	CHECK(begin(CPSF_MODE_STORE) == DL_ST_OK && sector(1) && sector(0) && op(CPSF_OP_ABORT) == DL_ST_OK);
	CHECK(storage_buffer_acquire() != NULL);
	storage_buffer_release();
	CHECK(begin(CPSF_MODE_STORE) == DL_ST_OK && sector(0));
	now += CPSF_SESSION_MS + 1;
	cps_fast_tick(now);
	CHECK(storage_buffer_acquire() != NULL);	// (the PC went away)
	storage_buffer_release();
	CHECK(whole() && named("Two"));
	boot();
	CHECK(named("Two"));
	sim_flash_free();
}

static uint32_t vfo_hz(void)
{
	static settings_t st;
	settings_read(&st);
	return st.vfo_rx_hz;
}

// VFO A follows an edit on the PC, and only that
static void test_vfo(void)
{
	sim_flash_create(FLASH, &map);
	boot();
	make("V", 151000000);
	CHECK(whole() && vfo_hz() == 151000000);
	settings_begin()->vfo_rx_hz = 152000000;	// tuned on the radio
	settings_end(now);
	CHECK(whole() && vfo_hz() == 152000000);
	make("V", 153000000);
	CHECK(whole() && vfo_hz() == 153000000);
	sim_flash_free();
}

static void test_cuts(void)
{
	static uint8_t start[FLASH];
	sim_flash_create(FLASH, &map);
	boot();
	make("Old", 0);
	CHECK(whole());
	memcpy(start, sim_flash_data, FLASH);
	make("New", 0);
	uint32_t from = sim_flash_units();
	CHECK(whole() && named("New"));
	uint32_t n = sim_flash_units() - from;
	unsigned was = 0, is = 0;
	for (uint32_t cut = 1; cut <= n + 1; cut += cut + 80 > n || cut < 20 ? 1 : n / 60) {
		memcpy(sim_flash_data, start, FLASH);
		boot();
		sim_flash_cut_after(cut - 1);
		(void)whole();
		sim_flash_cut_after(0);
		sim_flash_power_on();
		op(CPSF_OP_ABORT);
		boot();
		was += named("Old");
		is += named("New");
		if (!named("Old") && !named("New")) {
			printf("cut at %u of %u: neither\n", (unsigned)cut, (unsigned)n);
			failures++;
		}
	}
	CHECK(was > 60 && is > 0);
	sim_flash_free();
}

int main(void)
{
	test_transfer();
	test_vfo();
	test_cuts();
	printf("cpstoreSendTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
