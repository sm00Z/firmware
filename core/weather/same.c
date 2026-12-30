// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "weather/same.h"
#include "weather/same_events.h"

#include <string.h>

#define STEP		279620267u	// 2^32 * 520.8333 / 8000: a sample's part of a bit
#define STEP_OFF	(STEP / 200u)	// the clock may be 0.5 % off
#define TONE_STEP	563714458u	// 2^32 * 1050 / 8000

#define PREAMBLE	0xD5u			// 0xAB as it is sent, the first bit uppermost
#define PREAMBLES	0xD5D5D5D5u
#define MAGIC_ZCZC	0x5AC25AC2u		// ZCZC and NNNN as sent
#define MAGIC_NNNN	0x72727272u

#define ERRS_MAX	15u	// of the 64 bits: another turn of the preamble differs in 16
#define ERRS_WEAK	10u	// for a new preamble in a burst that looks like noise by now
#define ERRS_BURST	6u	// and in one that doesn't
#define SETTLE_BITS	22u	// how long a better match is waited for
#define ALIGN_BITS	8u	// of the preamble, whole bytes, to learn where a bit begins
#define LEARN_BITS	16u	// and then the tones
#define WAIT_BITS	110u	// from the learning to ZCZC, at most
#define UNIT		24	// a stored step: 1.5 nats, in sixteenths
#define ONE_MAX		4	// the most one burst says about a bit
#define COST_NOW	400u	// the reading's chance to be wrong, in 1/100000 (lead()), when a burst may still come
#define COST_LAST	1200u	// and when none will

enum { SEARCH, ALIGN, LEARN, WAIT, BURST };

// sin, 64 steps a turn, and a quarter more for the cosine
static const int8_t sine[80] = {
	0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126,
	127, 126, 125, 122, 117, 112, 106, 98, 90, 81, 71, 60, 49, 37, 25, 12,
	0, -12, -25, -37, -49, -60, -71, -81, -90, -98, -106, -112, -117, -122, -125, -126,
	-127, -126, -125, -122, -117, -112, -106, -98, -90, -81, -71, -60, -49, -37, -25, -12,
	0, 12, 25, 37, 49, 60, 71, 81, 90, 98, 106, 112, 117, 122, 125, 126 };

static int32_t clamp(int32_t v, int32_t lim)
{
	return v > lim ? lim : v < -lim ? -lim : v;
}

static uint32_t mag(const same_iq_t *v)
{
	uint32_t x = (uint32_t)(v->i < 0 ? -v->i : v->i), y = (uint32_t)(v->q < 0 ? -v->q : v->q);
	if (x < y) {
		uint32_t t = x;
		x = y;
		y = t;
	}
	uint32_t z = x - x / 8u + y / 2u;	// within 3 % of the root
	return z > x ? z : x;
}

static uint32_t square(const same_iq_t *v)
{
	return (uint32_t)(v->i * v->i + v->q * v->q);
}

// Its angle, 2^32 a turn, within 0.3 degrees
static uint32_t angle(const same_iq_t *v)
{
	int32_t x = v->i < 0 ? -v->i : v->i, y = v->q < 0 ? -v->q : v->q;
	if (x == 0 && y == 0)
		return 0;
	int32_t lo = x < y ? x : y, hi = x < y ? y : x;
	int32_t z = lo * 4096 / hi;
	int32_t a = z * 8192 + z * (4096 - z) / 4096 * 2549;	// an eighth of a turn is 2^25 here
	uint32_t t = (uint32_t)a << 4;
	if (x < y)
		t = 0x40000000u - t;
	if (v->i < 0)
		t = 0x80000000u - t;
	return v->q < 0 ? 0u - t : t;
}

static unsigned ones(uint32_t x)
{
	x -= (x >> 1) & 0x55555555u;
	x = (x & 0x33333333u) + ((x >> 2) & 0x33333333u);
	x = (x + (x >> 4)) & 0x0F0F0F0Fu;
	return (x * 0x01010101u) >> 24;
}

