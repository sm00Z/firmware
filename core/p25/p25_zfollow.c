// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Zone following: when (p25_zones.h, docs/spec/p25-zone-follow.md 3)
#include "config.h"
#if CONFIG_P25_ZONE_FOLLOW
#include <string.h>
#include "p25/p25_zones.h"

#define EDIT_MS		3000u	// after a codeplug change, a zone's number may move
#define ARRIVE_MS	2000u	// a zone asked for is there by then

static uint8_t zf_mode = P25_ZF_POWER_ON;
static struct {
	bool have_zone, paused;
	bool done;		// the look after power on (or resume) was made
	bool moved, looking, looked;
	bool going;		// sent to zone, not there yet; it was on from
	bool edited;		// the codeplug changed just now
	uint8_t rfss, site, system, serial, seen;
	bool all, have_site;
	uint16_t zone, from;	// zone: where the radio is, or was sent
	uint32_t t_site, t_moved, t_edit;
} z;

bool p25_zf_paused(void) { return z.paused && zf_mode != P25_ZF_OFF; }
bool p25_zf_own(void) { return z.paused || zf_mode == P25_ZF_OFF; }
void p25_zf_reset(void) { memset(&z, 0, sizeof z); }

void p25_zf_resume(void)
{
	z.paused = z.done = z.have_site = z.moved = false;
}

void p25_zf_mode(uint8_t mode)
{
	mode = mode < P25_ZF_MODES ? mode : P25_ZF_POWER_ON;
	if (mode != zf_mode)
		p25_zf_resume();	// chosen now: it starts with the site received
	zf_mode = mode;
}

bool p25_zf_poll(const p25_zf_in_t *in, uint32_t now, uint16_t *zone, uint16_t *pos)
{
	if (!in->ready) {
		z.have_site = false;	// a scan or the VFO: the site is waited for again after it
		return false;
	}
	if (!z.have_zone || in->serial != z.seen) {
		z.edited = z.have_zone;
		z.t_edit = now;
		z.seen = in->serial;
	}
	if (z.edited && (uint32_t)(now - z.t_edit) >= EDIT_MS)
		z.edited = false;
	if (!z.have_zone) {
		z.have_zone = true;
		z.zone = in->zone;
	} else if (in->zone == z.zone) {
		z.going = false;
	} else if (z.going && in->zone == z.from) {
		if ((uint32_t)(now - z.t_moved) < ARRIVE_MS)
			return false;		// on its way
		z.going = z.looked = z.done = false;	// refused (a call began just then): soon once more
		z.zone = in->zone;
		z.t_site = now;
	} else if (z.edited) {
		z.going = false;		// a zone before it was added or deleted: the same one, its number moved
		z.zone = in->zone;
	} else {
		z.going = false;		// someone chose this zone
		z.zone = in->zone;
		z.paused = true;
	}
	if (zf_mode == P25_ZF_OFF || z.paused || (zf_mode == P25_ZF_POWER_ON && z.done))
		return false;
	if (in->call)
		return false;		// the time on the site goes on
	if (!in->trunk || in->rfss == 0xFF || in->site == 0xFF)
		return false;		// between sites: the next one heard says whether it is another
	if (!z.have_site || in->rfss != z.rfss || in->site != z.site || in->system != z.system || in->all != z.all ||
	    in->serial != z.serial) {
		z.have_site = true;
		z.rfss = in->rfss;
		z.site = in->site;
		z.system = in->system;
		z.all = in->all;
		z.serial = in->serial;
		z.t_site = now;
		z.looking = z.looked = false;
	}
	if (z.looked || (uint32_t)(now - z.t_site) < (z.done ? P25_ZF_SITE_MS : P25_ZF_FIRST_MS))
		return false;
	if (z.done && z.moved && (uint32_t)(now - z.t_moved) < P25_ZF_GAP_MS)
		return false;
	if (!z.looking) {
		z.looking = true;
		p25_zones_begin(&(p25_zones_want_t){ .system = in->system, .all = in->all, .rfss = in->rfss, .site = in->site });
	}
	int r = p25_zones_step(zone, pos);
	if (r == 0)
		return false;
	z.looking = false;
	z.looked = z.done = true;
	if (r < 0 || *zone == in->zone)
		return false;
	z.moved = z.going = true;
	z.from = in->zone;
	z.t_moved = now;
	z.zone = *zone;
	return true;
}
#endif
