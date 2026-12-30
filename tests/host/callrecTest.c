// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Call recordings (docs/spec/call-recording.md): what goes in comes out in order, over a power-off, a cut at every step, going
// round the area many times, locked and priority calls, worn sectors, foreign data, and a queue that is too full
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage/callrec.c"
#include "sim/sim_flash.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); if (++failures > 30) exit(1); } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define FLASH	0x100000u
#define LO1	0x20000u
#define HI1	0x40000u		// 32 sectors
#define LO2	0x50000u
#define HI2	0x60000u		// 16
#define NSEC	48u
static const hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x10000u, .openfw_end = 0x20000u };
const board_t board = { .name = "test", .flash = &sim_flash };
static uint8_t mem[4096];

static void polls(unsigned n) { while (n--) callrec_poll(false); }

static uint32_t hi2 = HI2;	// less with a firmware that keeps something else at the end
static uint8_t share_set;		// the setting, as after a restart
static void boot(void)
{
	sim_flash_power_on();
	callrec_begin(mem, sizeof mem);
	callrec_share(share_set);
	CHECK(storage_init());
	callrec_area(LO1, HI1, LO2, hi2);
	polls(12);
}

static void format(void)
{
	sim_flash_create(FLASH, &map);
	srand(5);
	for (uint32_t x = LO1; x < HI2; x++)		// what was there before
		sim_flash_data[x] = (uint8_t)rand();
	boot();
}

// Call k's frame i, so any frame tells where it is from
static void frame(uint8_t f[11], uint32_t k, uint32_t i, uint8_t codec)
{
	for (uint8_t b = 0; b < 11; b++)
		f[b] = b < (codec == CALLREC_IMBE ? 11 : 7) ? (uint8_t)((k * 31u + i * 7u + b * 13u) & 0x7Fu) : 0xFFu;
}

static void put_call(uint32_t k, uint16_t frames, uint8_t codec, uint8_t prio, bool end)
{
	uint8_t f[11];
	callrec_start(codec);
	for (uint16_t i = 0; i < frames; i++) {
		frame(f, k, i, codec & 0x7Fu);
		CHECK(callrec_frame(i % 50 == 49 ? NULL : f));
		if (i % 5 == 4)
			callrec_poll(false);
	}
	if (end)
		callrec_end(&(callrec_info_t){ .time = 1000 + k, .dst = k, .src = k * 3, .channel = 5, .prio = prio, .rfss = 1, .site = 39,
					       .system = 2, .flags = CALLREC_F_UNIT });
	callrec_poll(false);
}

static bool same(const callrec_ref_t *r, const callrec_info_t *i)
{
	uint8_t got[7 * 11], want[11];
	uint16_t at = 0;
	uint8_t n;
	while ((n = callrec_read(r, i->codec, at, got, 7)) != 0) {
		for (uint8_t j = 0; j < n; j++, at++) {
			frame(want, i->dst, at, i->codec);
			if (at % 50 == 49)
				memset(want, 0xFF, 11);
			if (memcmp(want, &got[j * 11], 11) != 0) {
				printf("call %u frame %u differs\n", (unsigned)i->dst, at);
				return false;
			}
		}
	}
	return at == i->frames;
}

// Every call listed, newest first, each whole. How many; *oldest: the last one's number
static unsigned list_all(uint32_t *newest, uint32_t *oldest)
{
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	unsigned n = 0;
	uint32_t last = UINT32_MAX;
	while (callrec_prev(&r, &i)) {
		CHECK(i.dst < last && i.src == i.dst * 3 && i.time == 1000 + i.dst && i.site == 39 && i.system == 2);
		CHECK(same(&r, &i));
		if (n++ == 0)
			*newest = i.dst;
		last = i.dst;
	}
	*oldest = last;
	return n;
}

static bool find(uint32_t k, callrec_ref_t *r, callrec_info_t *i)
{
	r->call = 0;
	while (callrec_prev(r, i))
		if (i->dst == k)
			return true;
	return false;
}