// ---- The header, read from the bursts' sum ----

// The figure of a character's bit: 0 to 4, and 5 for bits 6 and 5, which are always opposite
static int acc_get(const same_t *d, unsigned ch, unsigned bit)
{
	unsigned k = ch * 6u + bit;
	return (int)((d->u.acc[k / 2u] >> (k % 2u * 4u)) & 15u) - 8;
}

static void acc_add(same_t *d, unsigned ch, unsigned bit, int32_t figure)
{
	unsigned k = ch * 6u + bit, sh = k % 2u * 4u;
	int v = (int)clamp((figure + (figure < 0 ? -UNIT / 2 : UNIT / 2)) / UNIT, ONE_MAX);
	v = (int)clamp(acc_get(d, ch, bit) + v, 7) + 8;
	d->u.acc[k / 2u] = (uint8_t)((d->u.acc[k / 2u] & ~(15u << sh)) | (unsigned)v << sh);
}

static unsigned code_of(char c)
{
	return ((unsigned)c & 31u) | ((unsigned)c & 64u) >> 1;
}

static char char_of(unsigned code)
{
	return (char)((code & 32u) ? 64u | (code & 31u) : 32u | code);
}

typedef struct {
	int8_t v[6];
} figures_t;

static void figures(const same_t *d, unsigned ch, figures_t *f)
{
	for (unsigned b = 0; b < 6; b++)
		f->v[b] = (int8_t)acc_get(d, ch, b);
}

// How much the figures speak against a character: 0 when every bit fits
static int against(const figures_t *f, unsigned code)
{
	int n = 0;
	for (unsigned b = 0; b < 6; b++, code >>= 1) {
		int v = (code & 1u) ? -f->v[b] : f->v[b];
		if (v > 0)
			n += v;
	}
	return n;
}

static int against_at(const same_t *d, unsigned ch, char c)
{
	figures_t f;
	figures(d, ch, &f);
	return against(&f, code_of(c));
}

typedef struct {
	const same_t *d;
	uint32_t cost;		// the chance that something was misread, in 1/100000
	unsigned odd;		// what speaks against the format
	bool wrong;		// it can't be this
	uint8_t least;		// the least sure character's lead
	unsigned odd_max;	// what one character may have against it
} reading_t;

// A choice was made with this lead over the next best. The figures are in steps of 1.5 nats, so a lead of n is
// wrong once in e^1.5n: the chances add up over the header
static void lead(reading_t *r, int n)
{
	static const uint16_t cost[8] = { 50000, 18000, 4700, 1100, 250, 55, 12, 1 };
	if (n < 0)
		r->wrong = true;
	else {
		r->cost += cost[n > 7 ? 7 : n];
		if (n < r->least)
			r->least = (uint8_t)n;
	}
}

static void odd(reading_t *r, int n)
{
	r->odd += (unsigned)n;
	if ((unsigned)n > r->odd_max)
		r->wrong = true;
}

// A digit, one of those in the mask
static unsigned digit(reading_t *r, unsigned ch, unsigned mask)
{
	int best = 99, next = 99;
	unsigned v = 0;
	figures_t f;
	figures(r->d, ch, &f);
	for (unsigned k = 0; k < 10; k++) {
		if (!((mask >> k) & 1u))
			continue;
		int a = against(&f, 16u + k);
		if (a < best) {
			next = best;
			best = a;
			v = k;
		} else if (a < next)
			next = a;
	}
	lead(r, next - best);
	odd(r, best);
	return v;
}

#define ANY	0x3FFu

// The location at this place
static uint32_t location(reading_t *r, unsigned ch)
{
	uint32_t v = 0;
	for (unsigned k = 0; k < 6; k++)
		v = v * 10u + digit(r, ch + k, ANY);
	return v;
}

