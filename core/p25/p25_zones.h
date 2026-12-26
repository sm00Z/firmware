// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Zone following (docs/spec/p25-zone-follow.md): the radio goes to the zone of the area it is in, known by the P25 site it
// receives. Two parts: which zone a site belongs to, looked up in the codeplug in short steps (p25_zones.c), and when to
// go there (p25_zfollow.c, no flash and no RTOS). Both are one task's
#ifndef RFOUNDRY_P25_ZONES_H
#define RFOUNDRY_P25_ZONES_H

#include <stdint.h>
#include <stdbool.h>

// --- Which zone ---
typedef struct {
	uint8_t system;		// the channel's system now
	bool all;		// the channel follows every talk group
	uint8_t rfss, site;	// the site received
} p25_zones_want_t;
void p25_zones_begin(const p25_zones_want_t *w);
// The next part of the lookup (some ten milliseconds). 0: call again. 1: the site belongs to *zone, its channel of the same
// kind at *pos. -1: stay: no zone has the site, or the channel's own system is right for it
int p25_zones_step(uint16_t *zone, uint16_t *pos);

// --- When ---
enum { P25_ZF_OFF, P25_ZF_POWER_ON, P25_ZF_DRIVING, P25_ZF_MODES };	// the setting; POWER_ON the default
#define P25_ZF_FIRST_MS		5000u	// on the first site after power on, before its zone is looked up
#define P25_ZF_SITE_MS		30000u	// on another site later, before the radio follows it
#define P25_ZF_GAP_MS		60000u	// between two changes at least
typedef struct {
	bool ready;		// on a zone's channel, no scan or other mode: the fields below hold
	bool trunk;		// ... a trunked one, on its control channel (no call)
	bool call;		// ... on a call
	bool all;
	uint8_t system;
	uint8_t rfss, site;	// 0xFF: not heard
	uint16_t zone;
	uint8_t serial;		// moves when the codeplug may read differently
} p25_zf_in_t;
void p25_zf_mode(uint8_t mode);
// Often. True: go to *zone, *pos now
bool p25_zf_poll(const p25_zf_in_t *in, uint32_t now, uint16_t *zone, uint16_t *pos);
// A zone was picked by hand: following waits until the power goes off or resume
bool p25_zf_paused(void);
void p25_zf_resume(void);
// The zone is the user's own choice (picked by hand, or nothing is followed): its system's own sites only
bool p25_zf_own(void);
// The state after a power-on (tests)
void p25_zf_reset(void);

#endif