static void test_basic(void)
{
	uint32_t nw, old;
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	format();
	CHECK(!callrec_prev(&r, &i));
	CHECK(!callrec_frame(mem));			// no call
	put_call(1, 1, CALLREC_IMBE, 0, true);
	put_call(2, 500, CALLREC_AMBE, 0, true);
	put_call(3, 21, CALLREC_IMBE, 2, true);
	put_call(4, 0, CALLREC_IMBE, 0, true);		// nothing in it
	callrec_start(CALLREC_IMBE);
	callrec_frame(mem);
	callrec_end(NULL);				// not kept
	put_call(5, 1500, CALLREC_IMBE, 0, true);
	CHECK(list_all(&nw, &old) == 4 && nw == 5 && old == 1);
	r.call = 0;
	CHECK(callrec_prev(&r, &i) && i.frames == 1500 && i.codec == CALLREC_IMBE && i.flags == CALLREC_F_UNIT && i.channel == 5);
	uint8_t f[11 * 4], want[11];
	CHECK(callrec_read(&r, i.codec, 1400, f, 4) == 4);	// anywhere in it, also back
	frame(want, 5, 1400, i.codec);
	CHECK(memcmp(f, want, 11) == 0 && callrec_read(&r, i.codec, 20, f, 4) == 1 && callrec_read(&r, i.codec, 1500, f, 4) == 0);
	boot();
	CHECK(list_all(&nw, &old) == 4 && nw == 5 && old == 1);
	put_call(6, 100, CALLREC_IMBE, 0, true);
	CHECK(list_all(&nw, &old) == 5 && nw == 6);
	CHECK(find(3, &r, &i) && callrec_delete(&r) && !callrec_lock(&r, true) && callrec_delete(&r));
	CHECK(!find(3, &r, &i) && list_all(&nw, &old) == 4);
	CHECK(sim_flash_violations() == 0);
}

static void test_round(void)
{
	uint32_t nw, old;
	callrec_ref_t r;
	callrec_info_t i;
	format();
	for (uint32_t k = 1; k <= 30; k++)
		put_call(k, (uint16_t)(20 + k * 37 % 400), k % 3 ? CALLREC_IMBE : CALLREC_AMBE, 0, true);
	CHECK(find(10, &r, &i) && callrec_lock(&r, true));
	CHECK(find(11, &r, &i) && callrec_lock(&r, true) && callrec_lock(&r, false));
	polls(3);
	uint32_t e0 = sim_flash_erases(LO1);
	for (uint32_t k = 31; k <= 1200; k++) {
		put_call(k, (uint16_t)(20 + k * 37 % 400), k % 3 ? CALLREC_IMBE : CALLREC_AMBE, 0, true);
		if (k % 97 == 0) {
			boot();
			unsigned n = list_all(&nw, &old);
			CHECK(n > 40 && nw == k && old == 10);
			CHECK(find(10, &r, &i) && (i.flags & CALLREC_F_LOCKED) && find(k - 38, &r, &i));
		}
	}
	// The wear: every sector but the locked ones about the same
	uint32_t lo = UINT32_MAX, hi = 0, zero = 0;
	for (uint32_t s = LO1; s < HI2; s += 4096)
		if (s < HI1 || s >= LO2) {
			uint32_t e = sim_flash_erases(s);
			hi = e > hi ? e : hi;
			if (e <= 1u)
				zero++;
			else
				lo = e < lo ? e : lo;
		}
	printf("callrecTest: erases a sector %u to %u (first sector %u before)\n", (unsigned)lo, (unsigned)hi, (unsigned)e0);
	CHECK(hi - lo <= 3 && zero <= 2 && hi > 10);
	CHECK(sim_flash_erases(HI1) == 0 && sim_flash_erases(LO2 - 4096) == 0);	// between the ranges: not ours
	CHECK(find(10, &r, &i) && callrec_delete(&r) && !find(10, &r, &i));
	CHECK(sim_flash_violations() == 0);
}