// The character the figures show, and its least sure bit
static char plain(const same_t *d, unsigned ch, int *near)
{
	unsigned code = 0;
	figures_t f;
	figures(d, ch, &f);
	for (unsigned b = 0; b < 6; b++) {
		int v = f.v[b];
		code |= (unsigned)(v > 0) << b;
		v = v < 0 ? -v : v;
		*near = v < *near ? v : *near;
	}
	return char_of(code);
}

typedef struct {
	const char *text;
	int best, second;		// what speaks against it, and against the one after it
} pick_t;

// The likeliest of a list of three letters, each this many bytes after the one before
static pick_t pick(const same_t *d, unsigned ch, const char *list, unsigned step, unsigned n)
{
	pick_t p = { list, 99, 99 };
	figures_t f[3];
	for (unsigned k = 0; k < 3; k++)
		figures(d, ch + k, &f[k]);
	for (; n > 0; n--, list += step) {
		int a = 0;
		for (unsigned k = 0; k < 3; k++)
			a += against(&f[k], code_of(list[k]));
		if (a < p.best) {
			p.second = p.best;
			p.best = a;
			p.text = list;
		} else if (a < p.second)
			p.second = a;
	}
	return p;
}

static void taken(reading_t *r, const pick_t *p, char *out)
{
	lead(r, p->second - p->best);
	odd(r, p->best);
	memcpy(out, p->text, 4);
}

static void originator(reading_t *r, char *out)
{
	static const char org[5][4] = { "WXR", "EAS", "CIV", "PEP", "EAN" };
	pick_t p = pick(r->d, 0, org[0], sizeof org[0], 5);
	taken(r, &p, out);
}

// The event: a known code when the figures allow one, else any three letters, which must then be much surer
static void event(reading_t *r, char *out)
{
	pick_t p = pick(r->d, 4, same_events[0].code, sizeof same_events[0], same_event_count);
	if (p.best <= (int)r->odd_max) {
		taken(r, &p, out);
		return;
	}
	int near = 7;
	for (unsigned c = 0; c < 3; c++) {
		out[c] = plain(r->d, 4u + c, &near);
		if (out[c] < 'A' || out[c] > 'Z')
			r->wrong = true;
	}
	out[3] = 0;
	// One step from a known code is that code misread, unless every burst says otherwise at its loudest
	int all = r->d->bursts > 1 ? 7 : ONE_MAX;
	lead(r, near < all || p.best < all ? -1 : near);
}

// The dash or plus after a location, and the other dashes
static void mark_at(reading_t *r, unsigned ch, char is, char isnt)
{
	int a = against_at(r->d, ch, is);
	if (against_at(r->d, ch, (char)(is ^ 0x5F)) < 6)	// what speaks for it: every bit turned over
		r->wrong = true;	// silence
	if (isnt)
		lead(r, against_at(r->d, ch, isnt) - a);
	odd(r, a);
}

static uint32_t mix(uint32_t hash, uint32_t v)
{
	return (hash ^ v) * 16777619u;
}

