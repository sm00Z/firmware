// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The satellites of the codeplug and their passes (satellites.h)
#include "config.h"
#if CONFIG_SATELLITES
#include <string.h>
#include "satellite/satellites.h"
#include "codeplug/codeplug.h"
#include "codeplug/codeplug_kv.h"

#define AHEAD_S		86400u
#define EXTEND_S	1800u		// how often the end of the list moves on
#define BACK_S		600u		// a clock set back by more: anew too
#define MOVED_E7	2000000		// 0.2 degrees, 20 km: the passes are looked for again
#define LOOKS		10u		// positions worked out in a tick

// A pass in 12 bytes
typedef struct {
	uint32_t rise;
	uint16_t top, set;	// seconds after it
	uint8_t height;
	uint8_t satellite;	// | CUT
} packed_t;
#define CUT	0x80u

static struct {
	bool loaded;
	bool first;		// the passes are worked out anew, not only their end moved on
	uint8_t count, state;
	uint8_t passes;
	uint8_t working;	// the satellite whose passes are looked for, count: none
	uint32_t serial;	// the codeplug's
	uint32_t list;		// a hash of the records: other changes of the codeplug leave the passes as they are
	uint16_t quiet;		// bit n: not told
	uint32_t epoch;
	uint32_t from, until;	// what is being looked for; until: how far the list reaches
	uint32_t seen;		// the time at the last look
	uint32_t reach;		// the list was full: it reaches only this far
	satellite_place_t place;
	satellite_search_t search;
	satellite_orbit_t orbit;	// the one working on, or watched
	uint8_t orbit_of;	// its satellite's number + 1, 0 none
	char name[SATELLITES_MAX][SATELLITES_NAME + 1u];
	packed_t pass[SATELLITES_PASSES];
} st;

static struct {
	bool on;
	uint8_t satellite, tracked;
	uint16_t track[SATELLITES_TRACK];	// azimuth << 7 | elevation
	satellite_pass_t pass;
	satellite_now_t now;
} watch;
static volatile uint32_t tuned_hz;

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool satellites_get(uint8_t n, satellite_t *out)
{
	uint8_t b[SATELLITES_RECORD];
	if (n >= SATELLITES_MAX ||
	    codeplug_kv_get_at(CODEPLUG_KEY_SATELLITES, (uint16_t)(n * SATELLITES_RECORD), b, sizeof b) < (int)sizeof b)
		return false;
	memset(out, 0, sizeof *out);
	memcpy(out->name, b, SATELLITES_NAME);
	for (uint8_t i = 0; i < SATELLITES_HZ; i++) {
		out->hz[i] = get32(b + 12 + 4 * i);
		out->use[i] = b[28 + i];
	}
	uint32_t *e[] = { &out->orbit.catalog_id, &out->orbit.epoch_s, &out->orbit.inclination, &out->orbit.raan,
			  &out->orbit.argument_perigee, &out->orbit.mean_anomaly, &out->orbit.eccentricity_e7, &out->orbit.mean_motion_e8 };
	for (uint8_t i = 0; i < sizeof e / sizeof e[0]; i++)
		*e[i] = get32(b + 32 + 4 * i);
	out->orbit.mean_motion_dot_e8 = (int32_t)get32(b + 64);
	out->orbit.epoch_fraction_q16 = (uint16_t)(b[68] | b[69] << 8);
	return true;
}

uint8_t satellites_count(void) { return st.count; }
const char *satellites_name(uint8_t n) { return n < st.count ? st.name[n] : ""; }
uint8_t satellites_state(void) { return st.state; }
uint32_t satellites_epoch(void) { return st.epoch; }
uint8_t satellites_passes(void) { return st.passes; }
const satellite_now_t *satellites_now(void) { return &watch.now; }
uint32_t satellites_hz(void) { return tuned_hz; }
const char *satellites_followed(void) { return watch.on ? satellites_name(watch.satellite) : ""; }

bool satellites_pass(uint8_t i, satellite_pass_t *p)
{
	if (i >= st.passes)
		return false;
	const packed_t *k = &st.pass[i];
	*p = (satellite_pass_t){ .rise = k->rise, .top = k->rise + k->top, .set = k->rise + k->set, .height = k->height,
				 .satellite = k->satellite & (uint8_t)~CUT, .cut = (k->satellite & CUT) != 0 };
	return true;
}

// The quiet list, and where a satellite's number is in it
static uint8_t quiet_read(uint32_t ids[SATELLITES_MAX])
{
	int n = codeplug_kv_get(CODEPLUG_KEY_SATELLITES_QUIET, ids, SATELLITES_MAX * sizeof ids[0]);
	return n <= 0 ? 0 : (uint8_t)((unsigned)n / sizeof ids[0] < SATELLITES_MAX ? (unsigned)n / sizeof ids[0] : SATELLITES_MAX);
}