// Another firmware whose area ends sooner (CONFIG_TRACE_LOG), what it keeps there, and back: the calls in the rest stay, whole and
// in order, wherever the recording was, and the ones after it go in
static void test_smaller(void)
{
	uint32_t nw, old, kept = 0;
	for (uint32_t last = 5; last <= 125; last += 6) {
		format();
		for (uint32_t k = 1; k <= last; k++)
			put_call(k, (uint16_t)(20 + k * 37 % 400), k % 3 ? CALLREC_IMBE : CALLREC_AMBE, 0, true);
		unsigned n = list_all(&nw, &old);
		hi2 = HI2 - 0x8000u;
		boot();
		unsigned m = list_all(&nw, &old);
		CHECK(m <= n && m + 14u >= n);		// (8 sectors hold about ten of these)
		kept += m == n || nw != last;
		for (uint32_t x = hi2; x < HI2; x++)	// the log's entries, and erased between them
			sim_flash_data[x] = x % 4096u < 2048u ? (uint8_t)rand() : 0xFFu;
		for (uint32_t k = last + 1; k <= last + 3; k++)
			put_call(k, 150, CALLREC_IMBE, 0, true);
		CHECK(list_all(&nw, &old) >= 3 && nw == last + 3);
		boot();
		CHECK(list_all(&nw, &old) >= 3 && nw == last + 3);
		hi2 = HI2;
		boot();
		CHECK(list_all(&nw, &old) >= 3 && nw == last + 3);
		for (uint32_t k = last + 4; k <= last + 60; k++)	// ... right through what the log left
			put_call(k, (uint16_t)(20 + k * 37 % 400), CALLREC_IMBE, 0, true);
		CHECK(list_all(&nw, &old) > 40 && nw == last + 60);
		CHECK(sim_flash_violations() == 0);
	}
	CHECK(kept > 3);
}

static void test_locks(void)
{
	callrec_ref_t r;
	callrec_info_t i;
	callrec_stats_t st;
	format();
	for (uint32_t k = 1; k <= 30; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);	// a sector and a bit each
	unsigned locked = 0;
	for (uint32_t k = 1; k <= 30; k++)
		if (find(k, &r, &i) && callrec_lock(&r, true))
			locked++;
	callrec_stats(&st);
	CHECK(locked > 8 && locked < 30 && st.locked <= NSEC / 2 && st.locked > NSEC / 2 - 3);
	for (uint32_t k = 31; k <= 200; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);
	for (uint32_t k = 1; k <= locked; k++)
		CHECK(find(k, &r, &i) && same(&r, &i));
	CHECK(find(200, &r, &i) && !callrec_lock(&r, true));		// no more than half
	for (uint32_t k = 5; k <= 8; k++)			// they share sectors with 4 and 9, which stay
		CHECK(find(k, &r, &i) && callrec_lock(&r, false));
	polls(3);
	boot();
	for (unsigned n = 0; n < 15; n++)			// on and off until the marks are used up
		CHECK(find(3, &r, &i) && callrec_lock(&r, false) && callrec_lock(&r, true));
	CHECK(find(3, &r, &i) && (i.flags & CALLREC_F_LOCKED));
	for (uint32_t k = 201; k <= 260; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);
	CHECK(!find(6, &r, &i) && !find(7, &r, &i) && find(4, &r, &i) && find(9, &r, &i) && find(1, &r, &i) && find(3, &r, &i));
	CHECK(sim_flash_violations() == 0);
}

static void test_priority(void)
{
	callrec_ref_t r;
	callrec_info_t i;
	format();
	for (uint32_t k = 1; k <= 400; k++)
		put_call(k, 372, CALLREC_IMBE, k % 20 == 0 ? 1 : 2, true);
	uint32_t old_p1 = 0, old_other = 0;		// the oldest of each
	for (r.call = 0; callrec_prev(&r, &i);) {
		if (i.prio == 1)
			old_p1 = i.dst;
		else if (i.dst % 20 != 1 && i.dst % 20 != 19)	// (not one in the same sectors)
			old_other = i.dst;
	}
	printf("callrecTest: of 400 calls the oldest priority one is %u, the oldest other %u\n", (unsigned)old_p1, (unsigned)old_other);
	CHECK(old_p1 + 20 <= old_other);		// one round longer
	CHECK(!find(200, &r, &i));				// not for ever
	for (uint32_t k = 401; k <= 700; k++)			// nothing but priority calls: still goes round
		put_call(k, 372, CALLREC_IMBE, 1, true);
	CHECK(find(700, &r, &i) && find(680, &r, &i));
}

