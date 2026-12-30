// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The calls recorded and the call log, read by a computer: requests of the fast codeplug protocol (docs/spec/call-recording.md
// 9), under its PIN rules. Coded voice goes as it was recorded; a DMR call can also be decoded by the radio's own codec, at
// the speed it was spoken
#ifndef RFOUNDRY_CPS_CALLS_H
#define RFOUNDRY_CPS_CALLS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
	CPSC_OP_INFO = 32,	// -> version u8, flags u8, how many and where (cps_calls.c)
	CPSC_OP_LIST,		// ref (zero: from the newest), count u8 -> count u8, {ref, call} each
	CPSC_OP_READ,		// ref, codec u8, at u16 -> at u16, count u8, frames (P25 11 bytes, DMR 7; all 0xFF: lost)
	CPSC_OP_LOG,		// entry u32 (0: the newest), count u8 -> count u8, {entry u32, call} each, going back
	CPSC_OP_PCM,		// CPSC_PCM_*, for a start ref and call -> state u8, why u8, blocks u8, {block} each
	CPSC_OP_SET,		// CPSC_SET_*, ref
	CPSC_OP_TRACE,		// the debugging log (storage/tracelog.h), as CPSC_OP_LOG: {entry u32, content 24 bytes} each
	CPSC_OP_END,
};
enum { CPSC_PCM_START, CPSC_PCM_NEXT, CPSC_PCM_STOP };
enum { CPSC_PCM_IDLE, CPSC_PCM_RUNS, CPSC_PCM_DONE };	// done: whole, or why says what stopped it (RADIO_REC_WHY_*)
enum { CPSC_SET_UNLOCK, CPSC_SET_LOCK, CPSC_SET_DELETE, CPSC_SET_CLEAR_LOG, CPSC_SET_CLEAR_TRACE };

#define CPSC_VERSION	1u
#define CPSC_REF	20u	// bytes
#define CPSC_CALL	24u
#define CPSC_BLOCK	84u	// 160 samples at 8 kHz, IMA ADPCM: the first sample's prediction s16, step index u8, 0, 80 bytes

// Whether a request only reads (the programming PIN's read grant is enough)
static inline bool cps_calls_reads(uint8_t op) { return op >= CPSC_OP_INFO && op < CPSC_OP_END && op != CPSC_OP_SET; }
size_t cps_calls_cmd(const uint8_t *req, uint16_t len, uint8_t *out, size_t cap, uint32_t now_ms);
// Every pass of the host link task: a computer that went away stops its playback
void cps_calls_tick(uint32_t now_ms);

#endif
