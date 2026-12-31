// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The satellites of the codeplug, their passes over the radio's place in the next 24 hours, and the one that is followed
// (docs/spec/satellites.md). All of it runs in the UI task, the lowest: it never holds up the radio. Only satellites_hz is
// for other tasks
#ifndef SATELLITES_H
#define SATELLITES_H

#include "satellite/pass.h"

#define SATELLITES_MAX		10u
#define SATELLITES_RECORD	72u
#define SATELLITES_NAME		12u
#define SATELLITES_HZ		4u	// frequencies of one
#define SATELLITES_PASSES	48u
#define SATELLITES_TRACK	25u	// points of a pass's path over the sky
#define SATELLITES_AGING_S	(14u * 86400u)	// orbit data older than this is said to be old

enum { SATELLITE_VOICE, SATELLITE_PICTURES, SATELLITE_DATA };	// what is sent on a frequency

typedef struct {
	char name[SATELLITES_NAME + 1u];
	uint8_t use[SATELLITES_HZ];
	uint32_t hz[SATELLITES_HZ];	// 0: none, and none after it
	satellite_elements_t orbit;
} satellite_t;

uint8_t satellites_count(void);
bool satellites_get(uint8_t n, satellite_t *out);	// from the flash
const char *satellites_name(uint8_t n);
bool satellites_told(uint8_t n);		// the reminder tells its passes
bool satellites_tell(uint8_t n, bool on);	// changed: written to the codeplug, false when it couldn't be

enum { SATELLITES_READY, SATELLITES_WORKING, SATELLITES_NO_LIST, SATELLITES_NO_TIME, SATELLITES_NO_PLACE, SATELLITES_OLD };

// Every tick of the UI. wanted: a page shows the passes, or a reminder waits for one; utc: seconds since 1970, 0 not known
void satellites_poll(bool wanted, uint32_t utc, const satellite_place_t *place);
uint8_t satellites_state(void);
uint32_t satellites_epoch(void);	// of the oldest orbit data, 0 none
uint8_t satellites_passes(void);	// those to come and the ones up now, by their rise
bool satellites_pass(uint8_t i, satellite_pass_t *p);

// One pass looked at: its path, and where the satellite is, on the frequency hz (0: none). NULL ends it
void satellites_watch(const satellite_pass_t *p, uint32_t hz);
bool satellites_track(uint8_t i, uint16_t *azimuth, uint8_t *elevation);	// degrees
typedef struct {
	satellite_observation_t at;
	uint32_t hz, shifted;
	uint32_t utc;		// 0: not known
} satellite_now_t;
const satellite_now_t *satellites_now(void);
// What to receive now for the one looked at, 0: nothing. Any task
uint32_t satellites_hz(void);
const char *satellites_followed(void);	// its name, "" none. Any task

#endif