static void test_cut(void)
{
	uint32_t nw, old;
	format();
	for (uint32_t k = 1; k <= 60; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);
	uint8_t *was = malloc(FLASH);
	memcpy(was, sim_flash_data, FLASH);
	unsigned steps = 0, kept = 0;
	for (uint32_t at = 1; ; at += at < 600 ? 7 : 131) {
		memcpy(sim_flash_data, was, FLASH);
		boot();
		sim_flash_cut_after(at);
		put_call(61, 372, CALLREC_IMBE, 0, true);
		put_call(62, 372, CALLREC_IMBE, 0, true);
		bool cut = sim_flash_is_cut();
		boot();
		unsigned n = list_all(&nw, &old);
		CHECK(n >= 35 && nw >= 60 && nw <= 62);		// the calls before are all there
		put_call(63, 372, CALLREC_IMBE, 0, true);
		CHECK(list_all(&nw, &old) >= 35 && nw == 63);
		steps++;
		kept += nw == 63;
		if (!cut)
			break;
	}
	printf("callrecTest: %u power cuts\n", steps);
	CHECK(steps > 100 && kept == steps && sim_flash_violations() == 0);
	free(was);
}

static void test_worn(void)
{
	callrec_ref_t r;
	callrec_info_t i;
	callrec_stats_t st;
	format();
	sim_flash_bad_range(LO1 + 5 * 4096 + 0x700, 0x100);
	for (uint32_t k = 1; k <= 200; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);
	callrec_stats(&st);
	CHECK(st.bad == 1);
	unsigned n = 0;
	for (r.call = 0; callrec_prev(&r, &i); n++)
		CHECK(i.dst == 200 - n && same(&r, &i));
	CHECK(n > 35);
	sim_flash_bad_range(0, 0);
}

static void test_queue(void)
{
	uint8_t f[11];
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	callrec_stats_t st;
	format();
	callrec_start(CALLREC_IMBE);
	for (uint16_t k = 0; k < 1000; k++) {		// nobody writes them
		frame(f, 1, k, CALLREC_IMBE);
		callrec_frame(f);
		callrec_poll(true);
	}
	callrec_end(&(callrec_info_t){ .dst = 1 });
	callrec_poll(false);
	put_call(2, 30, CALLREC_AMBE, 0, true);
	callrec_stats(&st);
	CHECK(st.lost > 600);
	CHECK(callrec_prev(&r, &i) && i.dst == 2 && same(&r, &i));
	CHECK(callrec_prev(&r, &i) && i.dst == 1 && (i.flags & CALLREC_F_GAP) && i.frames == 1000 - st.lost);
	// The areas change in a call (a names database was loaded): it is lost, the others in what is left stay
	callrec_start(CALLREC_IMBE);
	for (uint16_t k = 0; k < 40; k++)
		callrec_frame(f);
	callrec_poll(false);
	callrec_area(LO1, HI1 - 0x4000, LO2, HI2);
	for (uint16_t k = 0; k < 40; k++)
		callrec_frame(f);
	callrec_end(&(callrec_info_t){ .dst = 9 });
	polls(5);
	put_call(3, 100, CALLREC_IMBE, 0, true);
	r.call = 0;
	CHECK(callrec_prev(&r, &i) && i.dst == 3 && same(&r, &i) && callrec_prev(&r, &i) && i.dst == 2);
	callrec_area(0, 0, 0, 0);			// nowhere: nothing happens
	polls(3);
	put_call(4, 100, CALLREC_IMBE, 0, true);
	r.call = 0;
	CHECK(!callrec_prev(&r, &i));
}

#if CONFIG_FM_RECORD
// An area again with another share, as after the setting changed
static void set_share(uint8_t percent)
{
	share_set = percent;
	callrec_share(percent);
	callrec_area(LO1, HI1, LO2, HI2);
	polls(12);
}

static unsigned count(uint32_t from, uint32_t to)
{
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	unsigned n = 0;
	while (callrec_prev(&r, &i)) {
		CHECK(same(&r, &i));
		n += i.dst >= from && i.dst <= to;
	}
	return n;
}

