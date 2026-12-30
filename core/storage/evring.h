// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A log of small entries on the data flash, in a ring of sectors: the call history (callhist.h) and the alerts (alertlog.h).
// An entry is its number (counted up from 1), its content and a CRC-32; the oldest sector's go when one is needed. Entry
// number n is always in slot (n - 1) of the ring, so any entry is read directly; one a power cut left half written keeps its
// number and is skipped. No RTOS call here; the flash work is under storage_lock
#ifndef RFOUNDRY_EVRING_H
#define RFOUNDRY_EVRING_H

#include <stdbool.h>
#include <stdint.h>

#define EVRING_ENTRY_MAX	64u
#define EVRING_EXTRA		8u	// an entry's bytes that are not content: the number and the CRC

typedef struct {
	uint32_t base, slots;	// 0 slots: no area
	uint32_t next;		// the next entry's number, from 1
	uint32_t first;		// the oldest one there may be
	uint32_t ahead;		// the sector start known to be blank for what comes, 0 none: not read again at every poll
	uint32_t seed;		// the CRC starts from it: another log's entries, once in this area, are not taken for its own
	uint8_t entry;		// bytes of one: 32 or 64
	volatile bool clear;
} evring_t;

// The start: looks for the newest entry in size bytes at addr (less than 3 sectors: no log). The task that calls the next two
void evring_init(evring_t *r, uint32_t addr, uint32_t size, uint8_t entry, uint32_t seed);
// content: entry - EVRING_EXTRA bytes
void evring_put(evring_t *r, const uint8_t *content);
// When there is time: a sector erased for what comes, or all of them (evring_clear)
void evring_poll(evring_t *r);
// Whether that has to erase something (0.1 s or more): it can wait while a call plays
bool evring_busy(const evring_t *r);
// Forget all: done by the next poll. Any task
void evring_clear(evring_t *r);

// How many there are; the newest one's number. Any task
uint32_t evring_count(const evring_t *r);
uint32_t evring_last(const evring_t *r);
// Entry number n's content. False: gone, or not whole
bool evring_get(evring_t *r, uint32_t n, uint8_t *content);

#endif
