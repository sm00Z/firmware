// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The call history on the data flash (docs/spec/call-recording.md 7): what each call heard was, one 32-byte entry each, in a
// ring of sectors; the oldest 128 go when a sector is needed. No RTOS call here; the flash work is under storage_lock
#ifndef RFOUNDRY_CALLHIST_H
#define RFOUNDRY_CALLHIST_H

#include <stdbool.h>
#include <stdint.h>
#include "storage/callrec.h"

// The start: looks for the newest entry in the flash map's area. The housekeeping task, as the two after it
void callhist_init(void);
void callhist_put(const callrec_info_t *i);
// Between calls: a sector erased for what comes
void callhist_poll(void);
// Forget all: done by the next poll. Any task
void callhist_clear(void);

// How many there are; the newest one's number (counted up from 1). Any task
uint32_t callhist_count(void);
uint32_t callhist_last(void);
// Entry number n. False: gone, or not whole (a power cut)
bool callhist_get(uint32_t n, callrec_info_t *i);

#endif
