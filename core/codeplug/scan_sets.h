// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The zones scanned together (docs/spec/scan-sets.md): up to 8 sets, each with a name and its zones, and the one in use.
// A zone is kept by its name's hash (radio_mdc_zone_hash), so moving zones around changes nothing. Writes go through the
// settings area and can take some 100 ms: never from the UI task
#ifndef SCAN_SETS_H
#define SCAN_SETS_H

#include <stdint.h>
#include <stdbool.h>

#define SCAN_SETS		8u
#define SCAN_SET_ZONES		32u	// the most zones in a set
#define SCAN_SET_NAME_LEN	12u
#define SCAN_LIST_SET		0xFFu	// in place of a scan list's number: the set in use (radio_view_t.scan_list)

// The set in use, 1..SCAN_SETS; 0: a scan is of the zone in use
uint8_t scan_set_used(void);
bool scan_set_use(uint8_t set);
// Set's zones into h (at most max), and how many it has
uint8_t scan_set_zones(uint8_t set, uint32_t *h, uint8_t max);
// Its name, "" for one without
void scan_set_name(uint8_t set, char out[SCAN_SET_NAME_LEN + 1u]);
// The set has a name or a zone; the zone is in it; it holds its most
bool scan_set_there(uint8_t set);
bool scan_set_has(uint8_t set, uint32_t zone);
bool scan_set_full(uint8_t set);
// Put the zone in the set, or take it out. False: the set is full, or the write failed
bool scan_set_put(uint8_t set, uint32_t zone, bool in);
// A zone has another name now: it stays in its sets
void scan_sets_renamed(uint32_t was, uint32_t now);
#endif
