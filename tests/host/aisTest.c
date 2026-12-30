// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 lyra XE1POC
// Copyright (c) 2026 The sm00Z Authors (changes)
// The boats (docs/spec/ais.md): the receiver against noise, offsets and either polarity (from lyra XE1POC's
// experimental/ais/test_ais_rx.c), the list of who was heard, and that list kept on the data flash over power cuts
#include <stdio.h>
#include "ais_signal.h"
#include "ais/ais_list.h"
#include "storage/heardlog.h"
#include "storage/storage.h"
#include "sim/sim_flash.h"
#include "board.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); if (++failures > 20) exit(1); } } while (0)

static int locks;
void storage_lock(void) { CHECK(locks++ == 0); }
void storage_unlock(void) { CHECK(--locks == 0); }
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}
#define HEARD	0x20000u
static const hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x10000u, .openfw_end = 0x20000u, .heard_addr = HEARD, .heard_size = 0x4000u };
const board_t board = { .name = "test", .flash = &sim_flash };

static struct { ais_rx_t *r; bool got; } to;
static void each(void *ctx, int x) { (void)ctx; to.got |= ais_sample(to.r, x); }
static bool receive(ais_rx_t *r, double cn, double offset, int sign, unsigned shift)
{
	to.r = r;
	to.got = false;
	atx_noisy(cn, offset, sign, shift, each, NULL);
	return to.got;
}

static void receiver(void)
{
	ais_rx_t r;
	ais_station_t s;
	uint8_t pos[21], stat[53], part[21], b18[21] = { 0 };
	memset(&r, 0, sizeof r);
	ais_reset(&r);
	atx_position(pos, 224123450, 7, 114, 422406000, -87207000, 2451);
	atx_voyage(stat, 224123450, "EA1234", "PINE HARBOR", 30, "CEDAR");
	atx_field(b18, 0, 6, 18); atx_field(b18, 8, 30, 224999001); atx_field(b18, 46, 10, 1023); atx_field(b18, 57, 28, 181 * 600000);
	atx_field(b18, 85, 27, 91 * 600000); atx_field(b18, 112, 12, 3600);
	atx_small(part, 224999001, "MESA 2");
	ais_new(&s, 224123450);
	for (int sign = -1; sign <= 1; sign += 2)	// either way up, off frequency, at any instant
		for (int off = -900; off <= 900; off += 900)
			for (unsigned shift = 0; shift < 30; shift += 7) {
				atx_burst(pos, sizeof pos, 0);
				CHECK(receive(&r, 40, off, sign, shift) && r.len == sizeof pos && !memcmp(r.frame, pos, sizeof pos));
				atx_burst(stat, sizeof stat, 0);
				CHECK(receive(&r, 40, off, sign, shift) && r.len == sizeof stat);
			}
	CHECK(r.bad == 0);
	CHECK(ais_take(pos, sizeof pos, &s) && s.status == 7 && s.speed == 114 && s.course == 2451);
	CHECK(abs(s.lat_e7 - 422406000) < 20 && abs(s.lon_e7 + 87207000) < 20);
	CHECK(ais_take(stat, sizeof stat, &s) && !strcmp(s.name, "PINE HARBOR") && !strcmp(s.call, "EA1234"));
	CHECK(!strcmp(s.dest, "CEDAR") && s.type == 30 && s.speed == 114 && ais_mmsi(pos) == 224123450);
	ais_new(&s, 224999001);
	CHECK(ais_take(b18, sizeof b18, &s) && s.lat_e7 == AIS_NO_POS && s.speed == AIS_NO_SPEED && s.kind == AIS_SHIP_B);
	CHECK(ais_take(part, sizeof part, &s) && !strcmp(s.name, "MESA 2"));
	CHECK(!ais_take(pos, 10, &s));
	uint16_t good = r.good;
	atx_burst(pos, sizeof pos, 0x10);	// damaged: counted, not given
	CHECK(!receive(&r, 40, 0, 1, 0) && r.bad == 1 && r.good == good);
	srand(1);
	for (int cn = 12; cn <= 16; cn += 4) {
		unsigned ok = 0, okl = 0;
		for (unsigned i = 0; i < 60; i++) {
			atx_burst(pos, sizeof pos, 0);
			ok += receive(&r, cn, 300, 1, (unsigned)rand() % 30u);
			atx_burst(stat, sizeof stat, 0);
			okl += receive(&r, cn, 300, 1, (unsigned)rand() % 30u);
		}
		printf("C/N %d dB: positions %u of 60, names %u of 60\n", cn, ok, okl);
		CHECK(cn < 16 || (ok >= 58 && okl >= 57));
	}
	r.good = r.bad = 0;
	for (unsigned i = 0; i < 32000u * 120u; i++) {	// two minutes of noise: no message comes out of it
		int x = (int)(9000 * atx_gauss());
		CHECK(!ais_sample(&r, x > 32767 ? 32767 : x < -32768 ? -32768 : x));
	}
}

