// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Capacity Plus listen-only following on the Tier III engine (T3_OPT_CAPACITY_PLUS, docs/spec/dmr-trunking.md 16): the
// hunt for the rest channel, its moves, calls from a header and from the site's list, and what must not be believed
#include <stdio.h>
#include <string.h>
#include "dmr/trunk/t3_ms.h"

static unsigned checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } } while (0)

#define CC	4u
#define F(n)	(451000000u + (n) * 25000u)
#define TG	42u
#define OTHER	43u

static t3_cfg_t cfg;
static const t3_chan_t site[] = {
	{ .lcn = 1, .rx_hz = F(1), .cc = CC }, { .lcn = 2, .rx_hz = F(2), .cc = CC },
	{ .lcn = 5, .rx_hz = F(5), .cc = CC }, { .lcn = 8, .rx_hz = F(8), .cc = CC },
};
static t3_ms_t m;
static uint32_t T;
static t3_act_t last;
static unsigned ntune, nsend;

static void poll_all(void)
{
	t3_act_t a;
	while (t3_ms_poll(&m, T, &a)) {
		if (a.type == T3_ACT_TUNE) {
			last = a;
			ntune++;
		} else {
			nsend++;
		}
	}
}

static void adv(uint32_t ms)
{
	for (uint32_t end = T + ms; T < end;) {
		T += 20;
		poll_all();
	}
}

static void start(void)
{
	memset(&cfg, 0, sizeof(cfg));
	cfg.plan.table = site;
	cfg.plan.ntable = 4;
	cfg.ctrl[0] = site[0];
	cfg.nctrl = 1;
	cfg.tg[0] = (t3_tg_t){ TG, T3_TG_LISTEN };
	cfg.ntg = 1;
	cfg.opts = T3_OPT_CAPACITY_PLUS | T3_OPT_LISTEN_ONLY | T3_OPT_NO_ROAM;
	T = 1000;
	ntune = nsend = 0;
	t3_ms_start(&m, &cfg, T);
	poll_all();
	adv(100);
}

// One status block: flags 3 the only one, 2 the first, 1 the last, 0 between
static void block(uint8_t flags, uint8_t stream, uint8_t rest, const uint8_t d7[7], uint8_t cc)
{
	uint8_t d[12] = { 0xBE, 0x10, (uint8_t)(flags << 6 | stream << 5 | rest) };
	memcpy(&d[3], d7, 7);
	t3_crc_append(d, T3_CRC_MASK_CSBK);
	t3_ms_rx(&m, T, 1, T3_DT_CSBK, cc, d);
	poll_all();
}

static const uint8_t idle[7];

static void bursts(uint8_t slot, uint8_t cls, uint32_t ms)
{
	for (uint32_t t = 0; t < ms; t += 60) {
		adv(60);
		t3_ms_cp_burst(&m, T, slot, CC, cls);
		poll_all();
	}
}

static void header(uint8_t slot, uint8_t flco, uint8_t fid, uint32_t tg, uint8_t rest)
{
	uint8_t lc[9] = { flco, fid, 0, 0, 0, (uint8_t)tg, rest, 0x12, 0x34 };
	t3_ms_cap_lc(&m, T, slot, CC, lc);
	poll_all();
}

