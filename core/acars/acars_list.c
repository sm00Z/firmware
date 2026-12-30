// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The messages of aircraft (acars_list.h)
#include "config.h"
#if CONFIG_ACARS
#include "acars/acars_list.h"

// The first is used the most; docs/spec/acars.md 1
const uint32_t acars_hz[ACARS_CHANNELS] = { 131550000u, 130025000u, 129125000u, 130450000u, 131125000u, 131725000u, 131525000u,
	131825000u, 131450000u };

void acars_list_init(acars_list_t *l, uint32_t now_ms)
{
	memset(l, 0, sizeof *l);
	acars_reset(&l->rx);
	l->saved_ms = now_ms;
}

static void drop(acars_kept_t *k, uint16_t at)
{
	acars_head_t h;
	memcpy(&h, &k->log[at], sizeof h);
	uint16_t size = (uint16_t)(sizeof h + h.len);
	memmove(&k->log[at], &k->log[at + size], (size_t)(k->used - at - size));
	k->used = (uint16_t)(k->used - size);
}

// The last block into the list. One that says the same (aircraft repeat what isn't acknowledged, and test the link again
// and again) is counted and moves to the front; an acknowledgment without a text isn't kept
static __attribute__((noinline)) bool keep(acars_list_t *l, uint32_t now_ms)
{
	acars_kept_t *k = &l->kept;
	uint8_t *b = l->rx.block, n = 0, at = l->rx.len > 13u ? 13u : l->rx.len, w;
	acars_head_t h, o;
	memset(&h, 0, sizeof h);
	h.ms = now_ms;
	h.channel = k->channel;
	h.times = 1;
	for (uint8_t i = 1; i <= 7; i++)	// dots fill it up in front
		if (b[i] != '.' && b[i] > ' ' && b[i] < 127u)
			h.aircraft[n++] = (char)b[i];
	h.label[0] = (char)b[9];
	h.label[1] = (char)b[10];
	if (b[11] >= '0' && b[11] <= '9' && l->rx.len >= 23u) {	// from the aircraft: a number, and the flight
		for (uint8_t i = 0; i < 6; i++)
			h.flight[i] = b[17 + i] > ' ' && b[17 + i] < 127u ? (char)b[17 + i] : '\0';
		at = 23;
	}
	// The text in place, its line ends as one space each
	for (w = 0; at < l->rx.len; at++) {
		uint8_t c = b[at] < ' ' || b[at] > 126u ? ' ' : b[at];
		if (!(c == ' ' && b[at] != ' ' && (w == 0 || b[w - 1u] == ' ')))
			b[w++] = c;
	}
	while (w > 0 && b[w - 1u] == ' ')
		w--;
	h.len = w;
	if (w == 0 && h.label[0] == '_' && h.label[1] == 127)
		return false;
	for (uint16_t p = 0; p < k->used; p = (uint16_t)(p + sizeof o + o.len)) {
		memcpy(&o, &k->log[p], sizeof o);
		if (o.len == h.len && memcmp(o.aircraft, h.aircraft, sizeof o.aircraft) == 0 && memcmp(o.label, h.label, 2) == 0 &&
		    memcmp(&k->log[p + sizeof o], b, h.len) == 0) {
			h.times = o.times < 255u ? (uint8_t)(o.times + 1u) : o.times;
			h.id = o.id;
			drop(k, p);
			break;
		}
	}
	if (h.times == 1u)
		h.id = ++k->id;
	while (k->used + sizeof h + h.len > ACARS_LOG)
		drop(k, 0);
	memcpy(&k->log[k->used], &h, sizeof h);
	memcpy(&k->log[k->used + sizeof h], b, h.len);
	k->used = (uint16_t)(k->used + sizeof h + h.len);
	l->news = true;
	__asm__ volatile ("" : : : "memory");
	l->changes++;
	return true;
}

