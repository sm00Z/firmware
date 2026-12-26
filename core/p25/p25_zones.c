// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Zone following: which zone (p25_zones.h, docs/spec/p25-zone-follow.md 2). The systems' site entries say which sites a
// system has: of the systems with the site, the one with the fewest sites is the area's own (a statewide one has them
// all). Then a channel of that system, of the kind the radio is on, and the first zone that has it
#include "config.h"
#if CONFIG_P25_ZONE_FOLLOW
#include <string.h>
#include "p25/p25_zones.h"
#include "p25/p25_codeplug.h"
#include "p25/p25_sys_edit.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/codeplug_records.h"
#include "codeplug/codeplug_tag.h"

#define SYS_STEP	2u	// systems looked through in one step
#define CHAN_STEP	48u	// channels
#define ZONE_STEP	16u	// zones
#define WIDER		4u	// the channel's own system stays right for a site it has, up to this many times the sites of
				// the smallest one: neighbors share a border site, a statewide system is far larger
#define FOUND		6u

static struct {
	p25_zones_want_t w;
	enum { IDLE, SYSTEMS, CHANNELS, ZONES } phase;
	uint8_t sys[128];
	uint8_t nsys, at;
	uint8_t best;
	uint16_t best_n, own_n;	// sites of the best system so far, and of the channel's own (0: hasn't the site)
	uint32_t wacn;
	uint16_t sysid;
	uint16_t next;		// a channel number, or a zone
	uint16_t chan[FOUND];	// the best system's channels of the same kind; without any, of the other kind
	uint8_t nchan;
	bool same;		// chan are of the same kind
} s;

static bool network(uint8_t sys, uint32_t *wacn, uint16_t *sysid)
{
	uint8_t b[CODEPLUG_SYS_HDR + P25_CP_TSYS_LEN];	// (the header is read into it too)
	codeplug_system_t sy;
	p25_tsys_t t;
	int len = codeplug_system(sys, &sy, b, P25_CP_TSYS_LEN);
	if (len < 0 || sy.type != CODEPLUG_SYSTYPE_P25_TRUNK)
		return false;
	p25_tsys_decode(b, len < (int)P25_CP_TSYS_LEN ? len : (int)P25_CP_TSYS_LEN, &t);
	*wacn = t.wacn;
	*sysid = t.sysid;
	return true;
}

void p25_zones_begin(const p25_zones_want_t *w)
{
	s.w = *w;
	s.phase = IDLE;
	s.at = s.nchan = 0;
	s.best_n = s.own_n = 0;
	s.same = false;
	if (!network(w->system, &s.wacn, &s.sysid))
		return;
	s.nsys = p25_sys_numbers(s.sys, sizeof s.sys);
	s.phase = SYSTEMS;
}

// How many sites sys has, 0 when the wanted one isn't among them
static uint16_t sites_of(uint8_t sys)
{
	uint8_t b[CODEPLUG_SYS_ENTRY_HDR + 2];
	codeplug_kv_system_t w;
	uint16_t k, n = 0;
	bool has = false;
	int len;
	codeplug_kv_system_begin(&w, sys);
	while ((len = codeplug_kv_system_next(&w, &k, b, sizeof b)) >= 0) {
		p25_site_t site;
		if (len < (int)sizeof b || b[0] != sys || b[1] != CODEPLUG_ENTRY_SITE)
			continue;
		p25_site_decode(&b[CODEPLUG_SYS_ENTRY_HDR], 2, &site);
		n++;
		has |= site.rfss == s.w.rfss && site.site == s.w.site;
	}
	return has ? n : 0;
}

static void system_step(void)
{
	uint8_t sys = s.sys[s.at++];
	uint32_t wacn;
	uint16_t sysid;
	if (!network(sys, &wacn, &sysid) ||
	    (wacn != s.wacn && wacn != P25_CP_WACN_ANY && s.wacn != P25_CP_WACN_ANY) ||
	    (sysid != s.sysid && sysid != P25_CP_SYSID_ANY && s.sysid != P25_CP_SYSID_ANY))
		return;
	uint16_t n = sites_of(sys);
	if (n == 0)
		return;
	if (sys == s.w.system)
		s.own_n = n;
	if (s.best_n == 0 || n < s.best_n) {
		s.best = sys;
		s.best_n = n;
	}
}

static void channel_step(uint16_t number)
{
	channel_t ch;
	uint8_t p[1 + CODEPLUG_TAG_HEAD_MAX];
	codeplug_tag_t t;
	if (!codeplug_channel_used(number) || !codeplug_tag_read(number, &t) || t.kind != CODEPLUG_KIND_P25_TRUNK ||
	    t.system != s.best || !codeplug_channel(number, &ch) || ch.kind != CODEPLUG_KIND_P25_TRUNK)
		return;
	bool all = codeplug_tag_params(number, &ch, p, 1) >= 1 && (p[0] & P25_TCH_FOLLOW_ALL) != 0;
	if (all == s.w.all && !s.same) {
		s.same = true;
		s.nchan = 0;
	}
	if ((all == s.w.all) == s.same && s.nchan < FOUND)
		s.chan[s.nchan++] = number;
}

int p25_zones_step(uint16_t *zone, uint16_t *pos)
{
	static zone_t zn;	// the task's stack is budgeted
	switch (s.phase) {
	case SYSTEMS:
		for (uint8_t i = 0; i < SYS_STEP && s.at < s.nsys; i++)
			system_step();
		if (s.at < s.nsys)
			return 0;
		if (s.best_n == 0 || (s.own_n != 0 && s.own_n <= s.best_n * WIDER)) {
			s.phase = IDLE;
			return -1;
		}
		s.phase = CHANNELS;
		s.next = 1;
		return 0;
	case CHANNELS:
		for (uint8_t i = 0; i < CHAN_STEP && s.next <= codeplug_channels_max(); i++)
			channel_step(s.next++);
		if (s.next <= codeplug_channels_max())
			return 0;
		s.phase = s.nchan ? ZONES : IDLE;
		s.next = 0;
		return s.nchan ? 0 : -1;
	case ZONES:
		for (uint8_t i = 0; i < ZONE_STEP && s.next < codeplug_zone_count(); i++, s.next++) {
			if (!codeplug_zone(s.next, &zn))
				continue;
			for (uint16_t k = 0; k < zn.count; k++)
				for (uint8_t c = 0; c < s.nchan; c++)
					if (zn.channels[k] == s.chan[c]) {
						*zone = s.next;
						*pos = k;
						s.phase = IDLE;
						return 1;
					}
		}
		if (s.next < codeplug_zone_count())
			return 0;
		s.phase = IDLE;
		return -1;
	default:
		return -1;
	}
}
#endif
