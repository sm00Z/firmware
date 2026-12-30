// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Copyright (c) 2026 lyra XE1POC (the receiver this one grew from: DM32-nxdn-p25, experimental/data-rx/data_rx.h, MIT)
// Pager messages: POCSAG (ITU-R M.584) from the FM receive audio, at 512, 1200 and 2400 bit/s, either polarity
// (docs/spec/pagers.md). Receive only.
//
// A transmission is alternating bits, then batches of a sync word and 16 words of 32 bits: 21 of data, 10 of BCH and a
// parity bit, which repair two wrong bits. A pager's address is 18 bits of its word and the word's place in the batch.
//
// Integer only, no allocation, no static state, no RTOS calls: everything is in pocsag_t, the latest pages too.
#ifndef PAGER_POCSAG_H
#define PAGER_POCSAG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define POCSAG_RATE	8000u	// samples a second
#define POCSAG_TEXT_MAX	160u	// characters kept of a page
#define POCSAG_WORDS	56u	// of 20 bits: 160 characters of 7
#define POCSAG_LOG	1848u	// bytes for the latest pages
#define POCSAG_OWN	32u	// pagers the owner names

typedef struct {
	uint32_t address;	// the pager's, 0 to 2,097,151
	uint32_t at_ms;		// when the page (its last copy) came in
	uint16_t bps;
	uint8_t function;	// 0 to 3, shown as A to D
	uint8_t times;		// copies heard: networks repeat a page
	uint8_t len;		// 0: a tone only, no message
	uint8_t own;		// 1 to POCSAG_OWN: which of the owner's pagers, 0 none
	char text[POCSAG_TEXT_MAX + 1u];
} pocsag_page_t;

typedef struct {
	uint32_t word;
	int32_t sum, half, before;	// the bit's samples, those of its first half, those of the last bit's second half
	int32_t size;		// what a bit makes after a change
	int16_t phase;		// 0 to 7999: where in its bit
} pocsag_lane_t;

typedef struct pocsag {
	pocsag_lane_t lane[3];	// one for each bit rate, until a sync word locks one
	int32_t dc;		// the middle of the signal, times 4096
	uint32_t address, now_ms;
	uint32_t data[POCSAG_WORDS];	// the page's words of 20 bits; bit 31: it was not readable
	uint8_t n;		// words of it
	uint8_t lock;		// 1 to 3: the lane receiving
	uint8_t slot, bits;	// the word in the batch (16: the next sync word), its bits
	uint8_t function, fixes, lost;
	bool inverted, paging;
	volatile uint8_t writing;	// the pages change now: a reader of lower priority never sees it set
	volatile uint32_t changes;
	uint32_t own[POCSAG_OWN];	// the owner's pagers (pocsag_own)
	uint8_t own_n;
	bool called;		// a page for one of them came in (pocsag_called)
	bool only;		// no others are kept
	uint16_t used;		// of log
	uint8_t log[POCSAG_LOG];	// the latest pages, oldest first, each a head and its text
} pocsag_t;

void pocsag_init(pocsag_t *p);
// n samples more; true when the list of pages changed. now_ms marks the pages that end in them
bool pocsag_feed(pocsag_t *p, const int16_t *pcm, size_t n, uint32_t now_ms);
// The owner's pagers, after pocsag_init: at most POCSAG_OWN are taken
void pocsag_own(pocsag_t *p, const uint32_t *address, uint8_t n);
// Whether a page for one of them came in since the last call. A copy within POCSAG_AGAIN_MS of the one before it, as
// networks send them, doesn't count
#define POCSAG_AGAIN_MS	60000u
bool pocsag_called(pocsag_t *p);
// Only theirs from now on: the others' pages in the list go. False: all again
void pocsag_only(pocsag_t *p, bool only);
// Another task may read while the radio task feeds: false when the pages changed meanwhile (ask again later) or there
// is none. i 0: the latest
uint16_t pocsag_count(const pocsag_t *p);
bool pocsag_page(const pocsag_t *p, uint16_t i, pocsag_page_t *out);
// The newest page for one of the owner's pagers (own; 0: any of them): which one, 0 none, and its text in out (NULL: not asked),
// as much as fits
uint8_t pocsag_last(const pocsag_t *p, uint8_t own, char *out, size_t size);

// For the tests: repairs up to two bits; the bits repaired, or -1
int pocsag_repair(uint32_t *word);

#endif
