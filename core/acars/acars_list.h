// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The messages of aircraft (docs/spec/acars.md): the receiver and the latest messages, in one block of memory the radio
// lends while the page is open. The radio task writes; any task may read meanwhile
#ifndef ACARS_LIST_H
#define ACARS_LIST_H

#include <stddef.h>
#include "acars/acars_rx.h"

#define ACARS_LOG	1740u		// bytes for the messages: 7 of the longest, 40 of 15 characters
#define ACARS_GONE_S	43200u		// not kept from one time to the next when heard longer ago than this
#define ACARS_TEXT_MAX	220u
#define ACARS_CHANNELS	9u
extern const uint32_t acars_hz[ACARS_CHANNELS];

typedef struct {
	uint32_t ms;		// when it was last heard
	uint16_t id;		// tells it from the others in the list
	uint8_t len;		// of its text
	uint8_t channel;	// of acars_hz[]
	uint8_t times;
	uint8_t old;		// from before the radio was switched off, how long ago isn't known (ms means nothing)
	char aircraft[8];	// its registration; 0 filled, ended by a 0
	char flight[7];		// "" when the message doesn't say
	char label[2];		// the kind of message
} acars_head_t;

typedef struct {
	uint16_t used, id;
	uint8_t channel;	// listened to
	uint8_t log[ACARS_LOG];	// the oldest first, each its head and its text
} acars_kept_t;

typedef struct acars_list {
	acars_rx_t rx;
	uint32_t saved_ms;		// when the list was last kept (heardlog.h)
	bool news;			// something came in since then
	volatile uint32_t changes;	// counts what came in
	acars_kept_t kept;
} acars_list_t;

void acars_list_init(acars_list_t *l, uint32_t now_ms);
bool acars_list_feed(acars_list_t *l, const int16_t *pcm, size_t n, uint32_t now_ms);	// true: the list changed
// kept was read back, as ais_list_restored
void acars_list_restored(acars_list_t *l, size_t bytes, uint32_t at_ms, uint32_t away_s, uint32_t now_ms);
void acars_list_clear(acars_list_t *l);
uint32_t acars_list_next(acars_list_t *l);	// the next channel to listen on, kept with the list

uint8_t acars_list_count(const acars_list_t *l);
// The i-th, the last one first; its text's first max - 1 characters in text. False: there are fewer
bool acars_list_at(const acars_list_t *l, uint8_t i, acars_head_t *h, char *text, size_t max);
bool acars_list_find(const acars_list_t *l, uint16_t id, acars_head_t *h, char *text, size_t max);

#endif