static void test_hunt(void)
{
	start();
	CHECK(last.chan.lcn == 1 && !last.payload, "the first repeater");
	adv(T3_CAP_DWELL_MS);
	CHECK(last.chan.lcn == 2, "every repeater is tried, not only the marked ones: %u", last.chan.lcn);
	adv(2 * T3_CAP_DWELL_MS);
	CHECK(last.chan.lcn == 8, "the last: %u", last.chan.lcn);
	adv(100);

	// Not believed: another color code, a wrong CRC, another FID
	uint8_t d[12] = { 0xBE, 0x10, 0xC3 };
	block(3, 0, 3, idle, CC + 1);
	t3_crc_append(d, T3_CRC_MASK_CSBK);
	d[5] ^= 1;
	t3_ms_rx(&m, T, 1, T3_DT_CSBK, CC, d);
	d[5] ^= 1;
	d[1] = 0;
	t3_crc_append(d, T3_CRC_MASK_CSBK);
	t3_ms_rx(&m, T, 1, T3_DT_CSBK, CC, d);
	CHECK(m.state == T3_HUNT, "still hunting");
	block(3, 0, 0, idle, CC);
	block(3, 0, 5, idle, CC);	// repeater 3 isn't in the codeplug
	CHECK(m.state == T3_HUNT && m.st.unmapped == 2, "a rest channel it can't tune: %u", (unsigned)m.st.unmapped);

	block(3, 0, 10, idle, CC);	// LSN 10: repeater 5, slot 2
	CHECK(m.state == T3_CAMPED && last.chan.lcn == 5 && !last.payload && m.tscc_slots == 2, "the rest channel");
	adv(T3_NOSIG_MS - 1000);
	adv(100);
	block(3, 0, 10, idle, CC);
	unsigned n = ntune;
	adv(T3_NOSIG_MS - 200);
	CHECK(m.state == T3_CAMPED && ntune == n, "a status keeps it there");
	bursts(1, T3_CPB_OTHER, 1000);
	CHECK(m.state == T3_HUNT, "idle bursts alone don't: the rest channel may have moved");
	CHECK(nsend == 0, "nothing sent");
}

static void camp(void)
{
	start();
	block(3, 0, 1, idle, CC);
	CHECK(m.state == T3_CAMPED && m.tuned.lcn == 1, "camped");
	adv(100);
}

static void test_slc(void)
{
	start();
	uint32_t slc = 0x0F100000u | 3u << 8;
	t3_ms_slc(&m, T, slc);
	CHECK(m.state == T3_HUNT, "one short LC isn't enough (its CRC has 8 bits)");
	t3_ms_slc(&m, T, 0x0F100000u | 4u << 8);
	t3_ms_slc(&m, T, 0x0F060000u | 4u << 8);
	t3_ms_slc(&m, T, 0x02100000u | 4u << 8);
	CHECK(m.state == T3_HUNT, "nor two that differ, nor another kind");
	t3_ms_slc(&m, T, slc);
	t3_ms_slc(&m, T, slc);
	poll_all();
	CHECK(m.state == T3_CAMPED && last.chan.lcn == 2 && m.tscc_slots == 1, "the same twice is");
}

static void test_header_call(void)
{
	camp();
	header(1, 4, 0x10, TG, 3);
	CHECK(m.state == T3_FOLLOW && last.payload && last.slot == 1 && last.chan.lcn == 1 && m.call.dst == TG &&
	      m.call.src == 0x1234, "a call starts on the rest channel");
	CHECK(m.tscc.lcn == 2, "and the rest channel moves");
	bursts(1, T3_CPB_VOICE, 3000);
	header(1, 4, 0x10, TG, 9);	// the header again: only the rest channel is new
	CHECK(m.state == T3_FOLLOW && m.tscc.lcn == 5, "followed through");
	bursts(1, T3_CPB_VOICE, 3000);
	bursts(1, T3_CPB_END, 120);
	bursts(1, T3_CPB_OTHER, 1000);
	CHECK(m.state == T3_FOLLOW, "waits for the reply");
	bursts(1, T3_CPB_VOICE, 600);
	bursts(1, T3_CPB_END, 60);
	bursts(1, T3_CPB_OTHER, T3_CP_HANG_MS + 100);
	CHECK(m.state == T3_CAMPED && last.chan.lcn == 5 && !last.payload, "then to the rest channel as it is now");

	camp();
	header(2, 4, 0x10, OTHER, 3);
	CHECK(m.state == T3_CAMPED && last.chan.lcn == 2, "another group's call: only the move");
	adv(100);
	header(2, 0, 0x10, TG, 0);
	CHECK(m.state == T3_FOLLOW && last.slot == 2 && last.chan.lcn == 2, "the standard layout with this FID");

	camp();
	header(1, 4, 0, TG, 3);		// a talker alias header
	header(1, 3, 0x10, TG, 3);	// a private call
	header(1, 7, 0x10, TG, 3);
	CHECK(m.state == T3_CAMPED && m.tscc.lcn == 1, "not group calls");
	CHECK(nsend == 0 && !t3_ms_request(&m, T, TG, true, false), "it never sends");
}