// The header with n locations, or nothing. The message goes where the figures were, each part of it over
// characters already read: the locations are written first, 4 bytes for the 21 of each, then what stands before them
static bool read_header(same_t *d, unsigned n, uint32_t most)
{
	reading_t r = { .d = d, .least = 7, .odd_max = d->bursts > 1 ? ONE_MAX : 0u };
	// The digits TTTT and JJJHHMM may have: 00, 15, 30 or 45 minutes; day 0xx to 3xx; 0x to 2x hours
	static const uint16_t when[11] = { ANY, ANY, 0x01B, 0x021, 0x00F, ANY, ANY, 0x007, ANY, 0x03F, ANY };
	char org[4], ev[4];
	unsigned t = 7u * n + 7u;	// the plus

	// The marks first: most calls end here
	for (unsigned k = 0; k < n && !r.wrong; k++)
		mark_at(&r, 7u * k + 7u, '-', '+');
	mark_at(&r, t, '+', '-');
	mark_at(&r, 3, '-', 0);
	mark_at(&r, t + 5u, '-', 0);
	mark_at(&r, t + 13u, '-', 0);
	mark_at(&r, t + 22u, '-', 0);
	if (r.wrong)
		return false;
	originator(&r, org);
	event(&r, ev);
	for (unsigned k = 4; k < 7; k++)	// no small letters: in those bits 6 and 5 don't differ
		r.wrong |= acc_get(d, k, 5) < ONE_MAX;
	for (unsigned k = 0; k < n && !r.wrong; k++)
		location(&r, 7u * k + 8u);
	uint8_t v[11];
	for (unsigned k = 0; k < 11; k++)
		v[k] = (uint8_t)digit(&r, t + 1u + k + (k >= 4), when[k]);
	unsigned hours = v[0] * 10u + v[1], mins = v[2] * 10u + v[3];
	unsigned day = v[4] * 100u + v[5] * 10u + v[6];
	unsigned hour = v[7] * 10u + v[8], minute = v[9] * 10u + v[10];
	if (d->bursts == 1 && r.least < ONE_MAX)
		return false;
	if (r.wrong || r.cost > most || r.odd > 3u * d->bursts + n / 4u || day < 1 || day > 366 || hour > 23 ||
	    mins % 15u != 0)
		return false;

	uint32_t hash = 2166136261u;
	for (unsigned k = 0; k < 3; k++)
		hash = mix(hash, (uint32_t)org[k] << 8 | (uint8_t)ev[k]);
	same_msg_t *m = &d->u.msg;
	for (unsigned k = 0; k < n; k++) {
		uint32_t loc = location(&r, 7u * k + 8u);
		m->loc[k] = loc;
		hash = mix(hash, loc);
	}
	m->n_loc = (uint8_t)n;
	m->bursts = d->bursts;
	m->sure = d->bursts == 1 ? SAME_SURE_SINGLE : r.least > ONE_MAX ? SAME_SURE_AGREED : SAME_SURE_COMBINED;
	m->minutes = (uint16_t)(hours * 60u + mins);
	m->day = (uint16_t)day;
	m->hour = (uint8_t)hour;
	m->minute = (uint8_t)minute;
	hash = mix(mix(hash, m->minutes), (day * 24u + hour) * 60u + minute) | 1u;
	m->repeat = hash == d->last;
	d->last = hash;
	memcpy(m->org, org, sizeof org);
	memcpy(m->event, ev, sizeof ev);
	// The station's name decides nothing: a character that isn't clear doesn't hold the message up
	for (unsigned k = 0; k < 8; k++) {
		int near = 7;
		char c = plain(d, t + 14u + k, &near);
		bool fits = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' || c == ' ';
		m->station[k] = fits && near >= 2 ? c : '?';
	}
	m->station[8] = 0;
	return true;
}

// ---- The bursts ----

// From one burst to the third, with some room: 1 s, and its length
static uint32_t window_for(unsigned n)
{
	return 2u * (SAME_RATE + (21u + 30u + 7u * n) * 123u) + SAME_RATE / 2u;
}

static void forget(same_t *d)
{
	d->bursts = 0;
	d->done = false;
	memset(d->u.acc, 0x88, sizeof d->u.acc);
}

static bool try_read(same_t *d, unsigned n)
{
	// One burst alone must be clean in every bit; its figures then all stand at its most
	if (d->bursts == 1 ? d->bad || !read_header(d, n, UINT32_MAX) :
	    !read_header(d, n, d->bursts == 2 && !d->last_try ? COST_NOW : COST_LAST))
		return false;
	d->done = true;
	d->window = window_for(n);
	d->state = SEARCH;
	return true;
}

