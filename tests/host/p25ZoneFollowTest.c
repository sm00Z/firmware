// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Zone following: when the radio changes its zone (p25_zfollow.c), with the lookup played here
#include <stdio.h>
#include <string.h>
#include "p25/p25_zones.h"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

// Site n of RFSS 1 belongs to zone n; sites from 90 to none. The lookup takes three steps
static p25_zones_want_t want;
static int steps, lookups;
void p25_zones_begin(const p25_zones_want_t *w) { want = *w; steps = 0; lookups++; }
int p25_zones_step(uint16_t *zone, uint16_t *pos)
{
	if (++steps < 3)
		return 0;
	*zone = want.site;
	*pos = want.all ? 0 : 1;
	return want.site >= 90 ? -1 : 1;
}

static p25_zf_in_t in;
static uint32_t now;
static int moves;
static bool refuse;
static uint16_t last_pos;

static void start(uint8_t mode, uint16_t zone)
{
	p25_zf_mode(mode);
	p25_zf_reset();
	in = (p25_zf_in_t){ .ready = true, .trunk = true, .all = true, .rfss = 1, .site = 0xFF, .zone = zone };
	moves = lookups = 0;
	refuse = false;
}

// ms of the radio, a pass every 100
static void run(uint32_t ms)
{
	for (uint32_t t = 0; t < ms; t += 100, now += 100) {
		uint16_t zone, pos;
		if (p25_zf_poll(&in, now, &zone, &pos)) {
			moves++;
			last_pos = pos;
			if (!refuse)
				in.zone = zone;
		}
	}
}

static void test_power_on(void)
{
	start(P25_ZF_POWER_ON, 3);
	run(60000);
	CHECK(moves == 0);		// nothing received
	in.site = 7;
	run(P25_ZF_FIRST_MS - 500);
	CHECK(moves == 0);
	run(2000);
	CHECK(moves == 1 && in.zone == 7 && last_pos == 0 && !p25_zf_paused());
	in.site = 8;			// drives on: this mode stays
	run(600000);
	CHECK(moves == 1 && in.zone == 7);

	start(P25_ZF_POWER_ON, 3);	// a Local channel goes to the Local one
	in.all = false;
	in.site = 7;
	run(8000);
	CHECK(moves == 1 && last_pos == 1);

	start(P25_ZF_POWER_ON, 7);	// right already
	in.site = 7;
	run(8000);
	CHECK(moves == 0 && lookups == 1);
	start(P25_ZF_POWER_ON, 7);	// a site no zone has
	in.site = 95;
	run(60000);
	CHECK(moves == 0 && lookups == 1 && !p25_zf_paused());
	start(P25_ZF_OFF, 3);
	in.site = 7;
	run(60000);
	CHECK(moves == 0 && lookups == 0);
	in.zone = 5;
	run(1000);
	CHECK(!p25_zf_paused());	// nothing to pause
}

static void test_driving(void)
{
	start(P25_ZF_DRIVING, 3);
	in.site = 7;
	run(8000);
	CHECK(moves == 1 && in.zone == 7);
	in.site = 8;
	run(P25_ZF_SITE_MS - 1000);
	CHECK(moves == 1);
	run(40000);
	CHECK(moves == 2 && in.zone == 8);
	// Along a county line: the sites take turns every 10 s
	for (int i = 0; i < 60; i++) {
		in.site = i & 1 ? 8 : 9;
		run(10000);
	}
	CHECK(moves == 2 && in.zone == 8);
	// Every 35 s: each counts, but no more often than the gap allows
	int was = moves;
	for (int i = 0; i < 60; i++) {
		in.site = i & 1 ? 8 : 9;
		run(35000);
	}
	CHECK(moves - was <= (int)(60 * 35000 / P25_ZF_GAP_MS));
	// A site without a zone, and nothing received: the zone stays
	was = moves;
	uint16_t zone = in.zone;
	in.site = 95;
	run(120000);
	in.site = 0xFF;
	run(120000);
	CHECK(moves == was && in.zone == zone);
}

