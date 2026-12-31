// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Satellite passes, positions and shifts against SGP4's (data/satellite_refs.txt: made-up element sets, tools in its first lines).
// With a file name: the references in it instead
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "satellite/pass.h"
#include "satellite/satellites.h"
#include "codeplug/codeplug_kv.h"

static unsigned checks, failures;
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("FAIL %s:%d: %s (satellite %u)\n", __FILE__, __LINE__, #c, id); } } while (0)
static unsigned id;	// the satellite's number

// --- The list of the codeplug, over days ---
static uint8_t kv[SATELLITES_MAX * SATELLITES_RECORD];
static int kv_len;
static uint32_t cp_serial = 1;
static unsigned kv_reads;
uint32_t codeplug_serial(void) { return cp_serial; }
int codeplug_kv_get_at(uint16_t key, uint16_t offset, void *buf, uint16_t max)
{
	kv_reads++;
	if (key != CODEPLUG_KEY_SATELLITES || offset >= kv_len)
		return -1;
	int n = kv_len - offset;
	memcpy(buf, kv + offset, (size_t)(n < max ? n : max));
	return n;
}

static uint8_t quiet[64];
static int quiet_len;
int codeplug_kv_get(uint16_t key, void *buf, uint16_t max)
{
	if (key != CODEPLUG_KEY_SATELLITES_QUIET || quiet_len == 0)
		return -1;
	memcpy(buf, quiet, (size_t)(quiet_len < max ? quiet_len : max));
	return quiet_len;
}
bool codeplug_kv_set(uint16_t key, const void *value, uint16_t len)
{
	CHECK(key == CODEPLUG_KEY_SATELLITES_QUIET && len <= 40 && len % 4 == 0);
	memcpy(quiet, value, len);
	quiet_len = len;
	cp_serial++;
	return true;
}
bool codeplug_kv_remove(uint16_t key) { quiet_len = 0; cp_serial++; return key == CODEPLUG_KEY_SATELLITES_QUIET; }

static void put32(uint8_t *p, uint32_t v)
{
	for (int i = 0; i < 4; i++)
		p[i] = (uint8_t)(v >> (8 * i));
}

static void put_record(uint8_t n, const satellite_elements_t *e)
{
	uint8_t *b = kv + n * SATELLITES_RECORD;
	memset(b, 0, SATELLITES_RECORD);
	snprintf((char *)b, SATELLITES_NAME, "SAT %u", n + 1u);
	put32(b + 12, 437800000u);
	put32(b + 16, 145800000u);
	b[29] = SATELLITE_PICTURES;
	const uint32_t v[] = { e->catalog_id, e->epoch_s, e->inclination, e->raan, e->argument_perigee, e->mean_anomaly, e->eccentricity_e7,
			       e->mean_motion_e8, (uint32_t)e->mean_motion_dot_e8, e->epoch_fraction_q16 };
	for (unsigned i = 0; i < 10; i++)
		put32(b + 32 + 4 * i, v[i]);
}

static satellite_elements_t sets[SATELLITES_MAX];

// The list is what a search of its own finds: every pass up to where the list reaches, in order, none twice
static void same_as_searched(uint32_t utc, const satellite_place_t *place, unsigned hours)
{
	satellite_pass_t p, last = { 0 };
	unsigned found = 0, n = 0;
	for (uint8_t i = 0; satellites_pass(i, &p); i++) {
		CHECK(p.rise >= last.rise && p.set >= p.rise && p.top >= p.rise && p.top <= p.set && p.set >= utc);
		CHECK(p.satellite < satellites_count());
		last = p;
		n++;
	}
	uint32_t until = n == SATELLITES_PASSES ? last.rise : utc + hours * 3600u;
	n = 0;
	for (uint8_t i = 0; satellites_pass(i, &p); i++)
		n += p.set + 61u < until && p.height >= 3 && p.set >= utc + 10;
	for (uint8_t k = 0; k < satellites_count(); k++) {
		satellite_orbit_t o;
		satellite_search_t s;
		CHECK(satellite_orbit_init(&o, &sets[k]));
		satellite_search_begin(&s, utc, until);
		uint8_t r;
		while ((r = satellite_search(&s, &o, place, 50, &p)) != SATELLITE_NONE) {
			if (r != SATELLITE_FOUND || p.cut || p.height < 2 || p.set < utc + 5)
				continue;
			unsigned hits = 0;
			satellite_pass_t q;
			for (uint8_t i = 0; satellites_pass(i, &q); i++)
				hits += q.satellite == k && llabs((long long)q.top - (long long)p.top) < 60 &&
					llabs((long long)q.rise - (long long)p.rise) < 3 && q.height == p.height;
			CHECK(hits == 1);
			if (hits != 1 && getenv("SHOW") != NULL) {
				printf("sat %u at %u: %u %u %u h %u, hits %u, n %u until %u\n", k, utc, p.rise, p.top, p.set, p.height, hits, satellites_passes(), until);
				for (uint8_t i = 0; satellites_pass(i, &q); i++)
					if (q.satellite == k)
						printf("   %u %u %u h %u cut %d\n", q.rise, q.top, q.set, q.height, q.cut);
			}
			found++;
		}
	}
	CHECK(found >= n);
}

static void days(uint8_t count, uint32_t utc, satellite_place_t place)
{
	kv_len = count * (int)SATELLITES_RECORD;
	cp_serial++;
	satellites_watch(NULL, 0);
	unsigned ticks = 0;
	do {
		satellites_poll(true, utc, &place);
	} while (satellites_state() == SATELLITES_WORKING && ++ticks < 3000);
	CHECK(satellites_state() == SATELLITES_READY && satellites_count() == count && ticks < 1500);
	same_as_searched(utc, &place, 23);
	unsigned reads = kv_reads;
	for (unsigned minute = 1; minute <= 3 * 1440; minute++) {
		for (unsigned i = 0; i < 20; i++)
			satellites_poll(true, utc + minute * 60u + i, &place);
		if (minute % 97 == 0)
			same_as_searched(utc + minute * 60u + 19u, &place, count > 5 ? 4 : 22);
	}
	CHECK(kv_reads - reads < 3u * 48u * 3u * count + 100u);	// the flash is not read for nothing
	// Moved far away: all anew. Moved a little: nothing
	utc += 3 * 86400u;
	place.latitude_e7 /= 2;
	place.longitude_e7 += 50000000;
	satellites_poll(true, utc, &place);
	CHECK(satellites_state() == SATELLITES_WORKING);
	for (ticks = 0; ticks < 1500; ticks++)
		satellites_poll(true, utc, &place);
	same_as_searched(utc, &place, 23);
	place.latitude_e7 += 100000;
	satellites_poll(true, utc, &place);
	CHECK(satellites_state() == SATELLITES_READY);
}

static void list_test(void)
{
	satellite_place_t place = { 390000000, -950000000, 300 };
	uint32_t utc = sets[0].epoch_s + 2 * 86400u + 12345u;
	satellite_pass_t p;
	satellite_t t;
	kv_len = 0;
	satellites_poll(true, utc, &place);
	CHECK(satellites_state() == SATELLITES_NO_LIST && satellites_passes() == 0);
	for (uint8_t i = 0; i < SATELLITES_MAX; i++)
		put_record(i, &sets[i]);
	kv_len = sizeof kv;
	cp_serial++;
	satellites_poll(true, 0, &place);
	CHECK(satellites_state() == SATELLITES_NO_TIME);
	satellites_poll(true, utc, NULL);
	CHECK(satellites_state() == SATELLITES_NO_PLACE);
	CHECK(satellites_get(3, &t) && strcmp(t.name, "SAT 4") == 0 && t.hz[1] == 145800000u && t.use[1] == SATELLITE_PICTURES &&
	      t.hz[2] == 0 && memcmp(&t.orbit, &sets[3], sizeof t.orbit) == 0);
	days(1, utc, place);
	days(4, utc, place);
	days(10, utc, place);
	days(3, utc, (satellite_place_t){ -645000000, 1799000000, 0 });
	days(3, utc, (satellite_place_t){ 890000000, 0, 0 });

	// Which are told: kept by their numbers, so a list in another order keeps them; the passes aren't worked out again
	kv_len = 3 * (int)SATELLITES_RECORD;
	cp_serial++;
	for (unsigned k = 0; k < 2000; k++)
		satellites_poll(true, utc, &place);
	uint8_t had = satellites_passes();
	CHECK(satellites_told(2) && satellites_tell(2, false) && satellites_tell(0, false) && !satellites_told(2) && quiet_len == 8);
	satellites_poll(true, utc, &place);
	CHECK(satellites_state() == SATELLITES_READY && satellites_passes() == had && !satellites_told(0) && satellites_told(1) && !satellites_told(2));
	put_record(0, &sets[2]);
	put_record(2, &sets[1]);
	put_record(1, &sets[0]);
	cp_serial++;
	satellites_poll(true, utc, &place);
	CHECK(satellites_state() == SATELLITES_WORKING && !satellites_told(0) && !satellites_told(1));
	CHECK(satellites_tell(0, true) && satellites_told(0) && satellites_tell(1, true) && quiet_len == 0 && !satellites_told(9));
	for (uint8_t k = 0; k < SATELLITES_MAX; k++)
		put_record(k, &sets[k]);
	kv_len = sizeof kv;
	for (uint32_t k = 0; k < 10; k++)
		put32(quiet + 4 * k, 1000 + k);		// of satellites long gone
	quiet_len = 40;
	cp_serial++;
	satellites_poll(true, utc, &place);
	CHECK(satellites_tell(5, false) && quiet_len == 40 && !satellites_told(5) && satellites_tell(5, true) && quiet_len == 36);
	quiet_len = 0;

	// One followed: its path begins and ends at the horizon, the frequency comes down as it passes, by some kHz
	days(4, utc, place);
	utc += 3 * 86400u;
	for (unsigned i = 0; i < 2000; i++)
		satellites_poll(true, utc, &place);
	uint8_t i = 0;
	while (satellites_pass(i, &p) && (p.height < 30 || p.rise < utc))
		i++;
	CHECK(satellites_pass(i, &p));
	satellites_watch(&p, 437800000u);
	CHECK(satellites_hz() == 0);
	for (unsigned k = 0; k < SATELLITES_TRACK + 2; k++)
		satellites_poll(true, p.rise + k, &place);
	uint16_t az;
	uint8_t el, high = 0;
	for (uint8_t k = 0; k < SATELLITES_TRACK; k++) {
		CHECK(satellites_track(k, &az, &el) && az < 360 && el <= 90);
		high = el > high ? el : high;
		CHECK(k != 0 && k != SATELLITES_TRACK - 1 ? true : el <= 1);
	}
	CHECK(!satellites_track(SATELLITES_TRACK, &az, &el) && high + 6 >= p.height && high <= p.height);
	uint32_t was = 500000000u;
	for (uint32_t at = p.rise + 30; at <= p.set; at++) {
		satellites_poll(false, at, &place);
		const satellite_now_t *now = satellites_now();
		CHECK(now->utc == at && now->shifted == satellites_hz() && satellites_hz() <= was + 5u);	// it is worked out in whole m/s
		was = satellites_hz();
		if (at == p.rise + 30)
			CHECK(was > 437805000u && was < 437811500u);
	}
	CHECK(was < 437795000u && was > 437788500u);
	satellites_watch(NULL, 0);
	CHECK(satellites_hz() == 0 && !satellites_track(0, &az, &el));
	// The clock set back: the passes of that time; by seconds only: nothing
	satellites_poll(true, utc + 86400u, &place);
	for (unsigned k = 0; k < 2000; k++)
		satellites_poll(true, utc, &place);
	same_as_searched(utc, &place, 23);
	satellites_poll(true, utc - 5u, &place);
	CHECK(satellites_state() == SATELLITES_READY);
	// Nobody wants them: nothing is worked out
	unsigned reads = kv_reads;
	satellites_poll(false, utc + 40 * 86400u, &place);
	CHECK(kv_reads == reads);
	// Orbit data 31 days old, damaged data, a list cut short
	for (unsigned k = 0; k < 200; k++)
		satellites_poll(true, sets[0].epoch_s + 31 * 86400u, &place);
	CHECK(satellites_state() == SATELLITES_OLD && satellites_passes() == 0);
	srand(3);
	for (unsigned k = 0; k < 400; k++) {
		for (uint8_t n = 0; n < SATELLITES_MAX; n++)
			put_record(n, &sets[n]);
		for (unsigned m = 0; m < 30; m++)
			kv[rand() % (int)sizeof kv] = (uint8_t)rand();
		kv_len = rand() % ((int)sizeof kv + 1);
		cp_serial++;
		for (unsigned m = 0; m < 300; m++)
			satellites_poll(true, utc, &place);
		for (uint8_t n = 0; satellites_pass(n, &p); n++)
			CHECK(p.satellite < satellites_count() && p.height <= 90 && p.set >= p.rise);
	}
}

// What the radio makes of the records a CPS wrote (sm00z/cps tools/check_satellites.mjs): the satellites, then the passes
// of 24 hours over a place
static int read_file(char **argv)
{
	FILE *f = fopen(argv[0], "rb");
	satellite_place_t place = { atoi(argv[1]), atoi(argv[2]), 0 };
	uint32_t utc = (uint32_t)strtoul(argv[3], NULL, 10);
	satellite_t t;
	satellite_pass_t p;
	if (f == NULL)
		return 1;
	kv_len = (int)fread(kv, 1, sizeof kv, f);
	fclose(f);
	for (uint8_t i = 0; satellites_get(i, &t); i++) {
		satellite_orbit_t o;
		printf("S %s|%u|", t.name, t.orbit.catalog_id);
		for (uint8_t k = 0; k < SATELLITES_HZ; k++)
			printf("%u:%u ", t.hz[k], t.use[k]);
		printf("|%u %u %u %u %u %u %u %d %u|%d\n", t.orbit.epoch_s, t.orbit.inclination, t.orbit.raan, t.orbit.argument_perigee,
		       t.orbit.mean_anomaly, t.orbit.eccentricity_e7, t.orbit.mean_motion_e8, (int)t.orbit.mean_motion_dot_e8,
		       t.orbit.epoch_fraction_q16, satellite_orbit_init(&o, &t.orbit));
	}
	for (unsigned i = 0; i < 100000u && (i < 2 || satellites_state() == SATELLITES_WORKING); i++)
		satellites_poll(true, utc, &place);
	for (uint8_t i = 0; satellites_pass(i, &p); i++)
		printf("P %u %u %u %u %u\n", p.satellite, p.rise, p.set, p.top, p.height);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc == 6 && strcmp(argv[1], "read") == 0)
		return read_file(argv + 2);
	FILE *f = fopen(argc > 1 ? argv[1] : "data/satellite_refs.txt", "r");
	char line[256];
	unsigned stored = 0, first = 0, want = 0, got = 0, missed = 0, passes = 0, looks = 0;
	double worst_rise = 0, worst_top = 0, worst_el = 0, worst_look = 0, worst_hz = 0;
	satellite_orbit_t orbit;
	satellite_place_t place = { 0 };
	satellite_pass_t list[40];
	if (f == NULL) {
		printf("no references\n");
		return 1;
	}
	while (fgets(line, sizeof line, f) != NULL) {
		if (line[0] == 'S') {
			satellite_elements_t e = { 0 };
			unsigned t0;
			int la, lo, h, dot;
			if (sscanf(line, "S %u %u %u %u %u %u %u %u %d %d %d %d %u %u %u", &id, &e.epoch_s, &e.inclination, &e.raan,
				   &e.argument_perigee, &e.mean_anomaly, &e.eccentricity_e7, &e.mean_motion_e8, &dot, &la, &lo, &h, &t0,
				   &first, &want) != 15)
				return 1;
			e.catalog_id = id;
			e.mean_motion_dot_e8 = dot;
			place = (satellite_place_t){ la, lo, h };
			CHECK(satellite_orbit_init(&orbit, &e));
			if (stored < SATELLITES_MAX)
				sets[stored++] = e;
			satellite_search_t s;
			satellite_search_begin(&s, t0, t0 + 86400u);
			got = 0;
			uint8_t r;
			unsigned rounds = 0;
			while ((r = satellite_search(&s, &orbit, &place, 5, &list[got])) != SATELLITE_NONE && got < 39 && rounds++ < 5000)
				got += r == SATELLITE_FOUND;
			CHECK(r == SATELLITE_NONE);
			looks += rounds * 5;
		} else if (line[0] == 'P') {
			unsigned rise, set, top;
			double el;
			sscanf(line, "P %u %u %u %lf", &rise, &set, &top, &el);
			passes++;
			int hit = -1;
			for (unsigned i = 0; i < got; i++)
				if (llabs((long long)list[i].top - (long long)top) < 120)
					hit = (int)i;
			if (hit < 0) {
				missed++;
				CHECK(el < 1.0);	// one along the horizon may be none
				continue;
			}
			double dr = fmax(fabs((double)list[hit].rise - rise), fabs((double)list[hit].set - set));
			if (el >= 5) {
				worst_rise = fmax(worst_rise, dr);
				worst_top = fmax(worst_top, fabs((double)list[hit].top - top));
				CHECK(dr <= 20);
			}
			worst_el = fmax(worst_el, fabs(list[hit].height - el));
			CHECK(fabs(list[hit].height - el) <= 3.0);
		} else if (line[0] == 'L') {
			unsigned at;
			double el, az, km, rate;
			satellite_observation_t o;
			sscanf(line, "L %u %lf %lf %lf %lf", &at, &el, &az, &km, &rate);
			CHECK(satellite_orbit_observe(&orbit, at, place.latitude_e7, place.longitude_e7, place.altitude_m, &o));
			worst_look = fmax(worst_look, fabs(o.range_m / 1000.0 - km));
			CHECK(fabs(o.range_m / 1000.0 - km) <= 100.0);
			double hz = 437800000.0 * (1 - rate / 299792.458);
			worst_hz = fmax(worst_hz, fabs((double)satellite_shifted(437800000u, o.range_rate_cm_s) - hz));
			CHECK(fabs((double)satellite_shifted(437800000u, o.range_rate_cm_s) - hz) <= 500.0);
		}
	}
	fclose(f);
	printf("%u passes, %u not found; worst: rise or set %.0f s, highest %.0f s, height %.1f deg, distance %.1f km, shift %.0f Hz; %u looks\n",
	       passes, missed, worst_rise, worst_top, worst_el, worst_look, worst_hz, looks);
	CHECK(passes > 50 && stored == SATELLITES_MAX);
	list_test();
	printf("%s: %u checks, %u failures\n", failures ? "FAILED" : "PASSED", checks, failures);
	return failures != 0;
}
