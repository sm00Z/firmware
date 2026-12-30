// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Pager tones learned (docs/spec/paging.md 4): core/mdc/tonelearn.c behind the fire tones' decoder on synthesized sound,
// and what is kept (core/codeplug/learned_tones.c) on a simulated flash
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim/sim_flash.h"
#include "storage/storage.h"
#include "settings/settings.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/learned_tones.h"
#include "mdc/tonelearn.h"

static int checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

void storage_lock(void) {}
void storage_unlock(void) {}
void storage_quick_lock(void) {}
void storage_quick_unlock(void) {}

#define FLASH_SIZE	0x200000u
static const hal_flash_map_t map = {
	.settings_addr = 0x11000u, .settings_size = 0x8000u, .journal_addr = 0x19000u,
	.openfw_eeprom = 0, .openfw_flash = 0x20000u, .openfw_end = FLASH_SIZE,
	.calibration_addr = 0x10000u, .calibration_size = 0x200u,
};
static band_t bands[] = { { 136000000, 174000000, true }, { 400000000, 480000000, true } };
const board_t board = { .name = "test", .bands = bands, .band_count = 2, .power_count = 9, .flash = &sim_flash };

#define RATE	8000u
static firetone_t dec;
static tonelearn_t learn;
static tonelearn_page_t got[64];
static int n_got;
static double phase, noise_amp;
static uint32_t rng = 12345;

static void take(void)
{
	if (learn.ready && n_got < 64) {
		got[n_got++] = learn.page;
		learn.ready = false;
	}
}

static void sound(double hz, double sec, double amp)
{
	int16_t b[160];
	uint32_t left = (uint32_t)lround(sec * RATE);
	while (left != 0) {
		uint32_t n = left < 160 ? left : 160;
		for (uint32_t i = 0; i < n; i++) {
			phase += 2.0 * M_PI * hz / RATE;
			rng = rng * 1103515245u + 12345u;
			b[i] = (int16_t)(amp * sin(phase) + noise_amp * ((double)(rng >> 8 & 0xFFFF) / 32768.0 - 1.0));
		}
		(void)firetone_feed(&dec, b, n);
		take();
		left -= n;
	}
}

static void silence(double sec)
{
	double was = noise_amp;
	noise_amp = 300;
	sound(100, sec, 0);
	noise_amp = was;
}

static void begin(void)
{
	firetone_init(&dec, RATE);
	tonelearn_reset(&learn);
	dec.learn = &learn;
	n_got = 0;
	silence(0.33);
}

static bool is(int i, double a, double b, double la, double lb)
{
	const tonelearn_page_t *p = &got[i];
	bool ok = i < n_got && fabs(p->a_dhz / 10.0 - a) <= a * 0.004 && fabs(p->b_dhz / 10.0 - b) <= b * 0.004 &&
	       fabs(p->a_ds / 10.0 - la) <= 0.25 && fabs(p->b_ds / 10.0 - lb) <= 0.25;
	if (!ok)
		printf("  page %d of %d: %u %u %u %u\n", i, n_got, p->a_dhz, p->b_dhz, p->a_ds, p->b_ds);
	return ok;
}

