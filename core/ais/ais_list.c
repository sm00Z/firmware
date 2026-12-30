// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The boats heard (ais_list.h)
#include "config.h"
#if CONFIG_AIS
#include "ais/ais_list.h"

void ais_list_init(ais_list_t *l, uint32_t now_ms)
{
	memset(l, 0, sizeof *l);
	ais_reset(&l->rx);
	l->tuned_ms = l->saved_ms = now_ms;
}

static bool newer(const ais_station_t *a, const ais_station_t *b)
{
	return a->old != b->old ? b->old != 0 : (int32_t)(a->ms - b->ms) > 0;
}

// The last message into its station. A new station takes a free place, or the one of the station not heard for longest
static __attribute__((noinline)) bool keep(ais_list_t *l, uint32_t now_ms)
{
	uint32_t mmsi = ais_mmsi(l->rx.frame);
	ais_station_t s, *to = &l->st[0];
	if (mmsi == 0)
		return false;
	for (uint8_t i = 0; i < AIS_KEPT; i++) {
		ais_station_t *k = &l->st[i];
		if (k->mmsi == mmsi) {
			to = k;
			break;
		}
		if (to->mmsi != 0 && (k->mmsi == 0 || newer(to, k)))
			to = k;
	}
	if (to->mmsi == mmsi)
		s = *to;
	else
		ais_new(&s, mmsi);
	if (!ais_take(l->rx.frame, l->rx.len, &s))
		return false;
	s.ms = now_ms;
	s.old = 0;
	*to = s;
	l->news = true;
	__asm__ volatile ("" : : : "memory");
	l->changes++;
	return true;
}

bool ais_list_feed(ais_list_t *l, const int16_t *pcm, size_t n, uint32_t now_ms)
{
	bool got = false;
	for (size_t i = 0; i < n; i++)
		if (ais_sample(&l->rx, pcm[i]))
			got |= keep(l, now_ms);
	return got;
}

void ais_list_restored(ais_list_t *l, size_t bytes, uint32_t at_ms, uint32_t away_s, uint32_t now_ms)
{
	if (bytes != sizeof l->st) {
		memset(l->st, 0, sizeof l->st);
		return;
	}
	for (uint8_t i = 0; i < AIS_KEPT; i++) {
		ais_station_t *s = &l->st[i];
		s->name[AIS_NAME] = s->call[7] = s->dest[AIS_NAME] = '\0';
		if (s->mmsi == 0 || s->old)
			continue;
		if (away_s == UINT32_MAX) {
			s->old = 1;
			continue;
		}
		uint32_t before = (at_ms - s->ms) / 1000u;	// it was heard this long before the list was kept
		if (away_s > AIS_GONE_S || before > AIS_GONE_S - away_s)
			s->mmsi = 0;
		else
			s->ms = now_ms - (before + away_s) * 1000u;
	}
}

void ais_list_clear(ais_list_t *l)
{
	memset(l->st, 0, sizeof l->st);
	l->news = false;
	__asm__ volatile ("" : : : "memory");
	l->changes++;
}

// The radio task has the higher priority: what it broke into is read again
uint8_t ais_list_count(const ais_list_t *l)
{
	uint8_t n = 0;
	for (uint8_t i = 0; i < AIS_KEPT; i++)
		n = (uint8_t)(n + (l->st[i].mmsi != 0));
	return n;
}

bool ais_list_at(const ais_list_t *l, uint8_t at, ais_station_t *s)
{
	uint32_t before;
	bool found;
	do {
		before = l->changes;
		found = false;
		__asm__ volatile ("" : : : "memory");
		for (uint8_t i = 0; i < AIS_KEPT && !found; i++) {
			uint8_t ahead = 0;	// how many come before it; of two heard at once the first in memory
			if (l->st[i].mmsi == 0)
				continue;
			for (uint8_t k = 0; k < AIS_KEPT; k++)
				if (k != i && l->st[k].mmsi != 0 &&
				    (newer(&l->st[k], &l->st[i]) || (k < i && !newer(&l->st[i], &l->st[k]))))
					ahead++;
			if (ahead == at) {
				*s = l->st[i];
				found = true;
			}
		}
		__asm__ volatile ("" : : : "memory");
	} while (before != l->changes);
	return found;
}

bool ais_list_find(const ais_list_t *l, uint32_t mmsi, ais_station_t *s)
{
	uint32_t before;
	bool found;
	do {
		before = l->changes;
		found = false;
		__asm__ volatile ("" : : : "memory");
		for (uint8_t i = 0; i < AIS_KEPT && !found && mmsi != 0; i++) {
			if (l->st[i].mmsi == mmsi) {
				*s = l->st[i];
				found = true;
			}
		}
		__asm__ volatile ("" : : : "memory");
	} while (before != l->changes);
	return found;
}
#endif