// Analog calls' own space (docs/spec/call-recording.md 4): neither kind makes room for the other
static void test_share(void)
{
	uint32_t nw, old;
	callrec_ref_t r;
	callrec_info_t i;
	callrec_stats_t st;
	const uint8_t fm = CALLREC_IMBE | CALLREC_ANALOG;
	format();
	put_call(1, 372, fm, 0, true);			// no space: none kept
	put_call(2, 372, CALLREC_IMBE, 0, true);
	CHECK(list_all(&nw, &old) == 1 && nw == 2);
	callrec_stats(&st);
	CHECK(st.analog == 0 && st.sectors == NSEC && st.ready);
	format();
	set_share(50);
	callrec_stats(&st);
	CHECK(st.analog == 24 && st.sectors == NSEC && st.ready);
	for (uint32_t k = 1; k <= 10; k++)
		put_call(k, 372, CALLREC_IMBE, 0, true);
	for (uint32_t k = 11; k <= 200; k++)		// many rounds of FM
		put_call(k, 372, fm, 0, true);
	CHECK(count(1, 10) == 10 && count(11, 200) >= 12 && find(200, &r, &i) && !find(11, &r, &i));
	for (uint32_t k = 201; k <= 400; k++)		// ... and of P25, DMR
		put_call(k, 372, k % 2 ? CALLREC_AMBE : CALLREC_IMBE, 0, true);
	CHECK(count(11, 200) >= 12 && find(200, &r, &i) && find(400, &r, &i) && !find(10, &r, &i));
	// In turns: listed newest first whatever the ring, after a power-off too, and on from any of them
	for (uint32_t k = 401; k <= 420; k++)
		put_call(k, 100, k % 3 ? CALLREC_IMBE : fm, 0, true);
	for (int pass = 0; pass < 2; pass++) {
		CHECK(list_all(&nw, &old) >= 40 && nw == 420);
		CHECK(find(411, &r, &i) && callrec_prev(&r, &i) && i.dst == 410 && callrec_prev(&r, &i) && i.dst == 409);
		CHECK(find(405, &r, &i));
		callrec_ref_t again = r;
		CHECK(find(418, &r, &i) && callrec_prev(&r, &i) && i.dst == 417);
		CHECK(callrec_prev(&again, &i) && i.dst == 404);
		if (pass == 0) {
			sim_flash_power_on();
			callrec_begin(mem, sizeof mem);
			callrec_share(50);
			callrec_area(LO1, HI1, LO2, HI2);
			polls(12);
		}
	}
	put_call(421, 50, fm, 0, true);			// the numbers go on
	CHECK(list_all(&nw, &old) && nw == 421);
	// Locked and deleted in either
	CHECK(find(421, &r, &i) && callrec_lock(&r, true) && find(420, &r, &i) && callrec_lock(&r, true));
	CHECK(find(419, &r, &i) && callrec_delete(&r) && !find(419, &r, &i) && find(418, &r, &i));
	polls(8);
	for (uint32_t k = 422; k <= 800; k++)
		put_call(k, 372, k % 2 ? CALLREC_IMBE : fm, 0, true);
	CHECK(find(421, &r, &i) && (i.flags & CALLREC_F_LOCKED) && find(420, &r, &i) && (i.flags & CALLREC_F_LOCKED));
	callrec_stats(&st);
	CHECK(st.locked >= 2);
	CHECK(find(421, &r, &i) && callrec_lock(&r, false));
	polls(8);
	callrec_stats(&st);
	CHECK(st.locked >= 1 && find(420, &r, &i) && (i.flags & CALLREC_F_LOCKED));	// the other ring's stays
	// Another share: what is in the part that stays is kept, by either
	unsigned was = count(1, 9999);
	set_share(40);
	unsigned now = count(1, 9999);
	CHECK(now >= was / 2 && now < was);
	put_call(801, 372, fm, 0, true);
	put_call(802, 372, CALLREC_IMBE, 0, true);
	CHECK(list_all(&nw, &old) > 2 && nw == 802 && find(801, &r, &i));
	// All of it, and none
	set_share(100);
	put_call(803, 372, CALLREC_IMBE, 0, true);
	put_call(804, 372, fm, 0, true);
	CHECK(!find(803, &r, &i) && find(804, &r, &i));
	callrec_stats(&st);
	CHECK(st.analog == NSEC && st.sectors == NSEC && st.ready);
	set_share(0);
	put_call(805, 372, fm, 0, true);
	put_call(806, 372, CALLREC_IMBE, 0, true);
	CHECK(!find(805, &r, &i) && find(806, &r, &i) && !find(804, &r, &i));
	for (unsigned p = 0; p <= 100; p++) {		// every share: both or one of them, and no sector twice or left out
		format();
		set_share((uint8_t)p);
		callrec_stats(&st);
		CHECK(st.ready && st.sectors == NSEC && (st.analog != 0) == (p != 0) && (st.analog == NSEC) == (p == 100));
		put_call(1, 372, CALLREC_IMBE, 0, true);
		put_call(2, 372, fm, 0, true);
		CHECK(find(1, &r, &i) == (p < 100) && find(2, &r, &i) == (p > 0));
	}
}