static void test_learn(void)
{
	// Two tones, in every pitch range, clean and noisy, starting anywhere in a block
	static const double pairs[][2] = { { 349.0, 600.9 }, { 288.5, 304.7 }, { 1006.9, 1251.4 }, { 2468.2, 2343.0 }, { 799.0, 330.5 } };
	for (unsigned n = 0; n < 3; n++) {
		noise_amp = n * 700.0;
		for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
			begin();
			silence(0.017 * i);
			sound(pairs[i][0], 1.0, 8000);
			sound(pairs[i][1], 3.0, 8000);
			silence(1);
			CHECK(n_got == 1 && is(0, pairs[i][0], pairs[i][1], 1, 3));
		}
	}
	noise_amp = 0;
	// Short tones, and a pause between them that the decoder allows
	begin(); sound(600.9, 0.6, 8000); sound(349.0, 1.0, 8000); silence(1);
	CHECK(n_got == 1 && is(0, 600.9, 349.0, 0.6, 1));
	begin(); sound(600.9, 1, 8000); silence(0.15); sound(349.0, 3, 8000); silence(1);
	CHECK(n_got == 1 && is(0, 600.9, 349.0, 1, 3));
	// Several pages in a row, without a pause
	begin();
	sound(349.0, 1, 8000); sound(600.9, 3, 8000); sound(1006.9, 1, 8000); sound(1251.4, 3, 8000); sound(799.0, 1, 8000); sound(330.5, 3, 8000);
	silence(1);
	CHECK(n_got == 3 && is(0, 349.0, 600.9, 1, 3) && is(1, 1006.9, 1251.4, 1, 3) && is(2, 799.0, 330.5, 1, 3));
	// A short tone ahead of the page isn't its A
	begin(); sound(1500, 0.5, 8000); sound(349.0, 1, 8000); sound(600.9, 3, 8000); silence(1);
	CHECK(n_got == 1 && is(0, 349.0, 600.9, 1, 3));
	// A long single one, also when the sound ends with it; and one before a page
	begin(); sound(1084.0, 8, 8000); silence(1);
	CHECK(n_got == 1 && is(0, 1084.0, 0, 8, 0));
	begin(); sound(349.0, 1, 8000); sound(600.9, 3, 8000); tonelearn_end(&learn); take();
	CHECK(n_got == 1 && is(0, 349.0, 600.9, 1, 3));
	begin(); sound(1084.0, 6, 8000); sound(349.0, 1, 8000); sound(600.9, 3, 8000); silence(1);
	CHECK(n_got == 2 && is(0, 1084.0, 0, 6, 0) && is(1, 349.0, 600.9, 1, 3));

	// No page: an alert tone, a siren's two tones, a warble, one that never ends, music's notes, speech, noise
	begin(); sound(1000, 2.5, 8000); silence(1); CHECK(n_got == 0);
	begin(); for (int i = 0; i < 12; i++) sound(i & 1 ? 700 : 900, 0.5, 8000); silence(1); CHECK(n_got == 0);
	begin(); for (int i = 0; i < 40; i++) sound(i & 1 ? 700 : 900, 0.12, 8000); silence(1); CHECK(n_got == 0);
	begin(); sound(1000, 40, 8000); silence(1); CHECK(n_got == 0);
	begin();
	static const double notes[] = { 440, 494, 523, 587, 523, 494, 440, 392, 440, 659 };
	for (int i = 0; i < 40; i++) sound(notes[i % 10], 0.2 + 0.1 * (i % 3), 8000);
	silence(1); CHECK(n_got == 0);
	begin();
	int16_t v[160];
	double p1 = 0, p2 = 0, p3 = 0;
	for (uint32_t i = 0; i < 120u * RATE; i++) {	// two minutes of a gliding voice
		double f0 = 140.0 + 60.0 * sin(2.0 * M_PI * 3.0 * i / RATE) + 30.0 * sin(2.0 * M_PI * 0.7 * i / RATE);
		p1 += 2.0 * M_PI * f0 / RATE; p2 += 2.0 * M_PI * 2.0 * f0 / RATE; p3 += 2.0 * M_PI * 3.7 * f0 / RATE;
		v[i % 160] = (int16_t)(6000.0 * sin(p1) + 4000.0 * sin(p2) + 2500.0 * sin(p3));
		if (i % 160 == 159) { (void)firetone_feed(&dec, v, 160); take(); }
	}
	CHECK(n_got == 0);
	begin(); noise_amp = 9000; sound(100, 120, 0); noise_amp = 0; CHECK(n_got == 0);

	// The decoder itself does nothing without the learner or a department
	begin(); dec.learn = NULL; sound(349.0, 1, 8000); sound(600.9, 3, 8000); silence(1);
	CHECK(n_got == 0 && dec.last_dhz == 0);
	// What was learned pages, as heard, when it is loaded as a department
	begin(); sound(1006.9, 1, 8000); sound(1251.4, 3, 8000); silence(1);
	learned_tone_t t = { .a_dhz = got[0].a_dhz, .b_dhz = got[0].b_dhz, .a_ds = got[0].a_ds, .b_ds = got[0].b_ds, .name = "Cedar Fire" };
	uint8_t e[FIRETONE_ENTRY_BYTES];
	learned_tone_entry(&t, e);
	firetone_init(&dec, RATE);
	firetone_clear(&dec, 1);
	CHECK(firetone_add(&dec, e) && firetone_ready(&dec) == 1 && strcmp(dec.e[0].name, "Cedar Fire") == 0);
	int16_t b[800];
	uint8_t page = 0;
	for (int k = 0; k < 40; k++) {
		for (int i = 0; i < 800; i++) {
			phase += 2.0 * M_PI * (k < 10 ? 1006.9 : 1251.4) / RATE;
			b[i] = (int16_t)(8000 * sin(phase));
		}
		page |= firetone_feed(&dec, b, 800);
	}
	CHECK(page == 1);
}

