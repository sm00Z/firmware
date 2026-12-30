// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Aircraft's messages (acars/): the receiver against noise and damage, the list and what is kept of it
#include <stdio.h>
#include <stdlib.h>
#include "acars_signal.h"
#include "acars/acars_list.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static acars_list_t l;
static int16_t pcm[20000];
static acars_head_t h;
static char text[ACARS_TEXT_MAX + 1u];

static bool say(const char *reg, const char *label, const char *flight, const char *t, const ctx_t *c, uint32_t now)
{
	int n = ctx_message(reg, label, flight, t, c, pcm, 20000);
	bool got = false;
	for (int i = 0; i < n; i += 37)		// in pieces, as the radio reads them
		got |= acars_list_feed(&l, pcm + i, (size_t)(n - i < 37 ? n - i : 37), now);
	memset(pcm, 0, 200 * sizeof pcm[0]);
	return acars_list_feed(&l, pcm, 200, now) || got;
}

static void test_receive(void)
{
	ctx_t c = CTX_CLEAN;
	acars_list_init(&l, 0);
	CHECK(say("N1234A", "H1", "XA0123", "TEST MESSAGE", &c, 1000));
	CHECK(acars_list_count(&l) == 1 && acars_list_at(&l, 0, &h, text, sizeof text));
	CHECK(strcmp(h.aircraft, "N1234A") == 0 && strcmp(h.flight, "XA0123") == 0 && memcmp(h.label, "H1", 2) == 0);
	CHECK(strcmp(text, "TEST MESSAGE") == 0 && h.len == 12 && h.ms == 1000 && h.times == 1 && !acars_list_at(&l, 1, &h, NULL, 0));
	// Wherever the samples fall, at any level a receiver gives, with an offset
	int hits = 0, all = 0;
	for (int f = 0; f < 10; f++) {
		static const double levels[] = { 300, 1000, 5000, 16000, 30000 };
		for (int k = 0; k < 5; k++) {
			c = CTX_CLEAN;
			c.first = f / 10.0;
			c.level = levels[k];
			c.dc = levels[k] / 20;
			acars_list_init(&l, 0);
			hits += say("N1234A", "H1", "XA0123", "ANY PHASE AND LEVEL 0123456789", &c, 1);
			all++;
		}
	}
	printf("phases and levels: %d of %d\n", hits, all);
	CHECK(hits == all);
	// Each damaged bit is found: nothing wrong is ever shown
	c = CTX_CLEAN;
	for (int d = 0; d < 260; d++) {
		c.damage = d;
		acars_list_init(&l, 0);
		CHECK(!say("N1234A", "H1", "XA0123", "TEST MESSAGE", &c, 1));
	}
	// Two in a row, and one cut off before another
	c = CTX_CLEAN;
	acars_list_init(&l, 0);
	int n = ctx_message("N1", "H1", "XA0001", "CUT OFF IN THE MIDDLE", &c, pcm, 20000);
	acars_list_feed(&l, pcm, (size_t)(n / 2), 1);
	CHECK(say("N2", "H1", "XA0002", "AND ANOTHER", &c, 2) && say("N3", "H1", "XA0003", "AND A THIRD", &c, 3));
	CHECK(acars_list_count(&l) == 2);
	// Noise
	static const double snr[] = { 20, 14, 12, 10 };
	for (int s = 0; s < 4; s++) {
		hits = 0;
		for (int i = 0; i < 40; i++) {
			c = CTX_CLEAN;
			c.noise = c.level / sqrt(2) / pow(10, snr[s] / 20);
			c.first = (i % 10) / 10.0;
			c.seed = (uint32_t)(i + 1);
			acars_list_init(&l, 0);
			hits += say("N1234A", "H1", "XA0123", "POSITION N39000W094000,CEDAR,1204,350", &c, 1);
		}
		printf("signal %g dB over the noise in 4 kHz: %d of 40\n", snr[s], hits);
		CHECK(s > 1 || hits >= (s == 0 ? 40 : 36));
	}
	// Ten minutes of noise and of silence: nothing
	uint32_t seed = 77;
	acars_list_init(&l, 0);
	for (int k = 0; k < 600; k++) {
		for (int i = 0; i < 8000; i++) {
			seed = seed * 1664525u + 1013904223u;
			pcm[i] = (int16_t)(k % 20 == 0 ? 0 : (int32_t)seed >> (17 + k % 4));
		}
		CHECK(!acars_list_feed(&l, pcm, 8000, 1));
	}
}

static uint32_t kept_ok(void)	// the log is whole: heads and texts to its end
{
	uint16_t p = 0;
	acars_head_t o;
	while (p < l.kept.used) {
		memcpy(&o, &l.kept.log[p], sizeof o);
		p = (uint16_t)(p + sizeof o + o.len);
	}
	return p == l.kept.used && p <= ACARS_LOG;
}

