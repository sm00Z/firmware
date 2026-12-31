// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The SSTV pictures read by a computer: requests of the fast codeplug protocol (docs/spec/sstv.md 7), under its PIN rules
#ifndef RFOUNDRY_CPS_PICS_H
#define RFOUNDRY_CPS_PICS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
	CPSP_OP_LIST = 40,	// -> version u8, how many can be kept u8, count u8, {CPSP_PIC bytes} each, the newest first
	CPSP_OP_READ,		// number u32, a row (even) u16 -> the row and the next: 320 of Y, 320 of Y, 160 of Cb and 160 of Cr for both
	CPSP_OP_DELETE,		// number u32
	CPSP_OP_END,
};
#define CPSP_VERSION	1u
#define CPSP_PIC	48u

static inline bool cps_pics_reads(uint8_t op) { return op == CPSP_OP_LIST || op == CPSP_OP_READ; }
size_t cps_pics_cmd(const uint8_t *req, uint16_t len, uint8_t *out, size_t cap);
#endif
