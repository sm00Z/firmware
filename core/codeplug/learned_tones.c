// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "config.h"
#if CONFIG_TONE_LEARN
#include <string.h>
#include "codeplug/learned_tones.h"
#include "codeplug/codeplug_kv.h"
#include "mdc/tonelearn.h"

#define BYTES	(LEARNED_TONES_MAX * LEARNED_TONE_BYTES)

static volatile uint8_t serial;

uint8_t learned_tones_serial(void) { return serial; }

static void unpack(const uint8_t *b, learned_tone_t *t)
{
	memset(t, 0, sizeof *t);
	t->a_dhz = (uint16_t)(b[0] | b[1] << 8);
	t->b_dhz = (uint16_t)(b[2] | b[3] << 8);
	t->a_ds = b[4];
	t->b_ds = b[5];
	t->flags = b[6];
	t->count = b[7];
	t->channel = (uint16_t)(b[8] | b[9] << 8);
	t->group = b[10] | (uint32_t)b[11] << 8 | (uint32_t)b[12] << 16;
	// b[13]: 0, for later
	memcpy(t->name, b + 14, FIRETONE_NAME_LEN);
}

static void pack(uint8_t *b, const learned_tone_t *t)
{
	b[0] = (uint8_t)t->a_dhz;
	b[1] = (uint8_t)(t->a_dhz >> 8);
	b[2] = (uint8_t)t->b_dhz;
	b[3] = (uint8_t)(t->b_dhz >> 8);
	b[4] = t->a_ds;
	b[5] = t->b_ds;
	b[6] = t->flags;
	b[7] = t->count;
	b[8] = (uint8_t)t->channel;
	b[9] = (uint8_t)(t->channel >> 8);
	b[10] = (uint8_t)t->group;
	b[11] = (uint8_t)(t->group >> 8);
	b[12] = (uint8_t)(t->group >> 16);
	b[13] = 0;
	size_t n = strnlen(t->name, FIRETONE_NAME_LEN);
	memset(b + 14, 0, FIRETONE_NAME_LEN);
	memcpy(b + 14, t->name, n);
}

uint8_t learned_tones_count(void)
{
	int len = codeplug_kv_get(CODEPLUG_KEY_LEARNED_TONES, NULL, 0);
	uint32_t n = len > 0 ? (uint32_t)len / LEARNED_TONE_BYTES : 0;
	return (uint8_t)(n > LEARNED_TONES_MAX ? LEARNED_TONES_MAX : n);
}

bool learned_tone(uint8_t i, learned_tone_t *out)
{
	uint8_t b[LEARNED_TONE_BYTES];
	if (i >= LEARNED_TONES_MAX ||
	    codeplug_kv_get_at(CODEPLUG_KEY_LEARNED_TONES, (uint16_t)(i * LEARNED_TONE_BYTES), b, sizeof b) < (int)sizeof b)
		return false;
	unpack(b, out);
	return true;
}

void learned_tone_entry(const learned_tone_t *t, uint8_t out[FIRETONE_ENTRY_BYTES])
{
	uint8_t b[LEARNED_TONE_BYTES];
	pack(b, t);
	memcpy(out, b, 6);
	memcpy(out + 6, b + 14, FIRETONE_NAME_LEN);
}

static bool same(const learned_tone_t *a, const learned_tone_t *b)
{
	return a->channel == b->channel &&
	       tonelearn_same(a->a_dhz, a->b_dhz, a->a_ds, a->b_ds, b->a_dhz, b->b_dhz, b->a_ds, b->b_ds);
}

static uint8_t work[BYTES];	// one storage job at a time

// The records into work: how many, and which is t (n: none)
static uint8_t load(const learned_tone_t *t, uint8_t *at)
{
	uint8_t n = learned_tones_count();
	learned_tone_t r;
	if (n != 0 && codeplug_kv_get(CODEPLUG_KEY_LEARNED_TONES, work, sizeof work) < (int)(n * LEARNED_TONE_BYTES))
		n = 0;
	for (*at = 0; *at < n; (*at)++) {
		unpack(work + *at * LEARNED_TONE_BYTES, &r);
		if (same(&r, t))
			break;
	}
	return n;
}

static bool store(uint8_t n)
{
	return n != 0 ? codeplug_kv_set(CODEPLUG_KEY_LEARNED_TONES, work, (uint16_t)(n * LEARNED_TONE_BYTES)) :
			codeplug_kv_remove(CODEPLUG_KEY_LEARNED_TONES);
}

static uint8_t longer(uint8_t a, uint8_t b) { return a > b ? a : b; }

learn_t learned_tone_heard(const learned_tone_t *t)
{
	static uint8_t since;		// times known pages were heard since the last write
	uint8_t at, n = load(t, &at);
	learned_tone_t r;
	if (at < n) {
		unpack(work + at * LEARNED_TONE_BYTES, &r);
		// The first times, and then every tenth page: a busy channel would write the flash day and night
		if (r.count >= 3u && ++since < 10u)
			return LEARN_KNOWN;
		since = 0;
		r.count = (uint8_t)(r.count < 3u ? r.count + 1u : r.count > 245u ? 255u : r.count + 10u);
		if (t->a_dhz < FIRETONE_DTMF_MARK) {	// the start or the end of one can be missed
			r.a_ds = longer(r.a_ds, t->a_ds);
			r.b_ds = longer(r.b_ds, t->b_ds);
		}
		if (t->group != 0)
			r.group = t->group;
		pack(work + at * LEARNED_TONE_BYTES, &r);
		return store(n) ? LEARN_KNOWN : LEARN_FAILED;
	}
	if (n == LEARNED_TONES_MAX) {
		uint8_t least = 255;
		for (uint8_t i = 0; i < n; i++) {
			unpack(work + i * LEARNED_TONE_BYTES, &r);
			if (r.name[0] == '\0' && (at == n || r.count < least)) {
				least = r.count;
				at = i;
			}
		}
		if (at == n)
			return LEARN_FULL;
		n--;
		memmove(work + at * LEARNED_TONE_BYTES, work + (at + 1u) * LEARNED_TONE_BYTES, (size_t)(n - at) * LEARNED_TONE_BYTES);
	}
	r = *t;
	r.count = 1;
	r.name[0] = '\0';
	pack(work + n * LEARNED_TONE_BYTES, &r);
	return store((uint8_t)(n + 1u)) ? LEARN_NEW : LEARN_FAILED;
}

bool learned_tone_name(const learned_tone_t *t, const char *name)
{
	uint8_t at, n = load(t, &at);
	learned_tone_t r;
	if (at == n)
		return false;
	unpack(work + at * LEARNED_TONE_BYTES, &r);
	size_t len = strnlen(name, FIRETONE_NAME_LEN);
	memset(r.name, 0, sizeof r.name);
	memcpy(r.name, name, len);
	pack(work + at * LEARNED_TONE_BYTES, &r);
	bool ok = store(n);
	serial++;
	return ok;
}

bool learned_tone_forget(const learned_tone_t *t)
{
	uint8_t at, n = load(t, &at);
	if (at == n)
		return true;
	n--;
	memmove(work + at * LEARNED_TONE_BYTES, work + (at + 1u) * LEARNED_TONE_BYTES, (size_t)(n - at) * LEARNED_TONE_BYTES);
	bool ok = store(n);
	serial++;
	return ok;
}
#endif