static __attribute__((noinline)) bool load(void)
{
	satellite_t s;
	uint32_t ids[SATELLITES_MAX], hash = 2166136261u;
	uint8_t n = quiet_read(ids);
	st.count = 0;
	st.epoch = 0;
	st.quiet = 0;
	st.orbit_of = 0;
	while (st.count < SATELLITES_MAX && satellites_get(st.count, &s) && s.name[0] != '\0') {
		for (unsigned i = 0; i < sizeof s; i++)
			hash = (hash ^ ((const uint8_t *)&s)[i]) * 16777619u;
		for (uint8_t i = 0; i < n; i++)
			st.quiet |= (uint16_t)((ids[i] == s.orbit.catalog_id) << st.count);
		memcpy(st.name[st.count++], s.name, sizeof s.name);
		if (s.orbit.catalog_id != 0 && s.orbit.epoch_s != 0 && (st.epoch == 0 || s.orbit.epoch_s < st.epoch))
			st.epoch = s.orbit.epoch_s;
	}
	bool other = hash != st.list;
	st.list = hash;
	return other;
}

bool satellites_told(uint8_t n) { return n < st.count && (st.quiet >> n & 1u) == 0; }

bool satellites_tell(uint8_t n, bool on)
{
	satellite_t s;
	uint32_t ids[SATELLITES_MAX];
	uint8_t have = quiet_read(ids), keep = 0;
	if (!satellites_get(n, &s))
		return false;
	for (uint8_t i = 0; i < have; i++) {
		if (ids[i] != s.orbit.catalog_id)
			ids[keep++] = ids[i];
	}
	if (!on) {
		if (keep == SATELLITES_MAX) {	// ones no longer in the list fill it: the oldest goes
			memmove(&ids[0], &ids[1], (SATELLITES_MAX - 1u) * sizeof ids[0]);
			keep--;
		}
		ids[keep++] = s.orbit.catalog_id;
	}
	if (!(keep == 0 ? codeplug_kv_remove(CODEPLUG_KEY_SATELLITES_QUIET) :
	      codeplug_kv_set(CODEPLUG_KEY_SATELLITES_QUIET, ids, (uint16_t)(keep * sizeof ids[0]))))
		return false;
	st.quiet = (uint16_t)((st.quiet & ~(1u << n)) | (unsigned)!on << n);
	return true;
}

static __attribute__((noinline)) bool orbit_ready(uint8_t n)
{
	satellite_t s;
	if (st.orbit_of != n + 1u)
		st.orbit_of = satellites_get(n, &s) && satellite_orbit_init(&st.orbit, &s.orbit) ? (uint8_t)(n + 1u) : 0;
	return st.orbit_of == n + 1u;
}

static void drop(uint8_t i)
{
	st.passes--;
	memmove(&st.pass[i], &st.pass[i + 1u], (st.passes - i) * sizeof st.pass[0]);
}

static void insert(const satellite_pass_t *p)
{
	for (uint8_t k = 0; k < st.passes; k++) {	// up where a full list ended: it is there already
		if (st.pass[k].satellite == p->satellite && p->rise <= st.pass[k].rise + st.pass[k].set && st.pass[k].rise <= p->set)
			return;
	}
	uint8_t i = st.passes;
	if (i == SATELLITES_PASSES) {
		const packed_t *last = &st.pass[i - 1u];
		uint32_t lost = p->rise > last->rise ? p->rise : last->rise;
		if (lost < st.reach)
			st.reach = lost;
		if (p->rise >= last->rise)
			return;
		i--;
	} else {
		st.passes++;
	}
	while (i > 0 && st.pass[i - 1u].rise > p->rise) {
		st.pass[i] = st.pass[i - 1u];
		i--;
	}
	uint32_t up = p->set - p->rise, top = p->top - p->rise;
	st.pass[i] = (packed_t){ p->rise, (uint16_t)(top > 65535u ? 65535u : top), (uint16_t)(up > 65535u ? 65535u : up), p->height,
				 (uint8_t)(p->satellite | (p->cut ? CUT : 0u)) };
}

static void look_for(uint32_t from, uint32_t until)
{
	st.from = from;
	st.until = st.reach = until;
	st.working = 0;
	satellite_search_begin(&st.search, 0, 0);
}

// The next satellite's search: from the end of what is known, or from the rise of the pass that end cut
static bool next_search(void)
{
	uint32_t from = st.from;
	for (uint8_t i = 0; i < st.passes; i++) {
		if (st.pass[i].satellite == (st.working | CUT)) {
			from = st.pass[i].rise;
			drop(i);
			break;
		}
	}
	satellite_search_begin(&st.search, from, st.until);
	return orbit_ready(st.working);
}

