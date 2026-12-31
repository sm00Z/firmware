// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// A satellite's next time above the horizon (pass.h)
#include "config.h"
#if CONFIG_SATELLITES
#include "satellite/pass.h"

#define STEP_S		60u	// near the horizon: a pass shorter than this is one along the horizon
#define SPEED_M_S	10500u	// no satellite's distance to a place changes faster
#define BACK_S		43200u	// how far back the rise of one that is up already is looked for
#define LIGHT_M_S	299792458

static bool look(satellite_orbit_t *orbit, uint32_t at, const satellite_place_t *p, satellite_observation_t *o)
{
	return satellite_orbit_observe(orbit, at, p->latitude_e7, p->longitude_e7, p->altitude_m, o);
}

void satellite_search_begin(satellite_search_t *s, uint32_t from, uint32_t until)
{
	*s = (satellite_search_t){ .at = from, .until = until };
}

// The second between a and b where it comes up (rising), goes down, or is nearest and so highest
enum { RISE, SET, TOP };
static uint32_t between(satellite_orbit_t *orbit, const satellite_place_t *p, uint32_t a, uint32_t b, uint8_t what)
{
	satellite_observation_t o;
	while (b - a > 1u) {
		uint32_t m = a + (b - a) / 2u;
		if (!look(orbit, m, p, &o))
			break;
		bool after = what == TOP ? o.range_rate_cm_s >= 0 : (o.elevation_tenths_deg >= 0) == (what == RISE);
		if (after)
			b = m;
		else
			a = m;
	}
	return b;
}

uint8_t satellite_search(satellite_search_t *s, satellite_orbit_t *orbit, const satellite_place_t *place, uint8_t looks,
			 satellite_pass_t *pass)
{
	satellite_observation_t o;
	uint32_t horizon = satellite_orbit_horizon_m(orbit);
	for (; looks != 0; looks--) {
		if (s->at >= s->until || !look(orbit, s->at, place, &o))
			return SATELLITE_NONE;
		if (o.elevation_tenths_deg < 0) {
			uint32_t far = o.range_m > horizon ? (o.range_m - horizon) / SPEED_M_S : 0u;
			s->below = s->at;
			s->at += far > STEP_S ? far : STEP_S;
			continue;
		}
		uint32_t up = s->at, low = s->below;
		if (low == 0) {		// up as the search began
			for (low = up; up - low < BACK_S; ) {
				low -= STEP_S;
				if (!look(orbit, low, place, &o) || o.elevation_tenths_deg < 0)
					break;
			}
		}
		pass->rise = between(orbit, place, low, up, RISE);
		do {
			low = up;
			up += STEP_S;
		} while (up < s->until && look(orbit, up, place, &o) && o.elevation_tenths_deg >= 0);
		pass->cut = up >= s->until;
		pass->set = pass->cut ? s->until : between(orbit, place, low, up, SET);
		pass->top = between(orbit, place, pass->rise, pass->set, TOP);
		pass->height = look(orbit, pass->top, place, &o) && o.elevation_tenths_deg > 0 ?
			       (uint8_t)((o.elevation_tenths_deg + 5) / 10) : 0u;
		s->at = pass->set + STEP_S;
		s->below = pass->set + 1u;
		return SATELLITE_FOUND;
	}
	return SATELLITE_LOOKING;
}

uint32_t satellite_shifted(uint32_t hz, int32_t range_rate_cm_s)
{
	int64_t cm = (int64_t)(hz / 100u) * range_rate_cm_s;	// Hz x cm/s, a hundredth of it
	int64_t light = LIGHT_M_S;
	return (uint32_t)((int64_t)hz - (cm + (cm < 0 ? -light / 2 : light / 2)) / light);
}
#endif