// ZCZC was found
static void burst_begin(same_t *d)
{
	if (d->bursts > 0) {
		// Not read yet, it may be the longest there is. The end mark, or the alarm tone's length, keeps two apart
		uint32_t window = d->done ? d->window : window_for(SAME_LOC_MAX);
		if (d->now - d->anchor > window || (!d->done && d->bursts >= 3))
			forget(d);
	}
	if (d->done) {
		d->state = SEARCH;
		return;
	}
	if (d->bursts++ == 0)
		d->anchor = d->now;
	else	// a third one would come as long after this one as this one after the first
		d->due = d->now + (d->now - d->anchor) + SAME_RATE / 2u;
	d->state = BURST;
	d->bits = 0;
	d->bad = false;
	d->level = d->expect;
}

// No third burst came: the two are all there is
static same_ev_t give_up(same_t *d)
{
	d->last_try = true;
	for (unsigned n = 1; n <= SAME_LOC_MAX; n++)
		if (try_read(d, n))
			break;
	d->last_try = false;
	d->state = SEARCH;
	if (d->done)
		return SAME_EV_MESSAGE;
	forget(d);
	return SAME_EV_NONE;
}

// A bit of a burst, with its figure. A burst isn't ended by silence or noise, which may be a fade: it ends with the
// header read, at the longest one's length, or with the next preamble, which is looked for all along
static same_ev_t burst_bit(same_t *d, int32_t figure)
{
	int32_t size = figure < 0 ? -figure : figure;
	d->level += ((size > d->expect ? d->expect : size) - d->level) / 16;
	if (size < d->expect / 2 || size > d->expect * 2)
		d->bad = true;
	unsigned bit = d->bits % 8u, ch = d->bits / 8u;
	d->bits++;
	if (bit == 5)
		d->held = figure;
	else if (bit == 6) {
		if ((figure > 0) == (d->held > 0))
			d->bad = true;
		figure -= d->held;
	} else if (bit == 7 && figure > 0)
		d->bad = true;
	if (ch == 0)	// the dash after ZCZC
		return SAME_EV_NONE;
	ch--;
	if (bit != 5 && bit != 7)
		acc_add(d, ch, bit == 6 ? 5 : bit, figure);
	if (bit != 7)
		return SAME_EV_NONE;
	ch++;
	if (ch >= 37 && (ch - 30u) % 7u == 0 && try_read(d, (ch - 30u) / 7u))
		return SAME_EV_MESSAGE;
	if (ch >= SAME_TEXT_MAX)
		d->state = SEARCH;
	return SAME_EV_NONE;
}

// How well the last 32 bits fit ZCZC or NNNN, each counted by how sure it was: less than one
// part in `of` may differ
static bool fits(const same_t *d, uint32_t magic, unsigned of)
{
	uint32_t ok = ~(d->sign ^ magic);
	unsigned all = ones(d->mag0) + 2u * ones(d->mag1);
	unsigned good = ones(d->mag0 & ok) + 2u * ones(d->mag1 & ok);
	return all >= 32 && (all - good) * of < all;
}

static same_ev_t wait_bit(same_t *d, int32_t figure)
{
	int32_t size = (figure < 0 ? -figure : figure) / UNIT;
	size = size > 3 ? 3 : size;
	d->sign = d->sign << 1 | (figure > 0);
	d->mag0 = d->mag0 << 1 | ((unsigned)size & 1u);
	d->mag1 = d->mag1 << 1 | ((unsigned)size >> 1);
	if (++d->bits < 32)
		return SAME_EV_NONE;
	if (fits(d, MAGIC_ZCZC, 8)) {
		d->clock = d->step;
		burst_begin(d);
	} else if (fits(d, MAGIC_NNNN, 16)) {
		d->state = SEARCH;
		forget(d);
		// Three bursts, 1.3 s apart
		bool again = d->eom && d->now - d->eom_at < SAME_RATE * 7u / 2u;
		if (!again) {
			d->eom = true;
			d->eom_at = d->now;
			return SAME_EV_END;
		}
	} else if (d->bits > WAIT_BITS)
		d->state = SEARCH;
	return SAME_EV_NONE;
}