static void work(void)
{
	satellite_pass_t p;
	uint8_t r = SATELLITE_NONE;
	if (st.search.until != 0 || next_search())
		r = orbit_ready(st.working) ? satellite_search(&st.search, &st.orbit, &st.place, LOOKS, &p) : SATELLITE_NONE;
	if (r == SATELLITE_FOUND) {
		p.satellite = st.working;
		insert(&p);
	} else if (r == SATELLITE_NONE) {
		st.working++;
		st.search.until = 0;
		if (st.working == st.count)
			st.until = st.reach;
	}
}

static uint32_t apart(int32_t a, int32_t b) { return a > b ? (uint32_t)a - (uint32_t)b : (uint32_t)b - (uint32_t)a; }

static __attribute__((noinline)) void watch_step(uint32_t utc)
{
	satellite_observation_t o;
	if (!orbit_ready(watch.satellite)) {
		tuned_hz = 0;
		return;
	}
	if (watch.tracked < SATELLITES_TRACK) {
		uint32_t at = watch.pass.rise + (watch.pass.set - watch.pass.rise) * watch.tracked / (SATELLITES_TRACK - 1u);
		if (satellite_orbit_observe(&st.orbit, at, st.place.latitude_e7, st.place.longitude_e7, st.place.altitude_m, &o)) {
			uint16_t el = o.elevation_tenths_deg < 0 ? 0 : (uint16_t)(o.elevation_tenths_deg / 10);
			watch.track[watch.tracked++] = (uint16_t)(o.azimuth_tenths_deg / 10u << 7 | el);
		}
	}
	if (utc != watch.now.utc &&
	    satellite_orbit_observe(&st.orbit, utc, st.place.latitude_e7, st.place.longitude_e7, st.place.altitude_m, &watch.now.at)) {
		watch.now.utc = utc;
		watch.now.shifted = watch.now.hz != 0 ? satellite_shifted(watch.now.hz, watch.now.at.range_rate_cm_s) : 0;
		tuned_hz = watch.now.shifted;
	}
}

void satellites_poll(bool wanted, uint32_t utc, const satellite_place_t *place)
{
	uint32_t serial = codeplug_serial();
	if (!st.loaded || serial != st.serial) {
		st.serial = serial;
		st.loaded = true;
		if (load()) {
			st.passes = 0;
			st.until = 0;
			watch.on = false;	// its number may be another's now
			tuned_hz = 0;
		}
	}
	if (!wanted && !watch.on)
		return;
	if (st.count == 0 || utc == 0 || place == NULL || st.epoch == 0) {
		st.state = st.count == 0 ? SATELLITES_NO_LIST : utc == 0 ? SATELLITES_NO_TIME : place == NULL ? SATELLITES_NO_PLACE :
			   SATELLITES_OLD;
		return;
	}
	bool moved = apart(place->latitude_e7, st.place.latitude_e7) > MOVED_E7 ||
		     apart(place->longitude_e7, st.place.longitude_e7) > MOVED_E7;
	if (moved || st.until == 0 || utc + BACK_S < st.seen || (st.working == st.count && st.until < utc)) {
		st.place = *place;
		st.passes = 0;
		st.first = true;
		look_for(utc, utc + AHEAD_S);
	}
	st.seen = utc;
	if (watch.on)
		watch_step(utc);
	while (st.passes != 0 && st.pass[0].rise + st.pass[0].set < utc)
		drop(0);
	for (uint8_t i = 1; i < st.passes && st.pass[i].rise < utc; i++) {
		if (st.pass[i].rise + st.pass[i].set < utc)
			drop(i--);
	}
	if (st.working == st.count) {
		st.first = false;
		if (utc + AHEAD_S - st.until >= EXTEND_S && st.passes < SATELLITES_PASSES * 3u / 4u)
			look_for(st.until, utc + AHEAD_S);
	} else {
		work();
	}
	st.state = st.working < st.count && st.first ? SATELLITES_WORKING :
		   st.passes == 0 && utc > st.epoch + 30u * 86400u ? SATELLITES_OLD : SATELLITES_READY;
}

void satellites_watch(const satellite_pass_t *p, uint32_t hz)
{
	tuned_hz = 0;
	if (p == NULL) {
		watch.on = false;
		return;
	}
	if (!watch.on || p->satellite != watch.satellite || p->rise != watch.pass.rise) {
		watch.tracked = 0;
		watch.pass = *p;
		watch.satellite = p->satellite;
	}
	watch.now.hz = hz;
	watch.now.utc = 0;
	watch.on = true;
}

bool satellites_track(uint8_t i, uint16_t *azimuth, uint8_t *elevation)
{
	if (!watch.on || i >= watch.tracked)
		return false;
	*azimuth = watch.track[i] >> 7;
	*elevation = watch.track[i] & 0x7Fu;
	return true;
}
#endif
