// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// What a listening tool heard, kept from one time to the next (docs/spec/ais.md 4): each tool's list whole, as it is in
// memory, in two sectors of the data flash used in turn. The older one is erased in the background, so keeping a list
// takes the time of writing it. A power cut leaves the list before
#ifndef HEARDLOG_H
#define HEARDLOG_H

#include <stdbool.h>
#include <stdint.h>

enum { HEARD_BOATS, HEARD_AIRCRAFT, HEARD_KINDS };	// each has its two sectors: the order stays

// time: seconds since 1970, 0 not known; ms: the radio's clock, which the list's own times are in
bool heardlog_save(uint8_t kind, const void *list, uint16_t bytes, uint32_t time, uint32_t ms);	// false: not now, or can't
uint16_t heardlog_load(uint8_t kind, void *list, uint16_t max, uint32_t *time, uint32_t *ms);	// its bytes, 0: none kept
void heardlog_clear(uint8_t kind);	// at the next poll; none is read or kept until then
void heardlog_init(void);
void heardlog_poll(void);		// the housekeeping task: erases what the next list needs

#endif