// What the tones' sizes and noise make of a clean bit, half of it from each tone
static int32_t half_of(const same_t *d, unsigned k)
{
	return (int32_t)(square(&d->c[k]) * 16u / d->noise[k]);
}

static void learn(same_t *d)
{
	memset(d->c, 0, sizeof d->c);
	d->noise[0] = d->noise[1] = 0;
	d->bits = 0;
}

// The tones are known, and where a bit really begins
static void learned(same_t *d)
{
	uint32_t turn_of[2];
	bool first = d->state == ALIGN;
	unsigned marks = d->bits * 5u / 8u, spaces = d->bits - marks;
	d->state = SEARCH;
	for (unsigned k = 0; k < 2; k++) {
		same_iq_t *c = &d->c[k];
		int32_t n = (int32_t)(k ? marks : spaces);
		c->i = clamp(c->i / n, 1023);
		c->q = clamp(c->q / n, 1023);
		// Each tone's noise is what is heard at it while the other one sounds
		d->noise[k] = d->noise[k] / (k ? spaces : marks) + 1u;
		if (mag(c) < 16 || half_of(d, k) < 8)
			return;		// no tone here
		turn_of[k] = angle(c);
	}
	// The tones are one cycle a bit apart: the angle between them is the time from our bit's start to the real one,
	// whatever the audio path did to both alike
	if (first) {
		uint32_t begins = turn_of[0] - turn_of[1], part = (begins + 0x10000000u) >> 29;
		unsigned base = (part + 7u) & 7u;
		d->held = (int32_t)((part << 29) - begins) / 15;	// for the samples of one bit
		d->skip = ((base - d->base) & 7u) - 1u < 4u;	// a little later: the bit that ends there was already taken
		if (!d->skip)
			d->slew = d->held;
		d->base = (uint8_t)base;
		learn(d);
	}
	d->state = first ? LEARN : WAIT;
	d->bits = 0;
}

// A bit has ended: its figure, or false when there is none to use yet. Not inlined: its variables are then off the
// stack while a header is read
static __attribute__((noinline)) bool bit_end(same_t *d, int32_t *out)
{
	if (d->skip) {
		d->skip = false;
		d->slew = d->held;	// from the real start of the bit
		return false;
	}
	d->slew = 0;
	same_iq_t x[2];
	for (unsigned k = 0; k < 2; k++) {
		x[k].i = clamp(d->sum[k].i >> d->shift, 4095);
		x[k].q = clamp(d->sum[k].q >> d->shift, 4095);
	}
	if (d->state == ALIGN || d->state == LEARN) {
		unsigned bit = (PREAMBLE >> (7u - (d->bits + d->turn) % 8u)) & 1u;
		d->c[bit].i += x[bit].i;
		d->c[bit].q += x[bit].q;
		d->noise[!bit] += square(&x[!bit]);
		if (++d->bits == (d->state == ALIGN ? ALIGN_BITS : LEARN_BITS))
			learned(d);
		return false;
	}
	int32_t figure = 0, dot[2];
	uint32_t power[2], heard[2], usual = 0;
	d->expect = 0;
	for (unsigned k = 0; k < 2; k++) {
		const same_iq_t *c = &d->c[k];
		power[k] = square(c);
		heard[k] = square(&x[k]);
		if (d->noise[k] < power[k] / 32u + 8u)
			d->noise[k] = power[k] / 32u + 8u;
		usual += 4u * d->noise[k] + power[k] / 8u;
		// 1/16 nats: 16 * 2 (x . c - |c|^2 / 2) / noise
		dot[k] = clamp(x[k].i * c->i + x[k].q * c->q, 1 << 25);
		int32_t half = half_of(d, k), f = dot[k] / 4 * 32 / (int32_t)(d->noise[k] / 4u) - half;
		figure += k ? f : -f;
		d->expect += half;
	}
	figure = clamp(figure, 32767);
	unsigned is = figure > 0;
	// Neither one tone nor the other (a click, a burst of noise): the bit says nothing
	if ((int32_t)(power[is] + heard[0] + heard[1]) - 2 * dot[is] >= (int32_t)usual) {
		figure = 0;
		is = heard[1] > heard[0];
	}
	// The other tone goes on telling the noise
	d->noise[!is] += ((int32_t)heard[!is] - (int32_t)d->noise[!is]) / (d->state == WAIT ? 16 : 32);

	// The heard one tells its size and phase, and by its phase keeps the clock
	if (heard[is] >= power[is] / 4u) {
		same_iq_t *c = &d->c[is];
		c->i += (x[is].i - c->i) / 16;
		c->q += (x[is].q - c->q) / 16;
		int32_t off = (int32_t)(angle(&x[is]) - angle(c)) / (is ? 4 : 3);
		d->slew = off / (15 * 16);
		d->step = STEP + (uint32_t)clamp((int32_t)(d->step - STEP) + off / (15 * 1000), (int32_t)STEP_OFF);
	}
	*out = figure;
	return true;
}

