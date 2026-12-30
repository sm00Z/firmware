// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Call recordings on the data flash (docs/spec/call-recording.md): the coded voice of the calls heard, as it came in, in a log
// that goes round the area. The oldest calls make room for new ones; a locked call stays until it is unlocked, a priority
// call one round longer than the others.
//
// Three sides: the voice path's task puts frames in a RAM queue (no flash, no wait), the housekeeping task writes them, and
// any one task at a time lists, reads and marks calls. The flash work is under storage_lock. No RTOS call here
#ifndef RFOUNDRY_CALLREC_H
#define RFOUNDRY_CALLREC_H

#include <stdbool.h>
#include <stdint.h>

#define CALLREC_SECTORS_MAX	2304u		// 9 MB, from the first range's start to the last one's end
#define CALLREC_FRAME_MAX	11u

enum { CALLREC_IMBE = 1, CALLREC_AMBE = 2 };	// 20 ms frames: P25 full rate, 11 bytes; half rate (DMR), 49 bits in 7 bytes
#define CALLREC_ANALOG		0x80u	// with the codec at callrec_start: an FM or AM channel's voice, coded here (CONFIG_FM_RECORD)

#define CALLREC_F_UNIT		0x01u		// a call to a unit, not a talk group
#define CALLREC_F_EMERGENCY	0x02u
#define CALLREC_F_GAP		0x04u		// frames are missing: the flash was too slow
#define CALLREC_F_LOCKED	0x08u		// in what callrec_prev gives
#define CALLREC_F_ANALOG	0x10u		// FM or AM: dst is 0, src the frequency in Hz
#define CALLREC_F_AM		0x20u		// ... AM

typedef struct {
	uint32_t time;		// its start, seconds since 1970 UTC; 0: the radio had no clock
	uint32_t dst, src;	// 0: not known
	uint16_t channel;	// the channel's number, 0 none
	uint16_t frames;	// 20 ms each
	uint8_t codec;		// CALLREC_IMBE, CALLREC_AMBE
	uint8_t flags;		// CALLREC_F_*
	uint8_t prio;		// 1-3 as the priorities are named, 0 none
	uint8_t rfss, site;	// 0xFF: not known
	uint8_t system;		// the trunked system's number, 0xFF none
	int8_t tz;		// local time then, quarter hours from UTC; CALLREC_TZ_NONE not known
} callrec_info_t;
#define CALLREC_TZ_NONE	(-1)	// as erased flash reads: no zone is 15 minutes behind UTC

// Where a call is: what callrec_prev found. Stays good until the call is overwritten, which the reads notice
typedef struct {
	uint32_t call;		// its number, counted up
	uint32_t lap;		// of the page that ends it
	uint16_t sector;	// ... and where: the flash address / 4096
	uint8_t page;
	uint32_t first_lap;	// its first page
	uint16_t first_sector;
	uint8_t first_page;
	uint16_t pages;
} callrec_ref_t;

// --- Start ---
// The queue's memory; any size of 256 bytes and more. Before anything else
void callrec_begin(uint8_t *queue, uint16_t size);
// The areas to use, [lo, hi) flash addresses in whole sectors, the lower first; an empty one is none. What the ranges hold that
// isn't a recording is overwritten. Called again when they change (the same ones: nothing happens): what is
// recorded in both stays. The housekeeping task
void callrec_share(uint8_t percent);	// of the area that analog calls have for themselves, from the next callrec_area on
void callrec_area(uint32_t lo1, uint32_t hi1, uint32_t lo2, uint32_t hi2);

// --- Recording: one task at a time ---
void callrec_start(uint8_t codec);
// A frame, or NULL for one that was lost. False: no call is being recorded
bool callrec_frame(const uint8_t *frame);
// The call is over, with what is known of it (codec, frames and the gap flag are filled in). NULL: it isn't kept
void callrec_end(const callrec_info_t *info);

// The housekeeping task, every 100 ms or so: writes what is queued. hold: nothing touches the flash (a computer writes it)
void callrec_poll(bool hold);
// Before the power goes: what is queued is written now
void callrec_flush(void);

// --- Calls recorded: one task at a time ---
// The newest call (r->call 0 at first), then the one before it, ...: false when there is no older one
bool callrec_prev(callrec_ref_t *r, callrec_info_t *info);
// Up to n frames from frame at on, CALLREC_FRAME_MAX bytes apart; an all-0xFF frame is a lost one. How many; 0: the end, or
// overwritten since
uint8_t callrec_read(const callrec_ref_t *r, uint8_t codec, uint16_t at, uint8_t *out, uint8_t n);
// False: overwritten since, or locked calls would take more than half the space
bool callrec_lock(const callrec_ref_t *r, bool on);
bool callrec_delete(const callrec_ref_t *r);

typedef struct {
	bool ready;		// the area was looked through: calls can be listed, locked and erased
	uint16_t sectors;	// in use for recordings, 4 KB each
	uint16_t locked;	// ... of which hold locked calls
	uint16_t analog;	// ... for analog calls alone
	uint16_t bad;		// ... that failed since the start, and are skipped
	uint32_t lost;		// frames dropped since the start: queue full
	uint32_t erases;	// since the start
	uint32_t lap;		// rounds of the area so far: about the erases of each sector
} callrec_stats_t;
void callrec_stats(callrec_stats_t *out);

#endif
