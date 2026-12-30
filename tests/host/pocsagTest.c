// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Pager messages (core/pager/pocsag.c): made here as a network sends them, through what a radio does to them: noise, a
// receiver off its frequency, a high pass, a clock that is off. The addresses and texts are made up.
#include "pager/pocsag.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d ", __func__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t bit[60000];
static unsigned nbits;
static void word(uint32_t w) { for (int i = 31; i >= 0; i--) bit[nbits++] = (w >> i) & 1; }
static uint32_t coded(uint32_t d)	// 21 bits
{
	uint32_t r = d << 10;
	for (int i = 30; i >= 10; i--) if (r >> i & 1) r ^= 0x769u << (i - 10);
	uint32_t w = (d << 10 | r) << 1;
	return w | (uint32_t)__builtin_parity(w);
}
static uint32_t frame[400];
static unsigned slot;
static void at(uint32_t w) { frame[slot++] = w; }
// A page goes in its address's frame; width 7 text, 4 numbers, 0 a tone only
static void add(uint32_t address, unsigned fn, unsigned width, const char *s)
{
	while (slot % 16 != (address & 7) * 2) at(0x7A89C197);
	at(coded((address >> 3) << 2 | fn));
	uint32_t d = 0;
	unsigned n = 0, len = (unsigned)strlen(s) * width;
	for (unsigned i = 0; width && (i < len || n % 20); i++) {
		unsigned v = i < len ? width == 7 ? (unsigned)s[i / 7] : (unsigned)(strchr("0123456789*U -)(", s[i / 4]) - "0123456789*U -)(") : width == 4 ? 12u : 0u;
		d = d << 1 | (v >> (i % width) & 1);
		if (++n % 20 == 0) { at(coded(1u << 20 | (d & 0xFFFFF))); d = 0; }
	}
}
static void begin(void) { nbits = slot = 0; }
static void end(void)
{
	while (slot % 16) at(0x7A89C197);
	for (int i = 0; i < 576; i++) bit[nbits++] = !(i & 1);
	for (unsigned i = 0; i < slot; i++) { if (i % 16 == 0) word(0x7CD215D8); word(frame[i]); }
}

