// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures in the radio (docs/spec/sstv.md 5): between the receiver (sstv/sstv_rx.h), which the radio task feeds, and the
// pictures on the flash (sstv/sstv_store.h), which the housekeeping task writes. The receiver works in the memory P25 runs in, or
// that the DMR vocoder lends: it isn't used on an FM channel. Whoever needs it takes it at any moment (radio_sstv_give)
#ifndef RFOUNDRY_RADIO_SSTV_H
#define RFOUNDRY_RADIO_SSTV_H

#include <stdbool.h>
#include <stdint.h>

// --- The radio task ---
bool radio_sstv_begin(const char *from, uint32_t hz);	// false: no memory now, or the last picture is still being stored
bool radio_sstv_feed(const int16_t *pcm, uint16_t n);	// false: the memory is gone
void radio_sstv_end(void);				// a picture that has begun is kept as it is (sstv_store.h)

// The memory's owner takes it back, from any task that starts what works in it
void radio_sstv_give(void);

// --- The housekeeping task ---
void radio_sstv_poll(uint32_t now_ms);
void radio_sstv_flush(void);	// before the power goes: the picture being received is kept as it is

#endif
