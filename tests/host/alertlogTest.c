// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The alerts on the data flash (docs/spec/alerts.md 2): in order, over restarts, round the area, a power cut at every step of a
// write, where the call history was before them, cleared; and the history, made shorter for them, keeps its calls
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage/alertlog.h"
#include "storage/callhist.h"
#include "storage/storage.h"
#include "sim/sim_flash.h"
#include "board.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); if (++failures > 20) exit(1); } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define HIST	0x20000u
#define SECTORS	4u
#define SLOTS	(SECTORS * 64u)
static hal_flash_map_t map = { .settings_addr = 0, .settings_size = 0x8000u, .journal_addr = 0x8000u, .openfw_eeprom = 0x10000u,
	.openfw_flash = 0x10000u, .openfw_end = 0x20000u, .history_addr = HIST, .history_size = 0x8000u,
	.alerts_addr = HIST + 0x4000u, .alerts_size = 0 };
const board_t board = { .name = "test", .flash = &sim_flash };

static void boot(void)
{
	sim_flash_power_on();
	CHECK(storage_init());
	callhist_init();
	alertlog_init();
}

static bool add(uint32_t k)
{
	alert_t a = { .time = k, .dst = k * 3u, .src = k * 5u, .place = k ^ 0x5555u, .channel = (uint16_t)k, .minutes = 60, .kind = (uint8_t)(1u + k % 3u),
		      .flags = ALERT_F_GROUP, .tz = -28 };
	snprintf(a.text, sizeof a.text, "DEPARTMENT NUMBER %02u", (unsigned)(k % 100u));
	return alertlog_add(&a);
}

static uint32_t check(uint32_t top)
{
	uint32_t last = alertlog_last(), n = alertlog_count(), k = 0;
	alert_t a;
	char text[ALERT_TEXT + 1];
	for (; k < n && alertlog_get(last - k, &a); k++) {
		uint32_t t = top - k;
		snprintf(text, sizeof text, "DEPARTMENT NUMBER %02u", (unsigned)(t % 100u));
		CHECK(a.time == t && a.dst == t * 3u && a.src == t * 5u && a.place == (t ^ 0x5555u) && a.channel == (uint16_t)t &&
		      a.minutes == 60 && a.kind == 1u + t % 3u && a.flags == ALERT_F_GROUP && a.tz == -28 && strcmp(a.text, text) == 0);
	}
	return k;
}

static uint32_t erases(void)
{
	uint32_t n = 0;
	for (uint32_t at = 0; at < 0x40000u; at += 4096u)
		n += sim_flash_erases(at);
	return n;
}

int main(void)
{
	callrec_info_t c;
	alert_t a;
	sim_flash_create(0x40000u, &map);

	// A radio from before: its history fills 8 sectors, no alerts. Then the area is split
	for (uint32_t calls = 100; calls <= 900; calls += 400) {
		memset(sim_flash_data + HIST, 0xFF, 0x8000u);
		map.history_size = 0x8000u;
		map.alerts_size = 0;
		boot();
		CHECK(alertlog_count() == 0 && !alertlog_get(1, &a));
		for (uint32_t k = 1; k <= calls; k++) {
			callhist_put(&(callrec_info_t){ .time = k, .frames = 50, .codec = 1 });
			callhist_poll();
		}
		map.history_size = 0x4000u;
		map.alerts_size = SECTORS * 4096u;
		boot();
		uint32_t whole = 0;
		for (uint32_t n = callhist_last(); n != 0 && n + callhist_count() > callhist_last(); n--)
			if (callhist_get(n, &c)) {
				whole++;
				CHECK(c.time == n);	// what is left is itself, never another call
			}
		if (calls <= 512u)
			CHECK(callhist_last() == calls && whole == calls);	// not round the new area yet: all of them
		CHECK(alertlog_count() == 0);
		for (uint32_t k = 1; k <= 3u; k++) {
			CHECK(add(k) && !add(99));	// one at a time
			alertlog_poll(false);
		}
		boot();
		CHECK(alertlog_count() == 3 && check(3) == 3);
	}

	// More than two rounds, a restart after each
	memset(sim_flash_data + HIST, 0xFF, 0x8000u);
	boot();
	for (uint32_t k = 1; k <= 2u * SLOTS + 70u; k++) {
		CHECK(add(k));
		alertlog_poll(false);
		alertlog_poll(false);
		uint32_t n = alertlog_count();
		CHECK(alertlog_last() == k && check(k) == n && n >= (k < SLOTS - 64u ? k : SLOTS - 128u));
		boot();
		CHECK(alertlog_last() == k && alertlog_count() == n && check(k) == n);
	}

	// The sector ahead is looked at once, not at every poll (it was read again and again while the log sat half way)
	memset(sim_flash_data + HIST, 0xFF, 0x8000u);
	boot();
	for (uint32_t k = 1; k <= SLOTS; k++) {
		CHECK(add(k));
		alertlog_poll(false);
		alertlog_poll(false);
		uint32_t r = sim_flash_reads();
		for (int j = 0; j < 20; j++)
			alertlog_poll(false);
		CHECK(sim_flash_reads() == r);
	}

	// During a call entries are written and nothing is erased; after it the sector ahead is made ready
	memset(sim_flash_data + HIST, 0xFF, 0x8000u);
	boot();
	for (uint32_t k = 1; k <= SLOTS + 40u; k++) {
		CHECK(add(k));
		alertlog_poll(false);
	}
	for (uint32_t k = 1; k <= 10u; k++) {
		uint32_t e = erases();
		CHECK(add(SLOTS + 40u + k));
		alertlog_poll(true);
		alertlog_poll(true);
		CHECK(erases() == e && alertlog_get(alertlog_last(), &a) && a.time == SLOTS + 40u + k);
	}

	// A power cut at every step of a write: the ones before it are all there, and the next is kept
	uint32_t cuts = 0;
	for (uint32_t at = 1; at < 70u; at++) {
		memset(sim_flash_data + HIST, 0xFF, 0x8000u);
		boot();
		for (uint32_t k = 1; k <= 64u; k++) {
			CHECK(add(k));
			alertlog_poll(false);
			alertlog_poll(false);
		}
		sim_flash_cut_after(at);
		add(65);
		alertlog_poll(false);
		boot();
		cuts++;
		uint32_t whole = 0;
		for (uint32_t n = 1; n <= alertlog_last(); n++)
			if (alertlog_get(n, &a)) {
				CHECK(a.time == n);
				whole++;
			}
		CHECK(whole >= 64u);
		CHECK(add(200));
		alertlog_poll(false);
		CHECK(alertlog_get(alertlog_last(), &a) && a.time == 200);
	}

	alertlog_clear();
	CHECK(alertlog_count() == 0 && !alertlog_get(1, &a));
	alertlog_poll(false);
	boot();
	CHECK(alertlog_count() == 0);
	CHECK(add(7));
	alertlog_poll(false);
	CHECK(alertlog_count() == 1 && check(7) == 1);
	printf("%s (%u power cuts)\n", failures ? "FAILED" : "all passed", (unsigned)cuts);
	return failures != 0;
}