typedef struct { double noise, offset, hp, ppm, bw, amp, start; bool inv; unsigned lead, tail, seed; } air_t;
#define AIR .bw = 3000, .amp = 6000, .lead = 4000, .tail = 4000
static double gauss(void) { return sqrt(-2 * log((rand() + 1.0) / (RAND_MAX + 2.0))) * cos(6.2831853 * rand() / RAND_MAX); }
static pocsag_t rx;
static void play(unsigned rate, air_t a)
{
	srand(a.seed);
	double r = rate * (1 + a.ppm * 1e-6) / 8000, y1 = 0, y2 = 0, hx = 0, hy = 0;
	double k = 1 - exp(-6.2831853 * a.bw / 64000), hk = exp(-6.2831853 * a.hp / 8000);
	unsigned total = a.lead + (unsigned)(nbits / r) + a.tail;
	int16_t buf[256]; unsigned n = 0;
	for (unsigned i = 0; i < total; i++) {
		for (int s = 0; s < 8; s++) {
			double t = (i + s / 8.0 - a.lead) * r + a.start;
			double v = t >= 0 && t < nbits ? (bit[(unsigned)t] ? -1 : 1) * a.amp * (a.inv ? -1 : 1) + a.offset : 0;	// a 1 is the lower frequency
			y1 += k * (v - y1); y2 += k * (y1 - y2);
		}
		bool on = i >= a.lead && i < total - a.tail;
		double v = y2 + gauss() * (on ? a.noise : 9000);	// no carrier: the discriminator's own noise
		hy = hk * (hy + v - hx); hx = v;
		v = a.hp ? hy : v;
		buf[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
		if (n == 256 || i + 1 == total) { pocsag_feed(&rx, buf, n, 1000 + i / 8); n = 0; }
	}
}
static bool got(uint16_t i, uint32_t address, unsigned fn, unsigned rate, const char *s)
{
	pocsag_page_t g;
	return pocsag_page(&rx, i, &g) && g.address == address && g.function == fn && g.bps == rate && !strcmp(g.text, s) && g.len == strlen(s);
}
static const char *shown(uint16_t i)
{
	static char s[260]; pocsag_page_t g;
	if (!pocsag_page(&rx, i, &g)) return "none";
	snprintf(s, sizeof s, "%u/%c %u x%u \"%s\"", (unsigned)g.address, 'A' + g.function, g.bps, g.times, g.text);
	return s;
}
static const unsigned rates[] = { 512, 1200, 2400 };

static void test_repair(void)
{
	CHECK(coded((0x7A89C197u >> 11)) == 0x7A89C197u && coded(0x7CD215D8u >> 11) == 0x7CD215D8u, "the code");
	for (int t = 0; t < 40; t++) {
		uint32_t w = coded((uint32_t)rand() & 0x1FFFFF);
		for (int i = 0; i < 32; i++) for (int j = 0; j <= i; j++) {
			uint32_t v = w ^ (1u << i) ^ (i == j ? 0 : 1u << j);
			int n = pocsag_repair(&v);
			CHECK(v == w && n == (i == j ? 1 : 2), "bits %d %d", i, j);
			for (int m = 0; m < j; m += 5) { uint32_t u = w ^ (1u << i) ^ (1u << j) ^ (1u << m); if (i != j) CHECK(pocsag_repair(&u) != 0 && (u != w), "three wrong bits"); }
		}
	}
}

static void test_pages(void)
{
	static const char *text = "CEDAR FIRE: smoke at 12 Mesa Rd, cross Harbor St. Eng 4 (respond) #0071";
	for (int r = 0; r < 3; r++) for (int inv = 0; inv < 2; inv++) for (int o = 0; o < 10; o++) {
		begin(); add(1234567, 3, 7, text); add(98760, 0, 4, "555-0142 911"); add(2097151, 1, 0, ""); end();
		pocsag_init(&rx);
		play(rates[r], (air_t){ AIR, .inv = inv, .start = -o / 10.0, .seed = (unsigned)o + 1, .noise = 600 });
		CHECK(pocsag_count(&rx) == 3 && got(2, 1234567, 3, rates[r], text) && got(1, 98760, 0, rates[r], "555-0142 911") && got(0, 2097151, 1, rates[r], ""),
		      "%u inv %d: %d pages, %s", rates[r], inv, pocsag_count(&rx), shown(2));
	}
}

// How much of it gets through, for each hardship
static int score(unsigned rate, air_t a, int n)
{
	int ok = 0;
	for (int i = 0; i < n; i++) {
		begin(); add(700000u + (unsigned)i, 2, 7, "Pine station: call 555-0199 about the 4 PM meeting"); add(12345, 0, 4, "0000000000000000"); end();
		pocsag_init(&rx); a.seed = (unsigned)i + 7; a.start = -i * 0.137; play(rate, a);
		ok += got(1, 700000u + (unsigned)i, 2, rate, "Pine station: call 555-0199 about the 4 PM meeting") && got(0, 12345, 0, rate, "0000000000000000");
	}
	return ok;
}
static void test_hardship(bool print)
{
	static const struct { const char *what; air_t a; int want[3]; } t[] = {
		{ "noise 1/2 of the signal", { AIR, .noise = 3000 }, { 20, 20, 20 } },
		{ "noise 2/3", { AIR, .noise = 4000 }, { 20, 20, 6 } },
		{ "noise as strong", { AIR, .noise = 6000 }, { 20, 10, 0 } },
		{ "off frequency by half the signal", { AIR, .noise = 1200, .offset = 3000 }, { 20, 20, 20 } },
		{ "off by as much as the signal", { AIR, .noise = 1200, .offset = -6000 }, { 20, 20, 20 } },
		{ "clock 200 ppm fast", { AIR, .noise = 1200, .ppm = 200 }, { 20, 20, 20 } },
		{ "clock 1000 ppm slow", { AIR, .noise = 1200, .ppm = -1000 }, { 20, 20, 20 } },
		{ "high pass 5 Hz", { AIR, .noise = 1200, .hp = 5 }, { 20, 20, 20 } },
		{ "high pass 10 Hz", { AIR, .noise = 1200, .hp = 10 }, { 20, 20, 20 } },
		{ "high pass 20 Hz", { AIR, .noise = 1200, .hp = 20 }, { 0, 20, 20 } },
		{ "high pass 60 Hz", { AIR, .noise = 1200, .hp = 60 }, { 0, 20, 20 } },
		{ "weak audio", { .bw = 3000, .amp = 300, .noise = 60, .lead = 4000, .tail = 4000 }, { 20, 20, 20 } },
		{ "narrow, 1500 Hz", { .bw = 1500, .amp = 6000, .noise = 1200, .lead = 4000, .tail = 4000 }, { 20, 20, 20 } },
	};
	for (unsigned i = 0; i < sizeof t / sizeof *t; i++) {
		if (print) printf("%-36s", t[i].what);
		for (int r = 0; r < 3; r++) {
			int n = score(rates[r], t[i].a, 20);
			if (print) printf(" %5u: %2d/20", rates[r], n);
			else CHECK(n >= t[i].want[r], "%s at %u: %d of 20", t[i].what, rates[r], n);
		}
		if (print) printf("\n");
	}
}

static void test_noise(int minutes)
{
	pocsag_init(&rx); srand(99);
	int pages = 0;
	for (int i = 0; i < minutes * 60 * 8000 / 256; i++) {
		int16_t b[256];
		for (int k = 0; k < 256; k++) { double v = gauss() * 9000; b[k] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
		pages += pocsag_feed(&rx, b, 256, (uint32_t)i * 32);
	}
	CHECK(pages <= minutes / 60, "%d pages in %d minutes of noise, one %s", pages, minutes, shown(0));
	printf("%d minutes of noise: %d false pages\n", minutes, pages);
}

static void test_damage(void)
{
	// One word past repair: a hole, the rest kept. The sync word of the second batch worn by three bits
	const char *text = "Harbor pump 3 is down. Harbor pump 3 is down. Harbor pump 3 is down.";
	begin(); add(8, 1, 7, text); end();
	bit[576 + 32 * 5 + 3] ^= 1; bit[576 + 32 * 5 + 9] ^= 1; bit[576 + 32 * 5 + 20] ^= 1;
	for (int i = 2; i < 5; i++) bit[576 + 32 * 17 + i * 5] ^= 1;
	pocsag_init(&rx); play(1200, (air_t){ AIR, .noise = 300 });
	pocsag_page_t g;
	CHECK(pocsag_page(&rx, 0, &g) && g.address == 8 && strchr(g.text, '?') && !strcmp(g.text + 24, text + 24), "a hole: %s", shown(0));
	// The carrier goes in the middle of a page: what came is shown
	begin(); add(16, 1, 7, text); end(); nbits = 576 + 32 * 10;
	pocsag_init(&rx); play(1200, (air_t){ AIR, .noise = 300 });
	CHECK(pocsag_page(&rx, 0, &g) && g.address == 16 && !strncmp(g.text, text, 18), "cut off: %s", shown(0));
}

static void test_kinds(void)
{
	begin(); add(24, 3, 4, "555-0123 0000"); add(32, 0, 7, "Valley: meeting moved to noon"); add(40, 0, 4, "1(555)0142"); end();
	pocsag_init(&rx); play(1200, (air_t){ AIR, .noise = 300 });
	CHECK(got(2, 24, 3, 1200, "555-0123 0000"), "numbers under D: %s", shown(2));
	CHECK(got(1, 32, 0, 1200, "Valley: meeting moved to noon"), "text under A: %s", shown(1));
	CHECK(got(0, 40, 0, 1200, "1(555)0142"), "brackets in a number: %s", shown(0));
}

static void test_list(void)
{
	pocsag_init(&rx);
	pocsag_page_t g;
	CHECK(pocsag_count(&rx) == 0 && !pocsag_page(&rx, 0, &g), "empty");
	begin(); add(100, 1, 7, "Same page"); add(200, 1, 7, "Other"); add(100, 1, 7, "Same page"); end();
	play(2400, (air_t){ AIR, .noise = 300 });
	CHECK(pocsag_count(&rx) == 2 && pocsag_page(&rx, 0, &g) && g.address == 100 && g.times == 2 && g.at_ms > 1000, "a copy: %s", shown(0));
	char s[260];
	for (int i = 0; i < 60; i++) {
		int n = snprintf(s, sizeof s, "Page %d ", i);
		for (; n < 20 + (i * 37) % 200; n++) s[n] = (char)('a' + (n + i) % 26);
		s[n] = 0;
		begin(); add(5000u + (unsigned)i, 3, 7, s); end();
		play(2400, (air_t){ AIR, .noise = 300 });
		s[POCSAG_TEXT_MAX] = 0;
		CHECK(got(0, 5000u + (unsigned)i, 3, 2400, s), "%d: %s (lock %u, count %u)", i, shown(0), rx.lock, pocsag_count(&rx));
	}
	uint16_t n = pocsag_count(&rx);
	CHECK(n >= 10 && !pocsag_page(&rx, n, &g), "%u kept", n);
	for (uint16_t i = 0; i < n; i++) CHECK(pocsag_page(&rx, i, &g) && g.address == 5059u - i, "%u: %s", i, shown(i));
}

// The owner's pagers: marked in the list, or the only ones kept
static void test_own(void)
{
	pocsag_page_t g;
	const uint32_t mine[] = { 200, 1999999 };
	begin(); add(100, 1, 7, "Not mine"); add(200, 1, 7, "Mine"); add(300, 2, 7, "Nor this"); add(1999999, 0, 4, ""); end();
	pocsag_init(&rx); pocsag_own(&rx, mine, 2); play(1200, (air_t){ AIR, .noise = 300 });
	CHECK(pocsag_count(&rx) == 4 && pocsag_page(&rx, 0, &g) && g.own == 2 && pocsag_page(&rx, 1, &g) && g.own == 0 && g.function == 2 && pocsag_page(&rx, 2, &g) && g.own == 1, "marked: %s", shown(0));
	uint32_t changes = rx.changes;
	pocsag_only(&rx, true);
	CHECK(rx.changes != changes && pocsag_count(&rx) == 2 && got(0, 1999999, 0, 1200, "") && got(1, 200, 1, 1200, "Mine"), "the others go: %s", shown(0));
	pocsag_init(&rx); pocsag_own(&rx, mine, 2); pocsag_only(&rx, true); play(1200, (air_t){ AIR, .noise = 300 });
	CHECK(pocsag_count(&rx) == 2 && got(1, 200, 1, 1200, "Mine"), "only mine: %s", shown(0));
	pocsag_only(&rx, false); play(1200, (air_t){ AIR, .noise = 300 });
	CHECK(pocsag_count(&rx) == 4, "all again: %u", pocsag_count(&rx));
	uint32_t many[40];
	for (unsigned i = 0; i < 40; i++) many[i] = i == 39 ? 100 : 5000 + i;
	pocsag_own(&rx, many, 40);
	CHECK(rx.own_n == POCSAG_OWN, "at most %u", rx.own_n);
}

int main(int argc, char **argv)
{
	if (argc > 1) { test_hardship(true); test_noise(atoi(argv[1])); return 0; }
	test_repair(); test_pages(); test_hardship(false); test_damage(); test_kinds(); test_list(); test_own(); test_noise(60);
	printf("%s pocsagTest: %d checks, %d failed\n", fails ? "FAILED" : "PASSED", checks, fails);
	return fails != 0;
}