// Looks for the preamble at one of the 8 bit clocks
static void search(same_t *d, unsigned p, bool bit)
{
	d->older[p] = d->older[p] << 1 | d->hist[p] >> 31;
	d->hist[p] = d->hist[p] << 1 | bit;
	if (d->state != SEARCH && d->state != BURST)	// taken: this must bring a burst first, or nothing
		return;
	unsigned errs = ones(d->hist[p] ^ PREAMBLES) + ones(d->older[p] ^ PREAMBLES), max = ERRS_MAX;
	if (d->state == BURST)
		max = d->level < d->expect * 3 / 4 ? ERRS_WEAK : ERRS_BURST;
	bool cand = d->cand_left > 0;
	if (cand) {
		d->cand_left--;
		max = d->cand_errs;
	}
	if (errs < max) {
		// The wait isn't begun anew, only stretched to a whole bit of the better clock
		d->cand_left = (uint8_t)(!cand ? 8u * SETTLE_BITS : d->cand_left == 0 ? 8u : (d->cand_left + 7u) & ~7u);
		d->cand_bits = d->cand_left / 8u;
		d->cand_errs = (uint8_t)errs;
		return;
	}
	if (d->cand_left != 0 || d->cand_bits == 0)
		return;
	// This is the bit clock, cand_bits after the match
	uint32_t m = mag(&d->sum[1]), s = mag(&d->sum[0]);
	m = m > s ? m : s;
	d->shift = 0;
	while (m >> d->shift > 700u)
		d->shift++;
	learn(d);
	d->base = (uint8_t)p;
	d->turn = d->cand_bits;
	d->cand_bits = 0;
	d->skip = false;
	d->slew = 0;
	d->step = d->clock;
	d->state = ALIGN;
}

void same_reset(same_t *d)
{
	uint32_t last = d->last;
	memset(d, 0, sizeof *d);
	d->last = last;
	d->step = d->clock = STEP;
	forget(d);
}

void same_init(same_t *d)
{
	d->last = 0;
	same_reset(d);
}

// ---- The alarm tone ----

#define TONE_BLOCK	320u	// 40 ms
#define TONE_BLOCKS	(SAME_ALARM_MS / 40u)