static void test_status_calls(void)
{
	static const uint8_t two[7] = { 0x50, OTHER, TG };	// LSN 2 and 4
	camp();
	block(3, 0, 1, two, CC);
	CHECK(m.state == T3_FOLLOW && last.chan.lcn == 2 && last.slot == 2 && m.call.dst == TG, "a call going on");
	adv(100);
	block(3, 0, 3, two, CC);
	CHECK(m.state == T3_FOLLOW && m.tscc.lcn == 2, "its list again doesn't move it");
	bursts(2, T3_CPB_VOICE, 600);
	t3_ms_end_call(&m, T);
	poll_all();
	adv(100);
	block(3, 0, 3, two, CC);
	CHECK(m.state == T3_CAMPED, "a call just left isn't taken again from an old list");
	header(2, 4, 0x10, TG, 3);
	CHECK(m.state == T3_FOLLOW, "its new header is");

	// Two blocks, and another status between them on the other stream
	static const uint8_t a[7] = { 0xFC, 1, 2, 3, 4, 5, 6 }, b[7] = { 0x01, TG };
	camp();
	block(2, 0, 1, a, CC);
	block(2, 1, 1, a, CC);
	block(1, 0, 1, b, CC);
	CHECK(m.state == T3_FOLLOW && last.chan.lcn == 8 && last.slot == 2, "LSN 16 from two blocks");

	camp();
	block(1, 0, 1, b, CC);
	CHECK(m.state == T3_CAMPED, "a last block alone");
	block(2, 0, 1, a, CC);
	adv(T3_CAP_FRAG_MS + 100);
	block(1, 0, 1, b, CC);
	CHECK(m.state == T3_CAMPED, "a last block too late");

	// Longer than what is kept: the group calls are still read, the rest isn't
	static const uint8_t full[7] = { 0xFF, 1, 2, 3, 4, 5, 6 }, mid[7] = { 7, 8, 0xFF, 9, 10, 11, 12 },
			     end[7] = { 13, 14, 15, TG, 0x80, 0xFF, 0xFF }, more[7] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	camp();
	block(2, 0, 1, full, CC);
	block(0, 0, 1, mid, CC);
	block(0, 0, 1, end, CC);
	block(0, 0, 1, more, CC);
	block(0, 0, 1, more, CC);
	block(1, 0, 1, more, CC);
	CHECK(m.state == T3_FOLLOW && last.chan.lcn == 8 && last.slot == 2, "16 calls in six blocks");

	static const uint8_t cut[7] = { 0xFF, TG, 2, 3, 4, 5, 6 };
	camp();
	block(3, 0, 1, cut, CC);
	CHECK(m.state == T3_CAMPED, "a list cut short");

	camp();
	cfg.opts |= T3_OPT_MONITOR;
	static const uint8_t one[7] = { 0x20, OTHER };
	block(3, 0, 1, one, CC);
	CHECK(m.state == T3_FOLLOW && m.call.dst == OTHER, "following every group");
	adv(T3_CP_VOICE_GAP_MS + 100);
	CHECK(m.state == T3_CAMPED, "no voice there: back");
	CHECK(nsend == 0, "nothing sent");
}

// Random blocks: nothing sent, nothing read or written outside its place (the sanitizers watch)
static void test_noise(void)
{
	uint32_t r = 1;
	camp();
	for (unsigned i = 0; i < 300000; i++) {
		uint8_t d[12];
		for (unsigned k = 0; k < 12; k++) {
			r = r * 1664525u + 1013904223u;
			d[k] = (uint8_t)(r >> 24);
		}
		if (i & 1u) {
			d[0] = 0xBE;
			d[1] = 0x10;
			t3_crc_append(d, T3_CRC_MASK_CSBK);
		}
		t3_ms_rx(&m, T, (uint8_t)(1u + (r & 1u)), T3_DT_CSBK, CC, d);
		if ((i & 7u) == 0) {
			d[1] = 0x10;
			t3_ms_cap_lc(&m, T, 1, CC, d);
			t3_ms_slc(&m, T, 0x0F100000u | (r & 0xFFFFu));
		}
		adv(20);
	}
	CHECK(nsend == 0, "nothing sent");
}

int main(void)
{
	test_hunt();
	test_slc();
	test_header_call();
	test_status_calls();
	test_noise();
	printf("t3CapTest: %u checks, %u failures\n", checks, fails);
	return fails != 0;
}
