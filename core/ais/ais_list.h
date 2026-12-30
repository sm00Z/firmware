// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The boats heard on the marine data channels (docs/spec/ais.md): the receiver and the stations it heard last, in one
// block of memory the radio lends while the page is open. The radio task writes; any task may read meanwhile
#ifndef AIS_LIST_H
#define AIS_LIST_H

#include "ais/ais_rx.h"

#define AIS_HZ_1	161975000u
#define AIS_HZ_2	162025000u
#define AIS_KEPT	24u		// stations
#define AIS_GONE_S	43200u		// not kept from one time to the next when heard longer ago than this

typedef struct ais_list {
	ais_rx_t rx;
	uint32_t tuned_ms;		// when the radio came to the channel it is on
	uint32_t saved_ms;		// when the list was last kept (heardlog.h)
	bool news;			// something came in since then
	volatile uint32_t changes;	// counts what came in
	ais_station_t st[AIS_KEPT];	// mmsi 0: free
} ais_list_t;

void ais_list_init(ais_list_t *l, uint32_t now_ms);
// The audio of the discriminator, AIS_RATE. True: a message was taken in
bool ais_list_feed(ais_list_t *l, const int16_t *pcm, size_t n, uint32_t now_ms);
// st[] was read back: it was kept at at_ms of a clock that may have started again since. away_s: how long ago that is,
// UINT32_MAX: not known. bytes: what was read, 0 or another size: an empty list
void ais_list_restored(ais_list_t *l, size_t bytes, uint32_t at_ms, uint32_t away_s, uint32_t now_ms);
void ais_list_clear(ais_list_t *l);

uint8_t ais_list_count(const ais_list_t *l);
// The i-th, the one heard last first. False: there are fewer
bool ais_list_at(const ais_list_t *l, uint8_t i, ais_station_t *s);
bool ais_list_find(const ais_list_t *l, uint32_t mmsi, ais_station_t *s);

#endif