static void test_call(void)
{
	start(P25_ZF_DRIVING, 3);
	in.site = 7;
	run(8000);
	run(60000);
	in.site = 8;
	run(20000);
	in.trunk = false;
	in.call = true;
	run(120000);			// never during a call
	CHECK(moves == 1);
	in.call = false;
	in.trunk = true;
	run(1000);			// the time on the site went on
	CHECK(moves == 2 && in.zone == 8);
}

static void test_other(void)
{
	// Conventional channels, a scan and the VFO: never moved
	start(P25_ZF_DRIVING, 3);
	in.trunk = false;
	in.site = 7;
	run(300000);
	CHECK(moves == 0);
	in.trunk = true;
	in.ready = false;
	run(300000);
	CHECK(moves == 0 && !p25_zf_paused());
	in.ready = true;
	run(P25_ZF_FIRST_MS - 500);	// the time starts again after it
	CHECK(moves == 0);
	run(2000);
	CHECK(moves == 1);
}

static void test_by_hand(void)
{
	start(P25_ZF_DRIVING, 3);
	in.site = 7;
	run(8000);
	in.zone = 20;
	run(100);
	CHECK(p25_zf_paused());
	in.site = 8;
	run(600000);
	CHECK(moves == 1 && in.zone == 20);
	p25_zf_resume();
	CHECK(!p25_zf_paused());
	run(8000);
	CHECK(moves == 2 && in.zone == 8);
	// Back by hand to the zone it came from, just after the change
	start(P25_ZF_DRIVING, 3);
	in.site = 7;
	run(5500);
	CHECK(moves == 1);
	in.zone = 3;
	run(1000);
	CHECK(p25_zf_paused());
	// The setting changed: it starts again
	p25_zf_mode(P25_ZF_POWER_ON);
	run(8000);
	CHECK(!p25_zf_paused() && in.zone == 7);
	// A zone picked after the one look at power on pauses too, and resume looks again
	in.zone = 4;
	run(1000);
	CHECK(p25_zf_paused());
	p25_zf_resume();
	run(8000);
	CHECK(in.zone == 7);
	p25_zf_mode(P25_ZF_OFF);
	CHECK(!p25_zf_paused());
}

static void test_edited(void)
{
	start(P25_ZF_DRIVING, 3);	// a zone before it deleted: the number moves, nobody chose another
	in.site = 95;
	run(8000);
	in.serial++;
	run(500);
	in.zone = 2;
	run(5000);
	CHECK(!p25_zf_paused());
	in.zone = 3;
	run(500);
	CHECK(p25_zf_paused());
}

static void test_refused(void)
{
	start(P25_ZF_DRIVING, 3);	// a call began just as it asked: not a zone chosen by hand
	refuse = true;
	in.site = 7;
	run(6000);
	CHECK(moves == 1 && in.zone == 3 && !p25_zf_paused());
	refuse = false;
	run(10000);
	CHECK(moves == 2 && in.zone == 7);
	start(P25_ZF_POWER_ON, 3);
	refuse = true;
	in.site = 7;
	run(6000);
	refuse = false;
	run(10000);
	CHECK(moves == 2 && in.zone == 7 && !p25_zf_paused());
}

// The zone's own sites only: while it is the user's choice
static void test_own(void)
{
	start(P25_ZF_POWER_ON, 3);
	run(500);
	CHECK(!p25_zf_own());
	in.site = 7;
	run(6000);
	CHECK(in.zone == 7 && !p25_zf_own());	// the radio's choice
	in.zone = 3;
	run(500);
	CHECK(p25_zf_own());
	p25_zf_resume();
	CHECK(!p25_zf_own());
	run(6000);
	CHECK(in.zone == 7 && !p25_zf_own());
	p25_zf_mode(P25_ZF_OFF);
	CHECK(p25_zf_own() && !p25_zf_paused());
	p25_zf_mode(P25_ZF_DRIVING);
	CHECK(!p25_zf_own());
}

int main(void)
{
	now = 0xFFFF0000u;		// the clock wraps in the first test
	test_power_on();
	test_driving();
	test_call();
	test_other();
	test_by_hand();
	test_edited();
	test_refused();
	test_own();
	printf("p25ZoneFollowTest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
