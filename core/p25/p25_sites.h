// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Site memory (docs/spec/p25-sites.md): the control channels of the P25 sites heard, and of the neighbors they name, kept
// on the data flash across a power-off, so a channel finds its network again wherever the radio is switched on. Newest
// first: the site held last, its neighbors, then every other one, the most recent and strongest before the rest.
//
// The follower's hook notes sites in RAM (p25_sites_note, no flash, no wait); the housekeeping task saves them. No RTOS
// call here
#ifndef RFOUNDRY_P25_SITES_H
#define RFOUNDRY_P25_SITES_H

#include <stdint.h>
#include <stdbool.h>
#include "p25/p25_follow.h"

#define P25_SITES_MAX		255u		// control channels remembered, every network's together
#define P25_SITES_SAVE_MS	600000u		// between two saves at least
#define P25_SITES_FIRST_MS	60000u		// after the first site heard since the start
#define P25_SITES_ANY_WACN	0xFFFFFFu	// as the codeplug's and the follower's
#define P25_SITES_ANY_SYSID	0xFFFFu

typedef struct {
	uint32_t wacn;		// 20 bits
	uint32_t hz;		// the control channel's receive frequency
	uint16_t sysid;		// 12 bits
	uint8_t rfss, site;	// 0xFF: not known
	int8_t dbm;		// heard at this level; 0: never heard, only named by a neighbor
} p25_site_mem_t;

// Whether sites are remembered and used (the setting; on at the start)
void p25_sites_enable(bool on);

// A control channel held now (here), or one the site held names. From the follower's task only
void p25_sites_note(const p25_site_mem_t *s, bool here);

// The network's remembered control channels in the order to try them, each frequency once: how many (at most max). wacn or
// sysid may be "any", not both (then none). Reads the flash. For the task that starts a channel
uint8_t p25_sites_list(uint32_t wacn, uint16_t sysid, uint32_t *hz, uint8_t max);

// A hunt list (ncc of cc, then nmore of more, which has room for max) in the order to try it with n frequencies known, the
// list's of p25_sites_list: the system's own control channels first, the known of them before the others, then the known ones
// it doesn't have. How many more has then. Left as it is when a control channel is given by its number alone
uint8_t p25_sites_order(p25_follow_cc_t *cc, uint8_t ncc, uint32_t *more, uint8_t nmore, uint8_t max,
			const uint32_t *known, uint8_t n);

// The housekeeping task: save when there is something new, busy is false (no call followed) and the last save is long
// enough ago. flush: now, before the power goes
void p25_sites_poll(uint32_t now, bool busy);
void p25_sites_flush(void);

// Forget every site. Asked by any task, done by the next poll
void p25_sites_forget(void);
// How many are remembered on the flash (a count kept in RAM)
uint16_t p25_sites_count(void);

#endif