static void test_list(void)
{
	ctx_t c = CTX_CLEAN;
	acars_list_init(&l, 0);
	// From the ground: no flight, its text from the start. Without an aircraft: to all
	CHECK(say("N7", "H1", NULL, "GATE 12", &c, 1) && acars_list_at(&l, 0, &h, text, sizeof text));
	CHECK(h.flight[0] == '\0' && strcmp(h.aircraft, "N7") == 0 && strcmp(text, "GATE 12") == 0);
	CHECK(say("", "SQ", NULL, "02XSCEDAR", &c, 1) && acars_list_at(&l, 0, &h, text, sizeof text) && h.aircraft[0] == '\0');
	// Line ends as one space, none at the ends; odd characters as spaces
	CHECK(say("N8", "80", "XA0008", "\r\nONE\r\n\r\nTWO \x01""END\r\n", &c, 2) && acars_list_at(&l, 0, &h, text, sizeof text));
	CHECK(strcmp(text, "ONE TWO END") == 0);
	// An acknowledgment isn't kept, a link test is, and counted
	uint8_t n = acars_list_count(&l);
	CHECK(!say("N9", "_\x7f", NULL, "", &c, 3) && acars_list_count(&l) == n);
	CHECK(say("N9", "Q0", "XA0009", "", &c, 3) && say("N8", "H1", "XA0008", "BETWEEN", &c, 4) && say("N9", "Q0", "XA0009", "", &c, 5));
	CHECK(acars_list_count(&l) == n + 2 && acars_list_at(&l, 0, &h, text, sizeof text) && h.times == 2 && h.ms == 5 && text[0] == '\0');
	uint16_t id = h.id;
	CHECK(say("N8", "H1", "XA0008", "NEWER", &c, 6) && acars_list_find(&l, id, &h, NULL, 0) && strcmp(h.aircraft, "N9") == 0);
	// The text cut to the room it is read into
	char small[4];
	CHECK(acars_list_at(&l, 0, &h, small, sizeof small) && strcmp(small, "NEW") == 0 && h.len == 5);
	// The longest text; one longer is no message
	char longest[260];
	memset(longest, 'X', sizeof longest);
	longest[210] = '\0';
	CHECK(say("N10", "H1", "XA0010", longest, &c, 7) && acars_list_at(&l, 0, &h, text, sizeof text) && h.len == 210);
	memset(longest, 'X', 240);
	longest[240] = '\0';
	CHECK(!say("N10", "H1", "XA0010", longest, &c, 7));
	// Many: the oldest go
	for (unsigned i = 0; i < 300; i++) {
		char t[220];
		unsigned w = i * 7u % 200u;
		memset(t, 'A' + i % 26u, w);
		snprintf(t + w, sizeof t - w, "%u", i);
		CHECK(say("N11", "H1", "XA0011", t, &c, 100 + i) && kept_ok());
		CHECK(acars_list_at(&l, 0, &h, text, sizeof text) && strcmp(text, t) == 0);
	}
	CHECK(!acars_list_find(&l, id, &h, NULL, 0));
	printf("%u messages kept of the last ones\n", acars_list_count(&l));
	// Kept: ten minutes later with the time known; without it "earlier"; too long ago gone
	acars_kept_t kept = l.kept;
	n = acars_list_count(&l);
	acars_list_init(&l, 5000);
	l.kept = kept;
	acars_list_restored(&l, sizeof kept, 400, 600, 700000);
	CHECK(acars_list_count(&l) == n && acars_list_at(&l, 0, &h, NULL, 0) && h.ms == 700000 - 600000 && !h.old);
	acars_list_init(&l, 5000);
	l.kept = kept;
	acars_list_restored(&l, sizeof kept, 400, UINT32_MAX, 5000);
	CHECK(acars_list_count(&l) == n && acars_list_at(&l, n - 1, &h, NULL, 0) && h.old);
	l.kept.channel = 3;
	acars_list_restored(&l, sizeof kept, 400, ACARS_GONE_S + 1u, 5000);
	CHECK(acars_list_count(&l) == n);			// (old already: how long isn't known)
	acars_list_init(&l, 5000);
	l.kept = kept;
	acars_list_restored(&l, sizeof kept, 400, ACARS_GONE_S + 1u, 5000);
	CHECK(acars_list_count(&l) == 0 && kept_ok());
	// Anything else in its place gives an empty list, never a read past its end
	srand(5);
	for (int k = 0; k < 20000; k++) {
		l.kept = kept;
		for (int i = 0; i < 1 + k % 9; i++)
			((uint8_t *)&l.kept)[(unsigned)rand() % (k % 2 ? 80u : sizeof l.kept)] = (uint8_t)rand();
		acars_list_restored(&l, k % 50 == 0 ? 100 : sizeof kept, 400, 600, 700000);
		CHECK(kept_ok() && l.kept.channel < ACARS_CHANNELS);
		n = acars_list_count(&l);
		for (uint8_t i = 0; i < n; i++)
			CHECK(acars_list_at(&l, i, &h, text, sizeof text) && memchr(h.aircraft, 0, 8) != NULL && memchr(h.flight, 0, 7) != NULL);
	}
	// The channels in turn; clearing keeps the one picked
	acars_list_init(&l, 0);
	for (unsigned i = 1; i <= ACARS_CHANNELS; i++)
		CHECK(acars_list_next(&l) == acars_hz[i % ACARS_CHANNELS]);
	(void)acars_list_next(&l);
	acars_list_clear(&l);
	CHECK(l.kept.channel == 1 && l.news && acars_list_count(&l) == 0);
}

#ifdef ACARS_REAL	// samples of a real radio, not in the project: make's EXTRA gives their header
#include ACARS_REAL
static void test_real(const int16_t *a)
{
	acars_list_init(&l, 0);
	for (int i = 0; i < 10; i++)
		acars_list_feed(&l, a, 1024, (uint32_t)i);
	CHECK(acars_list_count(&l) == 1 && acars_list_at(&l, 0, &h, text, sizeof text));
	printf("from a radio: %s %.2s, %u times\n", h.aircraft, h.label, h.times);
}
#endif

int main(void)
{
	test_receive();
	test_list();
#ifdef ACARS_REAL
	test_real(dm32_audio);
	test_real(dm32_audio_strong);
#endif
	if (fails)
		printf("acarsTest: %d FAILED\n", fails);
	else
		printf("acarsTest: all passed (receiver %zu bytes, list %zu)\n", sizeof(acars_rx_t), sizeof(acars_list_t));
	return fails != 0;
}