// A block counts when 1050 Hz is a good part of its sound (a pure tone gives 25 here) and the phase went on as 1050 Hz does: within 6 Hz
static bool tone_block(same_t *d)
{
	int32_t i = d->tone.i >> 15, q = d->tone.q >> 15;
	bool on = mag(&d->tone) / 10u >= d->tone_level && d->tone_level > TONE_BLOCK * 4u &&
		  i * d->tone_was.i + q * d->tone_was.q >= 0;
	d->tone_was.i = i;
	d->tone_was.q = q;
	d->tone.i = d->tone.q = 0;
	d->tone_level = 0;
	d->tone_n = 0;
	if (on) {
		if (d->tone_on < TONE_BLOCKS)
			d->tone_on++;
	} else {
		d->tone_on = (uint8_t)(d->tone_on > 4 ? d->tone_on - 4 : 0);
		if (d->tone_on == 0)
			d->tone_told = false;
	}
	if (d->tone_on < TONE_BLOCKS || d->tone_told)
		return false;
	d->tone_told = true;
	return true;
}

// ---- The samples ----

static same_ev_t part_end(same_t *d, unsigned p)
{
	for (unsigned k = 0; k < 2; k++) {	// two samples at most: 16 bits are enough
		int16_t *was = d->ring[p][k];
		int32_t i = d->part[k].i >> 8, q = d->part[k].q >> 8;
		d->part[k] = (same_iq_t){ 0 };
		d->sum[k].i += i - was[0];
		d->sum[k].q += q - was[1];
		was[0] = (int16_t)i;
		was[1] = (int16_t)q;
	}
	same_ev_t ev = SAME_EV_NONE;
	int32_t figure;
	if (d->state != SEARCH && p == d->base && bit_end(d, &figure))
		ev = d->state == WAIT ? wait_bit(d, figure) : burst_bit(d, figure);
	if (d->state == SEARCH) {	// the clock runs on evenly, as the last burst had it
		d->slew = 0;
		d->step = d->clock;
	}
	if (d->bursts == 2 && !d->done && ev == SAME_EV_NONE && (int32_t)(d->now - d->due) >= 0)
		ev = give_up(d);
	search(d, p, mag(&d->sum[1]) > mag(&d->sum[0]));
	return ev;
}

size_t same_feed(same_t *d, const int16_t *pcm, size_t n, same_ev_t *ev)
{
	*ev = SAME_EV_NONE;
	for (size_t k = 0; k < n; k++) {
		int32_t x = pcm[k] - (d->dc_q8 >> 8);
		d->dc_q8 += x * 4;	// below 20 Hz is taken out
		x = clamp(x, 32767);
		d->now++;

		d->tone_phase += TONE_STEP;
		const int8_t *lo = &sine[d->tone_phase >> 26];
		d->tone.i += x * lo[16] >> 2;
		d->tone.q += x * lo[0] >> 2;
		d->tone_level += (uint32_t)(x < 0 ? -x : x);
		if (++d->tone_n == TONE_BLOCK && tone_block(d))
			*ev = SAME_EV_ALARM;

		uint32_t before = d->phase;
		d->phase += d->step + (uint32_t)d->slew;
		if ((before ^ d->phase) >> 29) {
			same_ev_t e = part_end(d, before >> 29);
			if (e != SAME_EV_NONE)
				*ev = e;
		}
		lo = &sine[(d->phase * 4u) >> 26];
		d->part[1].i += x * lo[16];
		d->part[1].q -= x * lo[0];
		lo = &sine[(d->phase * 3u) >> 26];
		d->part[0].i += x * lo[16];
		d->part[0].q -= x * lo[0];
		if (*ev != SAME_EV_NONE)
			return k + 1u;
	}
	return n;
}

bool same_loc_covers(uint32_t sent, uint32_t place)
{
	if (sent == 0)
		return true;
	uint32_t p = sent / 100000u, q = place / 100000u;
	sent %= 100000u;
	place %= 100000u;
	if (p != 0 && q != 0 && p != q)
		return false;
	return sent == place || (sent % 1000u == 0 && sent / 1000u == place / 1000u);
}

bool same_covers(const same_msg_t *m, uint32_t place)
{
	for (unsigned k = 0; k < m->n_loc; k++)
		if (same_loc_covers(m->loc[k], place))
			return true;
	return false;
}