static int16_t pcm[8000];
static bool say(ais_list_t *l, const uint8_t *msg, unsigned len, uint32_t now)
{
	return ais_list_feed(l, pcm, atx_message(msg, len, pcm, sizeof pcm / sizeof pcm[0]), now);
}

static void list(void)
{
	static ais_list_t l;
	ais_station_t s;
	uint8_t pos[21], stat[53];
	ais_list_init(&l, 1000);
	CHECK(ais_list_count(&l) == 0 && !ais_list_at(&l, 0, &s) && !ais_list_find(&l, 0, &s));
	for (uint32_t k = 0; k < AIS_KEPT + 4u; k++) {	// more than fit: the first ones go
		atx_position(pos, 366000001u + k, 0, 50, 390000000, -940000000, 900);
		CHECK(say(&l, pos, sizeof pos, 2000u + k * 1000u));
		CHECK(ais_list_at(&l, 0, &s) && s.mmsi == 366000001u + k && ais_list_count(&l) == (k < AIS_KEPT ? k + 1u : AIS_KEPT));
	}
	for (uint8_t i = 0; i < AIS_KEPT; i++)
		CHECK(ais_list_at(&l, i, &s) && s.mmsi == 366000004u + AIS_KEPT - i);
	CHECK(!ais_list_at(&l, AIS_KEPT, &s) && !ais_list_find(&l, 366000004u, &s) && ais_list_find(&l, 366000005u, &s));
	// Its name comes later: the same place, and the front of the list
	atx_voyage(stat, 366000010u, "WX1", "CEDAR STAR", 70, "HARBOR");
	CHECK(say(&l, stat, sizeof stat, 100000) && ais_list_at(&l, 0, &s) && s.mmsi == 366000010u && !strcmp(s.name, "CEDAR STAR") &&
	      s.speed == 50 && ais_list_count(&l) == AIS_KEPT);
	// Two heard at the same moment are both listed once
	atx_position(pos, 366000011u, 0, 0, 390000000, -940000000, 900);
	CHECK(say(&l, pos, sizeof pos, 100000));
	ais_station_t t;
	CHECK(ais_list_at(&l, 0, &s) && ais_list_at(&l, 1, &t) && s.mmsi != t.mmsi && s.ms == t.ms);

	// Read back after 10 minutes away: heard so long ago more; past 12 hours gone
	static ais_station_t kept[AIS_KEPT];
	memcpy(kept, l.st, sizeof kept);
	ais_list_init(&l, 500);
	memcpy(l.st, kept, sizeof kept);
	ais_list_restored(&l, sizeof kept, 160000, 600, 500);
	CHECK(ais_list_count(&l) == AIS_KEPT && ais_list_find(&l, 366000010u, &s) && 500u - s.ms == 660000u && !s.old);
	CHECK(ais_list_at(&l, 2, &s) && s.mmsi == 366000004u + AIS_KEPT);
	memcpy(l.st, kept, sizeof kept);
	ais_list_restored(&l, sizeof kept, 160000, AIS_GONE_S - 60u, 500);
	CHECK(ais_list_count(&l) == 2);		// the two of a minute before it was kept
	memcpy(l.st, kept, sizeof kept);
	ais_list_restored(&l, sizeof kept, 160000, AIS_GONE_S + 1u, 500);
	CHECK(ais_list_count(&l) == 0);
	// How long isn't known: they stay, behind whatever comes in, and the first to go
	memcpy(l.st, kept, sizeof kept);
	ais_list_restored(&l, sizeof kept, 160000, UINT32_MAX, 500);
	CHECK(ais_list_count(&l) == AIS_KEPT && ais_list_at(&l, 0, &s) && s.old);
	atx_position(pos, 366000099u, 0, 50, 390000000, -940000000, 900);
	CHECK(say(&l, pos, sizeof pos, 600) && ais_list_at(&l, 0, &s) && s.mmsi == 366000099u && !s.old && ais_list_at(&l, 1, &s) && s.old);
	for (uint32_t k = 0; k < AIS_KEPT - 1u; k++) {
		atx_position(pos, 366000100u + k, 0, 50, 390000000, -940000000, 900);
		CHECK(say(&l, pos, sizeof pos, 700u + k));
	}
	CHECK(ais_list_find(&l, 366000099u, &s));	// 23 more: the old ones went, not it
	for (uint8_t i = 0; i < AIS_KEPT; i++)
		CHECK(ais_list_at(&l, i, &s) && !s.old);
	ais_list_restored(&l, sizeof kept - 4u, 160000, 600, 500);	// another firmware's list
	CHECK(ais_list_count(&l) == 0);
	ais_list_clear(&l);
	CHECK(ais_list_count(&l) == 0 && !l.news);
}