static void test_digits(void)
{
	tonelearn_page_t p;
	CHECK(tonelearn_digits("1234", &p) && p.a_dhz == 0xFF04 && p.b_dhz == 0x4321 && p.a_ds == 0 && p.b_ds == 0);
	firetone_entry_t e = { .a_dhz = p.a_dhz, .b_dhz = p.b_dhz };
	char code[FIRETONE_DTMF_MAX + 1];
	CHECK(tonelearn_digits("9A#*D05B", &p));
	e = (firetone_entry_t){ .a_dhz = p.a_dhz, .b_dhz = p.b_dhz, .a_ds = p.a_ds, .b_ds = p.b_ds };
	firetone_dtmf_code(&e, code);
	CHECK(strcmp(code, "9A#*D05B") == 0);
	CHECK(!tonelearn_digits("", &p) && !tonelearn_digits("5", &p) && !tonelearn_digits("123456789", &p) && !tonelearn_digits("12x", &p));
	CHECK(tonelearn_same(3490, 6009, 10, 30, 3510, 5990, 8, 25) && !tonelearn_same(3490, 6009, 10, 30, 3600, 6009, 10, 30));
	CHECK(!tonelearn_same(3490, 6009, 10, 30, 3490, 0, 10, 0) && tonelearn_same(3490, 0, 80, 0, 3490, 0, 50, 0));
	CHECK(tonelearn_same(0xFF04, 0x4321, 0, 0, 0xFF04, 0x4321, 0, 0) && !tonelearn_same(0xFF04, 0x4321, 0, 0, 0xFF04, 0x4322, 0, 0));
	CHECK(!tonelearn_same(0xFF04, 0x4321, 0, 0, 3490, 0x4321, 0, 0));
}

static learned_tone_t mk(uint16_t a, uint16_t b, uint16_t ch)
{
	return (learned_tone_t){ .a_dhz = a, .b_dhz = b, .a_ds = 9, .b_ds = b != 0 ? 29 : 0, .channel = ch };
}

static uint32_t erases(void)
{
	uint32_t n = 0;
	for (uint32_t s = 0; s < FLASH_SIZE; s += 4096u)
		n += sim_flash_erases(s);
	return n;
}

