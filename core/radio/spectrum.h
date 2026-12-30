// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Copyright (c) 2026 lyra XE1POC
// Tools > Spectrum (docs/spec/spectrum.md): the levels of a raster of frequencies, measured one after the other by the
// radio task under Monitor Scan's receive-only ownership (radio_sm.c). The idea and the raster of 6.25 to 25 kHz are
// lyra XE1POC's (its RF waterfall in Frequency Scan); the sweep, the store and the screen (ui_spectrum.c) are sm00Z's
#ifndef RADIO_SPECTRUM_H
#define RADIO_SPECTRUM_H

#include <stdint.h>
#include <stdbool.h>

#define SPECTRUM_BINS	61u	// an odd number: one is the center

typedef struct {
	uint32_t first_hz, step_hz;	// step_hz 0: no sweep yet
	uint8_t bins;
	uint8_t at;			// measured next
	uint16_t sweeps;		// whole ones since the start, never 0 again once past it
	uint8_t live[SPECTRUM_BINS];	// -dBm as last measured, 0 none
	uint8_t row[SPECTRUM_BINS];	// ... and of the last whole sweep
} spectrum_t;

// The radio task writes it, the UI task reads it: bytes, and `sweeps` last, so a reader that sees the same number before
// and after its copy of `row` has a whole one
const spectrum_t *radio_spectrum(void);
// Sweep bins frequencies step_hz apart around center_hz (radio.h's Monitor Scan takes over from it and ends it:
// RADIO_MONITOR_STOP, radio_req_monitor_scan_list). False: the request can't be sent now
bool radio_req_spectrum(uint32_t center_hz, uint32_t step_hz, uint8_t bins);

#endif