bool acars_list_feed(acars_list_t *l, const int16_t *pcm, size_t n, uint32_t now_ms)
{
	bool got = false;
	for (size_t i = 0; i < n; i++) {
		if (acars_sample(&l->rx, pcm[i])) {
			got |= keep(l, now_ms);
		}
	}
	return got;
}

void acars_list_restored(acars_list_t *l, size_t bytes, uint32_t at_ms, uint32_t away_s, uint32_t now_ms)
{
	acars_kept_t *k = &l->kept;
	acars_head_t h;
	uint16_t p = 0;
	bool ok = bytes == sizeof *k && k->used <= ACARS_LOG && k->channel < ACARS_CHANNELS;
	while (ok && p < k->used) {	// it must be whole heads and texts
		if (p + sizeof h > k->used)
			break;
		memcpy(&h, &k->log[p], sizeof h);
		p = (uint16_t)(p + sizeof h + h.len);
	}
	if (!ok || p != k->used) {
		memset(k, 0, sizeof *k);
		return;
	}
	for (p = 0; p < k->used;) {
		memcpy(&h, &k->log[p], sizeof h);
		h.aircraft[7] = h.flight[6] = '\0';
		uint32_t before = (at_ms - h.ms) / 1000u;	// it was heard this long before the list was kept
		if (!h.old && away_s == UINT32_MAX) {
			h.old = 1;
		} else if (!h.old) {
			if (away_s > ACARS_GONE_S || before > ACARS_GONE_S - away_s) {
				drop(k, p);
				continue;
			}
			h.ms = now_ms - (before + away_s) * 1000u;
		}
		memcpy(&k->log[p], &h, sizeof h);
		p = (uint16_t)(p + sizeof h + h.len);
	}
}

void acars_list_clear(acars_list_t *l)
{
	l->kept.used = 0;
	l->news = l->kept.channel != 0;		// the channel stays
	__asm__ volatile ("" : : : "memory");
	l->changes++;
}

uint32_t acars_list_next(acars_list_t *l)
{
	l->kept.channel = (uint8_t)((l->kept.channel + 1u) % ACARS_CHANNELS);
	l->news = true;
	acars_reset(&l->rx);
	return acars_hz[l->kept.channel];
}

// The radio task has the higher priority: what it broke into is read again. at: the message's place, 0xFF: the one with id
static bool read(const acars_list_t *l, uint8_t at, uint16_t id, uint8_t *count, acars_head_t *h, char *text, size_t max)
{
	const acars_kept_t *k = &l->kept;
	uint32_t before;
	bool found;
	do {
		acars_head_t o;
		uint8_t n = 0;
		before = l->changes;
		found = false;
		__asm__ volatile ("" : : : "memory");
		for (uint16_t p = 0; p + sizeof o <= k->used; p = (uint16_t)(p + sizeof o + o.len), n++) {
			memcpy(&o, &k->log[p], sizeof o);
			if (h == NULL || (at != 0xFF ? n != at : o.id != id) || p + sizeof o + o.len > ACARS_LOG)
				continue;
			*h = o;
			if (max != 0) {
				size_t w = o.len < max - 1u ? o.len : max - 1u;
				memcpy(text, &k->log[p + sizeof o], w);
				text[w] = '\0';
			}
			found = true;
		}
		if (count != NULL)
			*count = n;
		__asm__ volatile ("" : : : "memory");
	} while (before != l->changes);
	return found;
}

uint8_t acars_list_count(const acars_list_t *l)
{
	uint8_t n;
	(void)read(l, 0, 0, &n, NULL, NULL, 0);
	return n;
}

bool acars_list_at(const acars_list_t *l, uint8_t i, acars_head_t *h, char *text, size_t max)
{
	uint8_t n = acars_list_count(l);
	return i < n && read(l, (uint8_t)(n - 1u - i), 0, NULL, h, text, max);
}

bool acars_list_find(const acars_list_t *l, uint16_t id, acars_head_t *h, char *text, size_t max)
{
	return read(l, 0xFF, id, NULL, h, text, max);
}
#endif