static void test_share_cut(void)
{
	uint32_t nw, old;
	const uint8_t fm = CALLREC_IMBE | CALLREC_ANALOG;
	format();
	set_share(40);
	for (uint32_t k = 1; k <= 120; k++)
		put_call(k, 372, k % 2 ? CALLREC_IMBE : fm, 0, true);
	uint8_t *was = malloc(FLASH);
	memcpy(was, sim_flash_data, FLASH);
	unsigned steps = 0;
	for (uint32_t at = 1; ; at += at < 600 ? 11 : 173) {
		memcpy(sim_flash_data, was, FLASH);
		boot();
		unsigned before = list_all(&nw, &old);
		sim_flash_cut_after(at);
		put_call(121, 372, CALLREC_IMBE, 0, true);
		put_call(122, 372, fm, 0, true);
		put_call(123, 372, CALLREC_IMBE, 0, true);
		bool cut = sim_flash_is_cut();
		boot();
		unsigned n = list_all(&nw, &old);
		CHECK(n + 6 >= before && nw >= 120 && nw <= 123);
		put_call(124, 372, fm, 0, true);
		put_call(125, 372, CALLREC_IMBE, 0, true);
		CHECK(list_all(&nw, &old) + 8 >= before && nw == 125);
		steps++;
		if (!cut)
			break;
	}
	printf("callrecTest: %u power cuts with two kinds\n", steps);
	CHECK(steps > 80 && sim_flash_violations() == 0);
	free(was);
	set_share(0);
}

// What a list costs: a store as full as it gets, from the newest to the oldest
static void test_share_reads(void)
{
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	const uint8_t fm = CALLREC_IMBE | CALLREC_ANALOG;
	unsigned n = 0;
	format();
	set_share(50);
	for (uint32_t k = 1; k <= 900; k++)
		put_call(k, 40, k % 2 ? CALLREC_IMBE : fm, 0, true);
	uint32_t n0 = sim_flash_reads();
	while (callrec_prev(&r, &i))
		n++;
	uint32_t per = (sim_flash_reads() - n0) / n;
	printf("callrecTest: %u calls of two kinds, %u flash reads each\n", n, (unsigned)per);
	CHECK(n > 150 && per < 60);
	set_share(0);
}
#endif

static void test_reads(void)
{
	callrec_ref_t r = { 0 };
	callrec_info_t i;
	uint8_t f[77];
	format();
	put_call(1, 10000, CALLREC_IMBE, 0, true);	// over three minutes
	for (uint32_t k = 2; k <= 10; k++)
		put_call(k, 100, CALLREC_IMBE, 0, true);
	CHECK(find(1, &r, &i) && same(&r, &i));
	uint32_t n0 = sim_flash_reads();
	for (uint16_t at = 0; at < 10000; at += 7)
		CHECK(callrec_read(&r, i.codec, at, f, 7) >= 1);
	uint32_t per = (sim_flash_reads() - n0) / (10000 / 7);
	printf("callrecTest: %u flash reads for 140 ms of voice\n", (unsigned)per);
	CHECK(per <= 6);
}

int main(void)
{
	test_basic();
	test_round();
	test_smaller();
	test_locks();
	test_priority();
	test_cut();
	test_worn();
	test_queue();
	test_reads();
#if CONFIG_FM_RECORD
	test_share();
	test_share_cut();
	test_share_reads();
#endif
	printf("callrecTest: %s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