static void test_store(void)
{
	sim_flash_create(FLASH_SIZE, &map);
	CHECK(storage_init());
	settings_init();
	codeplug_init();
	learned_tone_t t, r = mk(3490, 6009, 3);
	CHECK(learned_tones_count() == 0 && !learned_tone(0, &t));
	r.group = 0x123456;
	r.flags = LEARNED_F_VOICE;
	CHECK(learned_tone_heard(&r) == LEARN_NEW && learned_tones_count() == 1 && learned_tone(0, &t) && !learned_tone(1, &t));
	CHECK(t.a_dhz == 3490 && t.b_dhz == 6009 && t.a_ds == 9 && t.b_ds == 29 && t.channel == 3 && t.count == 1 && t.name[0] == 0 &&
	      t.group == 0x123456 && t.flags == LEARNED_F_VOICE);
	// Again, a little off and longer: the same one, the longest kept. On another channel: another
	r = mk(3500, 6000, 3);
	r.b_ds = 31;
	CHECK(learned_tone_heard(&r) == LEARN_KNOWN && learned_tones_count() == 1 && learned_tone(0, &t) && t.count == 2 && t.b_ds == 31 &&
	      t.a_dhz == 3490 && t.group == 0x123456);
	r.channel = 4;
	CHECK(learned_tone_heard(&r) == LEARN_NEW && learned_tones_count() == 2);
	// A name, cut at its length; kept when it is heard again; the serial tells the radio core
	uint8_t s = learned_tones_serial();
	r = mk(3490, 6009, 3);
	CHECK(learned_tone_name(&r, "Pine Station One") && learned_tone(0, &t) && strcmp(t.name, "Pine Stati") == 0 && learned_tones_serial() != s);
	s = learned_tones_serial();
	CHECK(learned_tone_heard(&r) == LEARN_KNOWN && learned_tone(0, &t) && t.count == 3 && strcmp(t.name, "Pine Stati") == 0 && learned_tones_serial() == s);
	// A busy channel: a write every tenth page, and the count still right
	uint32_t w = erases();
	for (int i = 0; i < 100; i++)
		CHECK(learned_tone_heard(&r) == LEARN_KNOWN);
	CHECK(learned_tone(0, &t) && t.count == 103 && erases() - w <= 40);
	for (int i = 0; i < 200; i++)
		(void)learned_tone_heard(&r);
	CHECK(learned_tone(0, &t) && t.count == 255);
	// Full: the unnamed one heard least goes, never a named one
	for (uint16_t i = 2; i < LEARNED_TONES_MAX; i++) {
		learned_tone_t x = mk((uint16_t)(5000 + 500 * i), 0, 9);
		CHECK(learned_tone_heard(&x) == LEARN_NEW);
		if (i != 7)
			CHECK(learned_tone_heard(&x) == LEARN_KNOWN);
	}
	CHECK(learned_tones_count() == LEARNED_TONES_MAX);
	r = mk(3500, 6000, 4);
	CHECK(learned_tone_heard(&r) == LEARN_KNOWN);
	learned_tone_t x = mk(20000, 21000, 9);
	CHECK(learned_tone_heard(&x) == LEARN_NEW && learned_tones_count() == LEARNED_TONES_MAX);
	CHECK(learned_tone(15, &t) && t.a_dhz == 20000 && learned_tone(7, &t) && t.a_dhz == 9000 && learned_tone(0, &t) && t.name[0] == 'P');
	for (uint8_t i = 0; i < LEARNED_TONES_MAX; i++) {
		CHECK(learned_tone(i, &t) && learned_tone_name(&t, "Mesa"));
	}
	x = mk(25000, 0, 9);
	CHECK(learned_tone_heard(&x) == LEARN_FULL && !learned_tone_name(&x, "no") && learned_tones_count() == LEARNED_TONES_MAX);
	// A name taken away; forgotten, the last one leaves nothing
	CHECK(learned_tone(5, &t) && learned_tone_name(&t, "") && learned_tone(5, &t) && t.name[0] == 0);
	while (learned_tones_count() != 0)
		CHECK(learned_tone(0, &t) && learned_tone_forget(&t));
	CHECK(learned_tone_forget(&t) && codeplug_kv_get(CODEPLUG_KEY_LEARNED_TONES, NULL, 0) < 0);
	// Touch tones: only the same digits are the same
	tonelearn_page_t p;
	CHECK(tonelearn_digits("1234", &p));
	learned_tone_t d = { .a_dhz = p.a_dhz, .b_dhz = p.b_dhz, .a_ds = p.a_ds, .b_ds = p.b_ds, .channel = 3 };
	CHECK(learned_tone_heard(&d) == LEARN_NEW && learned_tone_heard(&d) == LEARN_KNOWN && learned_tones_count() == 1);
	CHECK(tonelearn_digits("1235", &p));
	d.b_dhz = p.b_dhz;
	CHECK(learned_tone_heard(&d) == LEARN_NEW && learned_tones_count() == 2);
	// Something else's record, cut off: what is whole counts
	uint8_t odd[LEARNED_TONE_BYTES + 5] = { 0xA2, 0x0D };
	CHECK(codeplug_kv_set(CODEPLUG_KEY_LEARNED_TONES, odd, sizeof odd) && learned_tones_count() == 1 && learned_tone(0, &t) && t.a_dhz == 3490);
	CHECK(sim_flash_violations() == 0);
}

int main(void)
{
	test_learn();
	test_digits();
	test_store();
	printf("toneLearnTest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
