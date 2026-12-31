// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A satellite's next time above the horizon (docs/spec/satellites.md 3), a few positions at a time so no task waits
#ifndef SATELLITE_PASS_H
#define SATELLITE_PASS_H

#include "satellite/orbit.h"

typedef struct {
	int32_t latitude_e7, longitude_e7, altitude_m;
} satellite_place_t;

typedef struct {
	uint32_t rise, top, set;	// seconds since 1970 UTC
	uint8_t height;			// at its highest, degrees
	uint8_t satellite;		// its number in the list
	bool cut;			// it stays up longer than was looked for
} satellite_pass_t;

typedef struct {
	uint32_t at, until;
	uint32_t below;		// the last time looked at with it under the horizon, 0 none
} satellite_search_t;

enum { SATELLITE_LOOKING, SATELLITE_FOUND, SATELLITE_NONE };

void satellite_search_begin(satellite_search_t *s, uint32_t from, uint32_t until);
// Up to looks positions more. FOUND: *pass, and the search goes on behind it. NONE: no more until the end, or no orbit data
uint8_t satellite_search(satellite_search_t *s, satellite_orbit_t *orbit, const satellite_place_t *place, uint8_t looks,
			 satellite_pass_t *pass);
// The frequency to receive one sent on hz by a satellite whose distance changes by range_rate_cm_s
uint32_t satellite_shifted(uint32_t hz, int32_t range_rate_cm_s);

#endif
