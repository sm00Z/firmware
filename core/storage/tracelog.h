// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The debugging log (docs/spec/debug-log.md): what a trunked system sends and what the radio does with it, on the data flash.
// Off until the owner turns it on. No sound in it. Entries of 32 bytes in a ring of sectors (evring.h)
#ifndef RFOUNDRY_TRACELOG_H
#define RFOUNDRY_TRACELOG_H

#include <stdbool.h>
#include <stdint.h>

#define TRACE_DATA	18u

// What an entry is. Kept on the flash and read by the CPS: a new one gets the next number of its protocol's range
enum {
	TRACE_ON = 1,		// the log begins: UTC (4), entries lost before (2)
	TRACE_TIME = 2,		// every 10 minutes: the same
	TRACE_P25_BLOCK = 16,	// a control channel's block, 10 octets, and the NAC (2)
	TRACE_P25_PACKET,	// ... a packet's header, 10 octets, and its data, 8
	TRACE_P25_TUNE,		// the receiver goes to: Hz (4), whom (4), what for (1): P25_FOLLOW_TUNE_*, or
#define TRACE_TUNE_LOOK	4u	// ... a look at another site's control channel
	TRACE_P25_REFUSE,	// a call not followed: group (2), why (1)
	TRACE_P25_LEAVE,	// a voice channel left: group (2), why (1)
	TRACE_P25_UNITS,	// on a voice channel: NAC (2), how many in a row (2), kind of unit (1), the first one's time (4)
#define TRACE_P25_SLOT	0x40u	// ... Phase 2: this and P25_FOLLOW_SLOT_*
	TRACE_P25_COUNT,	// a minute's blocks: read (4), damaged (4), both since the start
};

// Any task. Turning it on starts with a TRACE_ON
void tracelog_set(bool on);
bool tracelog_on(void);
// The radio task: an entry for the next poll. level: -dBm. Nothing when off; counted when there's no room
void tracelog_put(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint32_t now);
// ... unless its first key bytes are those of one of the latest different ones: what a site repeats all day is there once
void tracelog_once(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint8_t key, uint32_t now);
// ... and one that is repeated while a call lasts, a few a second: every 8 s, among the latest eight
void tracelog_again(uint8_t kind, uint8_t level, const void *data, uint8_t len, uint32_t now);
// The start and the housekeeping task. in_call: the erasing ahead waits; utc: seconds since 1970, 0 not known
void tracelog_init(void);
void tracelog_poll(bool in_call, uint32_t utc, uint32_t now);
// Any task
void tracelog_clear(void);
uint32_t tracelog_count(void);
uint32_t tracelog_last(void);			// the newest one's number
#define TRACE_CONTENT	24u			// ms (4), what (1), level (1), its data
bool tracelog_get(uint32_t n, uint8_t content[TRACE_CONTENT]);	// false: gone, or cut by a power-off

#endif
