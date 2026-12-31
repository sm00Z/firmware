// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 The sm00Z Authors (changes: the elements as numbers)
// Where a satellite is, from its mean elements (docs/spec/satellites.md)
#ifndef SATELLITE_ORBIT_H
#define SATELLITE_ORBIT_H

#include <stdbool.h>
#include <stdint.h>

// A two-line element set as numbers. Angles in millionths of a degree
typedef struct {
	uint32_t catalog_id;
	uint32_t epoch_s;		// seconds since 1970 UTC
	uint32_t inclination, raan, argument_perigee, mean_anomaly;
	uint32_t eccentricity_e7;
	uint32_t mean_motion_e8;	// revolutions a day
	int32_t mean_motion_dot_e8;	// half its change a day, as the first line has it
	uint16_t epoch_fraction_q16;
} satellite_elements_t;

typedef struct {
	uint32_t semi_major_axis_m;
	uint32_t mean_motion_rev_day_e8;
	int32_t mean_motion_dot_half_rev_day2_e8;
	uint32_t eccentricity_q30;
	uint32_t inclination_phase;
	uint32_t raan_phase;
	uint32_t argument_perigee_phase;
	uint32_t mean_anomaly_phase;
	int32_t raan_rate_phase_s_q16;
	int32_t argument_perigee_rate_phase_s_q16;
	int64_t epoch_s;
	uint16_t epoch_fraction_q16;
	uint32_t catalog_id;
	bool valid;
} satellite_orbit_t;

typedef struct {
	int32_t position_m[3];
	int32_t velocity_cm_s[3];
} satellite_orbit_state_t;

typedef struct {
	uint16_t azimuth_tenths_deg;
	int16_t elevation_tenths_deg;
	uint32_t range_m;
	int32_t range_rate_cm_s;	// above 0: it moves away
} satellite_observation_t;

bool satellite_orbit_init(satellite_orbit_t *orbit, const satellite_elements_t *e);
bool satellite_orbit_is_fresh(const satellite_orbit_t *orbit, int64_t utc_s);	// a day before its epoch to 30 days after
bool satellite_orbit_at(satellite_orbit_t *orbit, int64_t utc_s, satellite_orbit_state_t *state);
bool satellite_orbit_observe(satellite_orbit_t *orbit, int64_t utc_s, int32_t latitude_e7, int32_t longitude_e7,
			    int32_t altitude_m, satellite_observation_t *observation);

uint32_t satellite_orbit_horizon_m(const satellite_orbit_t *orbit);

#endif