static void boot(void)
{
	sim_flash_power_on();
	CHECK(storage_init());
	heardlog_init();
}

static uint8_t a[1824], b[1824];
static uint32_t rd(uint8_t kind)	// what the list kept holds: its number, 0 none
{
	uint32_t time = 0, ms = 0;
	uint16_t n = heardlog_load(kind, b, sizeof b, &time, &ms);
	if (n == 0)
		return 0;
	CHECK(n == sizeof b);
	for (unsigned i = 1; i < sizeof b; i++)
		CHECK(b[i] == b[0]);
	CHECK(time == 1000u + b[0] && ms == 2000u + b[0]);
	return b[0];
}
static bool wr(uint8_t kind, uint8_t k)
{
	memset(a, k, sizeof a);
	return heardlog_save(kind, a, sizeof a, 1000u + k, 2000u + k);
}

static void store(void)
{
	sim_flash_create(0x40000u, &map);
	memset(sim_flash_data + HEARD, 0x5A, 0x4000u);	// what the recordings left there
	boot();
	CHECK(rd(HEARD_BOATS) == 0 && !wr(HEARD_BOATS, 1));	// not before the sectors are blank
	heardlog_poll();
	CHECK(wr(HEARD_BOATS, 1) && rd(HEARD_BOATS) == 1 && rd(HEARD_AIRCRAFT) == 0);
	CHECK(!wr(HEARD_BOATS, 2));		// nor twice in a row without the background's erase
	heardlog_poll();
	CHECK(wr(HEARD_BOATS, 2) && wr(HEARD_AIRCRAFT, 9) && rd(HEARD_BOATS) == 2 && rd(HEARD_AIRCRAFT) == 9);
	boot();
	CHECK(rd(HEARD_BOATS) == 2 && rd(HEARD_AIRCRAFT) == 9);
	CHECK(heardlog_load(HEARD_BOATS, b, 100, &(uint32_t){ 0 }, &(uint32_t){ 0 }) == 0);	// no room for it
	CHECK(!heardlog_save(HEARD_BOATS, a, 4090, 0, 0));
	uint32_t erases = sim_flash_erases(HEARD) + sim_flash_erases(HEARD + 4096u);
	for (uint8_t k = 3; k < 203; k++) {
		heardlog_poll();
		heardlog_poll();
		CHECK(wr(HEARD_BOATS, k) && rd(HEARD_BOATS) == k);
	}
	CHECK(sim_flash_erases(HEARD) + sim_flash_erases(HEARD + 4096u) - erases == 200u);
	// The power goes at any step of an erase or a write: the list before is there, or the new one whole
	unsigned cuts = 0;
	for (uint32_t at = 1; at < sizeof a + 40u; at += at < 4u || at > sizeof a - 4u ? 1u : 37u) {
		uint8_t was = (uint8_t)(10u + cuts % 100u);
		sim_flash_power_on();
		heardlog_poll();
		CHECK(wr(HEARD_BOATS, was));
		sim_flash_cut_after(at);
		heardlog_poll();
		bool ok = wr(HEARD_BOATS, (uint8_t)(was + 1u));
		cuts++;
		boot();
		uint32_t is = rd(HEARD_BOATS);
		CHECK(is == was || is == was + 1u);
		CHECK(!ok || is == was + 1u);
		heardlog_poll();
		CHECK(wr(HEARD_BOATS, 200) && rd(HEARD_BOATS) == 200 && rd(HEARD_AIRCRAFT) == 9);
	}
	heardlog_clear(HEARD_BOATS);
	CHECK(rd(HEARD_BOATS) == 0 && !wr(HEARD_BOATS, 1));
	heardlog_poll();
	boot();
	CHECK(rd(HEARD_BOATS) == 0 && rd(HEARD_AIRCRAFT) == 9);
	CHECK(sim_flash_violations() == 0);
	printf("%u power cuts\n", cuts);
}

int main(void)
{
	receiver();
	list();
	store();
	printf("aisTest: %s (receiver %zu bytes, list %zu)\n", failures ? "FAILED" : "all passed", sizeof(ais_rx_t), sizeof(ais_list_t));
	return failures != 0;
}
