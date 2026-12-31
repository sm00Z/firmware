// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures (sstv_rx.h)
#include <stddef.h>
#include <string.h>
#include "sstv/sstv_rx.h"
#include "root64.h"

// --- The formats (Dayton paper, J. L. Barber N7CXI): times from the start of a line's sync pulse, us ---
enum { D_Y0, D_Y1, D_YAVG0, D_YAVG1, D_CR, D_CB, D_G, D_B, D_R };
typedef struct {
	int32_t at : 28;
	uint32_t to : 4;
	uint32_t len;
} seg_t;
typedef struct {
	char name[12];
	uint8_t code;
	uint8_t rows_a_line : 4;	// rows of ours a line gives
	uint8_t segs : 4;
	uint16_t rows;
	uint16_t sync;			// the pulse, also the one after the code
	uint32_t base;			// after the code's end: the first line's start
	uint32_t period;
	seg_t seg[4];
} mode_t_;

#define PD(name, code, rows, each, len, a, b) \
	{ name, code, each, 4, rows, 20000u, 0, 22080u + 4u * (len), \
	  { { 22080, a, len }, { 22080 + (int32_t)(len), D_CR, len }, { 22080 + 2 * (int32_t)(len), D_CB, len }, \
	    { 22080 + 3 * (int32_t)(len), b, len } } }
#define MARTIN(name, code, len) \
	{ name, code, 1, 3, 256, 4862u, 0, 4862u + 4u * 572u + 3u * (len), \
	  { { 5434, D_G, len }, { 5434 + 572 + (int32_t)(len), D_B, len }, { 5434 + 2 * (572 + (int32_t)(len)), D_R, len } } }
#define SCOTTIE(name, code, len) \
	{ name, code, 1, 3, 256, 9000u, 9000u + 2u * 1500u + 2u * (len), 9000u + 3u * 1500u + 3u * (len), \
	  { { -(1500 + 2 * (int32_t)(len)), D_G, len }, { -(int32_t)(len), D_B, len }, { 10500, D_R, len } } }
static const mode_t_ modes[SSTV_MODES] = {
	[SSTV_PD90] = PD("PD90", 99, 256, 2, 170240u, D_Y0, D_Y1),
	[SSTV_PD120] = PD("PD120", 95, 248, 1, 121600u, D_YAVG0, D_YAVG1),	// 640 x 496: a line's two rows are one here
	[SSTV_PD180] = PD("PD180", 96, 248, 1, 183040u, D_YAVG0, D_YAVG1),
	[SSTV_ROBOT36] = { "Robot 36", 8, 1, 2, 240, 9000u, 0, 150000u,
		{ { 12000, D_Y0, 88000u }, { 106000, D_CR, 44000u } } },	// (the odd lines': Cb)
	[SSTV_ROBOT72] = { "Robot 72", 12, 1, 3, 240, 9000u, 0, 300000u,
		{ { 12000, D_Y0, 138000u }, { 156000, D_CR, 69000u }, { 231000, D_CB, 69000u } } },
	[SSTV_MARTIN1] = MARTIN("Martin 1", 44, 146432u),
	[SSTV_MARTIN2] = MARTIN("Martin 2", 40, 73216u),
	[SSTV_SCOTTIE1] = SCOTTIE("Scottie 1", 60, 138240u),
	[SSTV_SCOTTIE2] = SCOTTIE("Scottie 2", 56, 88064u),
	[SSTV_SCOTTIE_DX] = SCOTTIE("Scottie DX", 76, 345600u),
};

const char *sstv_mode_name(uint8_t mode) { return mode < SSTV_MODES ? modes[mode].name : ""; }
uint16_t sstv_mode_rows(uint8_t mode) { return mode < SSTV_MODES ? modes[mode].rows : 0; }
uint16_t sstv_mode_seconds(uint8_t mode)
{
	return mode < SSTV_MODES ? (uint16_t)(modes[mode].period / 1000u * (modes[mode].rows / modes[mode].rows_a_line) / 1000u) : 0;
}

// A line as it should be, 1/65536 samples
static uint32_t whole(const sstv_rx_t *s)
{
	return (uint32_t)((uint64_t)modes[s->now.mode].period * 65536u * SSTV_RATE / 1000000u);
}

// us to 1/65536 samples at a line's own length
static __attribute__((noinline)) int64_t q16(const sstv_rx_t *s, int32_t us)
{
	return (int64_t)us * s->period / (int32_t)modes[s->now.mode].period;
}

// --- The filter: 950 to 2650 Hz, one sided (a tone turns the pair at its own rate), 25 taps, 1/16384 ---
// The other half is the same, its imaginary parts negated
static const int16_t fir_re[13] = { -27, -117, 0, -72, -90, 427, 283, -116, 419, -666, -2339, 503, 3493 };
static const int16_t fir_im[13] = { 84, -19, -74, 11, -278, -218, 390, 116, 304, 1307, -760, -3173, 0 };
// The cosine of a quarter turn in 20 steps, 1/16384: 100 Hz is a step a sample, 80 a turn
static const int16_t turn20[21] = {
	16384, 16333, 16182, 15931, 15582, 15137, 14598, 13970, 13255, 12458, 11585, 10641, 9630, 8561, 7438, 6270, 5063, 3825, 2563, 1286, 0,
};
static __attribute__((noinline)) int32_t cos80(uint32_t k)
{
	k %= 80u;
	if (k > 40u)
		k = 80u - k;
	return k > 20u ? -turn20[40u - k] : turn20[k];
}
static int32_t sin80(uint32_t k) { return cos80(k + 60u); }

static __attribute__((noinline)) int32_t limit(int32_t v, int32_t most) { return v > most ? most : v < -most ? -most : v; }

// The angle of (x, y), 65536 a turn
static uint16_t angle(int32_t y, int32_t x)
{
	uint32_t ax = (uint32_t)(x < 0 ? -x : x), ay = (uint32_t)(y < 0 ? -y : y);
	while ((ax | ay) >= 0x10000u) {
		ax >>= 1;
		ay >>= 1;
	}
	if ((ax | ay) == 0)
		return 0;
	uint32_t r = ax >= ay ? (ay << 15) / ax : (ax << 15) / ay;	// 1/32768
	uint32_t r2 = r * r >> 15;
	// atan(r) = r (0.995354 - 0.288679 r2 + 0.079331 r2 r2), in 1/65536 turns
	uint32_t a = r * ((10382u * 32768u - 3011u * r2 + (827u * r2 >> 15) * r2) >> 15) >> 15;
	if (ax < ay)
		a = 16384u - a;
	if (x < 0)
		a = 32768u - a;
	return (uint16_t)(y < 0 ? 65536u - a : a);
}

void sstv_rx_init(sstv_rx_t *s)
{
	memset(s, 0, sizeof *s);
	s->shift = 14;
}

// --- A picture's start and end ---
static void begin(sstv_rx_t *s, uint8_t mode, uint8_t flags)
{
	if (sstv_rx_receiving(s))
		sstv_rx_stop(s);
	memset(&s->peak_n, 0, offsetof(sstv_rx_t, now) - offsetof(sstv_rx_t, peak_n));
	s->on = true;
	if (++s->now.serial == 0)
		s->now.serial = 1;
	if (s->now.serial == s->ended.serial)
		s->now.serial++;
	s->now.mode = mode;
	s->now.flags = flags;
	s->now.rows = 0;
	s->now.quality = 100;
	s->period = whole(s);
	s->pure = 160;
}

static void finish(sstv_rx_t *s, uint8_t flags, uint16_t rows)
{
	uint16_t heard = (uint16_t)(s->good_line * modes[s->now.mode].rows_a_line);
	if ((flags & SSTV_CUT) != 0 && heard < rows)
		rows = heard;		// what came after its last pulse is noise
	if (2u * s->heard_all < (uint32_t)s->good_line)
		rows = 0;		// even a very weak picture has nearly all of them: this was none
	if ((s->now.flags & SSTV_LATE) != 0)
		flags &= (uint8_t)~SSTV_CUT;	// it ends when no more pulses come
	s->on = false;
	s->now.flags |= flags;
	s->now.rows = rows;
	s->ended = s->now;
}

void sstv_rx_stop(sstv_rx_t *s)
{
	if (s->on)
		finish(s, SSTV_CUT, s->now.rows);
}

// --- Points ---
static int64_t base_of(const sstv_rx_t *s, uint16_t line)
{
	if (line < s->trk_line)
		return s->base[line & 3u];
	return s->trk_base + (int64_t)(line - s->trk_line) * s->period;
}

static uint8_t clip(int32_t v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static __attribute__((noinline)) void average(uint8_t *p, uint8_t v, bool first) { *p = first ? v : (uint8_t)((*p + v + 1u) >> 1); }

static void point(sstv_rx_t *s, uint8_t to, uint16_t x, uint8_t v)
{
	const mode_t_ *m = &modes[s->now.mode];
	uint16_t row = (uint16_t)(s->line * m->rows_a_line);
	uint8_t *pair = s->q[s->head % SSTV_QUEUE];
	uint8_t *y = pair + (row & 1u) * SSTV_WIDTH, *cb = pair + 2u * SSTV_WIDTH, *cr = cb + SSTV_WIDTH / 2u;
	bool first = (row & 1u) == 0;
	switch (to) {
	case D_Y1:
		y += SSTV_WIDTH;
		// fall through
	case D_Y0:
	case D_YAVG0:
		y[x] = v;
		break;
	case D_YAVG1:
		average(&y[x], v, false);
		break;
	case D_CR:
	case D_CB: {	// of a line alone, or of two that are averaged; Robot 36 sends red with the even lines, blue with the odd ones
		bool turns = s->now.mode == SSTV_ROBOT36;
		average(to == D_CB || (turns && !first) ? &cb[x] : &cr[x], v, first || turns || m->rows_a_line == 2u);
		break;
	}
	// Green, blue, red: Y = 16 + 0.257 R + 0.504 G + 0.098 B, and blue and red less it
	case D_G:
		y[x] = (uint8_t)(16u + (v * 129u + 128u) / 256u);
		break;
	case D_B:
		y[x] = (uint8_t)(y[x] + (v * 25u + 128u) / 256u);
		average(&s->blue[x / 2u], v, (x & 1u) == 0);
		break;
	default: {	// D_R, the last: the colors' differences, Cb = 128 + 0.564 x 219/255 (B - Y'), of two points each
		y[x] = (uint8_t)(y[x] + (v * 66u + 128u) / 256u);
		int32_t luma = ((int32_t)y[x] - 16) * 298;	// 0 to 255, 1/256
		int32_t r = 128 + (((int32_t)v * 256 - luma) * 160 >> 16);
		if ((x & 1u) == 0) {
			s->red = (int16_t)r;
			break;
		}
		luma = (luma + ((int32_t)y[x - 1u] - 16) * 298) / 2;
		average(&cr[x / 2u], clip((s->red + r + 1) >> 1), first);
		average(&cb[x / 2u], clip(128 + (((int32_t)s->blue[x / 2u] * 256 - luma) * 126 >> 16)), first);
		break;
	}
	}
}

// A line's last point is done
static void line_done(sstv_rx_t *s)
{
	const mode_t_ *m = &modes[s->now.mode];
	uint16_t row = (uint16_t)(s->line * m->rows_a_line);
	s->line++;
	s->now.rows = (uint16_t)(s->line * m->rows_a_line);
	if (((row + m->rows_a_line) & 1u) == 0) {
		uint8_t at = s->head % SSTV_QUEUE;
		s->q_serial[at] = s->now.serial;
		s->q_row[at] = (uint8_t)(row / 2u);
		if ((uint8_t)(s->head - s->tail) < SSTV_QUEUE - 1u)
			s->head++;
		else
			s->dropped++;
	}
	if (s->now.rows >= m->rows)
		finish(s, 0, m->rows);
}

// The turn from one sample to the next, both SSTV_DELAY old, goes to the points it falls on
static void points(sstv_rx_t *s, sstv_iq_t z)
{
	const mode_t_ *m = &modes[s->now.mode];
	int32_t re = (z.re * s->last.re + z.im * s->last.im) >> 6, im = (z.im * s->last.re - z.re * s->last.im) >> 6;
	uint32_t hi = (s->t - SSTV_DELAY) << 8, lo = hi - 256u;
	while (s->on) {
		const seg_t *g = &m->seg[s->seg];
		if (!s->seg_on) {
			int64_t at = (base_of(s, s->line) + q16(s, g->at)) >> 8;
			if (at >= (int64_t)hi)
				return;
			s->seg_at = at < (int64_t)lo ? lo : (uint32_t)at;
			s->seg_len = (uint32_t)(q16(s, (int32_t)g->len) >> 8);
			lo = s->seg_at;
			s->seg_on = true;
			s->x = 0;
			s->acc_re = s->acc_im = 0;
			s->next = s->seg_at + s->seg_len / ((g->to == D_CR || g->to == D_CB) ? SSTV_WIDTH / 2u : SSTV_WIDTH);
		}
		uint32_t wide = (g->to == D_CR || g->to == D_CB) ? SSTV_WIDTH / 2u : SSTV_WIDTH;
		uint32_t end = s->next < hi ? s->next : hi;
		int32_t w = (int32_t)((end - lo) >> 4);
		s->acc_re += re * w;
		s->acc_im += im * w;
		if (s->next > hi)
			return;
		lo = s->next;
		uint16_t a = angle(s->acc_im, s->acc_re);
		int32_t v = ((int32_t)a - 12288) * 2550;	// 1500 Hz black, 2300 Hz white
		if (a > 40000u)
			v = -1;
		point(s, g->to, s->x, clip((v + 32768) >> 16));
		s->x++;
		s->acc_re = s->acc_im = 0;
		if (s->x < wide) {
			s->next = s->seg_at + (uint32_t)((uint64_t)s->seg_len * (s->x + 1u) / wide);
			continue;
		}
		s->seg_on = false;
		if (++s->seg >= m->segs) {
			s->seg = 0;
			line_done(s);
		}
	}
}

// --- The lines' clock ---
// How much of the 1200 Hz tone is in the last n of the 2 kHz values that end back before now; *part: 256 all of it
static uint64_t pulse(const sstv_rx_t *s, uint8_t n, uint8_t back, uint16_t *part)
{
	int32_t re = 0, im = 0;
	uint64_t e = 0;
	for (uint8_t i = 0; i < n; i++) {
		const sstv_iq_t *c = &s->sync[(s->sync_at + 2u * SSTV_SYNC_MAX - 1u - back - i) % SSTV_SYNC_MAX];
		re += c->re;
		im += c->im;
		e += (uint32_t)(c->re * c->re + c->im * c->im);
	}
	uint64_t v = (uint64_t)((int64_t)re * re + (int64_t)im * im);
	if (part != NULL)
		*part = e == 0 ? 0 : (uint16_t)(v * 256u / (e * n));
	return v;
}

static uint8_t sync_n(uint8_t mode) { return (uint8_t)((modes[mode].sync + 250u) / 500u); }

// Where a line's pulse was found, 1/65536 samples late: the clock follows, at first the line through all found so far
static void clock_fit(sstv_rx_t *s, int64_t off)
{
	uint32_t n = ++s->good;
	if (s->good > 24u)
		s->good = 24u;
	n = s->good;
	s->trk_base += off * (int64_t)(2u * (2u * n - 1u)) / (int64_t)(n * (n + 1u));
	if (n > 1u) {
		int64_t p = (int64_t)s->period + off * 6 / (int64_t)(n * (n + 1u));
		int64_t is = whole(s), far = is / 64;
		s->period = (uint32_t)(p > is + far ? is + far : p < is - far ? is - far : p);
	}
}

// A pulse is one when it is about as pure as those before it, and they are purer than noise's: noise has something like one in
// most lines, 80 of 256 pure on average, a picture so weak that it is hardly to be seen 150. Martin's 5 ms are the least sure:
// 105 of noise, 160 of a picture
static bool sure(sstv_rx_t *s, uint16_t part)
{
	bool brief = sync_n(s->now.mode) <= 10u;
	bool is = part >= 80u && part * 8u >= s->pure * (brief ? 6u : 5u) && s->pure >= (brief ? 130u : 112u);
	s->pure = (uint16_t)(s->pure + ((int32_t)part - s->pure) / 16);
	return is;
}

static void line_heard(sstv_rx_t *s, bool good)
{
	const mode_t_ *m = &modes[s->now.mode];
	s->base[s->trk_line & 3u] = s->trk_base;
	s->trk_base += s->period;
	s->trk_line++;
	s->heard = s->heard << 1 | (good ? 1u : 0u);
	if (s->heard_n < 32u)
		s->heard_n++;
	uint8_t k = 0;
	for (uint8_t i = 0; i < s->heard_n; i++)
		k = (uint8_t)(k + (s->heard >> i & 1u));
	s->now.quality = (uint8_t)(k * 100u / s->heard_n);
	if (good) {
		s->heard_all++;
		if (s->quiet != 0)
			s->quiet--;
	} else {
		s->quiet++;
	}
	if (s->quiet == 0)
		s->good_line = s->trk_line;
	// Over when 10 s of lines more have had no pulse than have had one. A code that no pulses follow was none
	bool none = s->heard_n == 6u && k < 4u;
	if (none || s->quiet > 10000000u / m->period + 1u) {
		finish(s, SSTV_CUT, none ? 0 : s->now.rows);
	}
}

// Every 0.5 ms of a picture
static void track(sstv_rx_t *s)
{
	const mode_t_ *m = &modes[s->now.mode];
	uint16_t part;
	if (!s->edge_done) {	// the code's end and the first pulse are one tone: its end is where half of 5 ms are left
		if (s->t < s->edge + 64u)
			return;
		s->edge_done = true;
		uint32_t top = 0, was = 0, v;
		int32_t at = -1;
		for (int8_t back = 30; back >= 0; back--) {
			v = root64(pulse(s, 10, (uint8_t)back, &part));
			if (v >= top && part >= 80u) {
				top = v;
				at = -1;
			} else if (at < 0 && top != 0 && v < top / 2u) {	// between the value before and this one, 1/256
				uint32_t f = was > v ? (was - top / 2u) * 256u / (was - v) : 0;
				at = (int32_t)(s->t * 256u - ((uint32_t)back + 1u) * 1024u + f * 4u) - 5 * 1024;
			}
			was = v;
		}
		int32_t off = at - (int32_t)(s->edge * 256u);
		if (at >= 0 && off > -40 * 256 && off < 40 * 256)
			clock_fit(s, (int64_t)off * 256);
		if (m->base == 0) {		// it was the first line's
			line_heard(s, at >= 0);
		}
		return;
	}
	uint8_t n = sync_n(s->now.mode);
	uint32_t wide = s->good < 3u ? 48u : 28u;
	uint32_t due = (uint32_t)((s->trk_base + q16(s, m->sync)) >> 16);
	if (s->t + wide < due)
		return;
	uint64_t v = pulse(s, n, 0, &part);
	if (!s->search) {
		s->search = true;
		s->best_v = 0;
		s->best_after_due = false;
		s->before_v = 0;
	}
	uint32_t r = root64(v);
	if (s->best_after_due) {
		s->best_after = r;
		s->best_after_due = false;
	}
	if (v > s->best_v && part >= 80u) {
		s->best_v = v;
		s->best_part = part;
		s->best_t = s->t;
		s->best_before = s->before_v;
		s->best_after_due = true;
	}
	s->before_v = r;
	if (s->t < due + wide)
		return;
	s->search = false;
	bool good = sure(s, s->best_v != 0 ? s->best_part : 0);
	if (good) {
		// The three values around the top of a triangle whose sides are as long as the pulse
		int32_t top = (int32_t)root64(s->best_v), a = (int32_t)s->best_before, b = (int32_t)s->best_after;
		int32_t low = a < b ? a : b, f = top > low ? (b - a) * 128 / (top - low) : 0;	// 1/256 of 4 samples
		// The 1500 Hz after the pulse are near enough to pull the top 1.5 samples later; Martin has them before it too
		int32_t pull = s->now.mode == SSTV_MARTIN1 || s->now.mode == SSTV_MARTIN2 ? 1 << 15 : 3 << 15;
		int64_t at = ((int64_t)s->best_t << 16) + (int64_t)limit(f, 128) * 1024 - pull;
		clock_fit(s, at - (s->trk_base + q16(s, m->sync)));
	}
	line_heard(s, good);
}

// No picture: three pulses of 20 ms that are a PD format's line apart are a picture whose start wasn't heard
static void late_entry(sstv_rx_t *s)
{
	static const uint8_t pd[] = { SSTV_PD120, SSTV_PD180, SSTV_PD90 };
	uint16_t part;
	uint64_t v = pulse(s, SSTV_SYNC_MAX, 0, &part);
	if (part >= 115u && v > s->peak_v) {
		s->peak_v = v;
		s->peak_t = s->t;
		return;
	}
	if (s->peak_v == 0 || s->t - s->peak_t < 120u)
		return;
	s->peak_v = 0;
	uint32_t at = s->peak_t;
	for (uint8_t k = 0; k < sizeof pd; k++) {
		uint32_t line = modes[pd[k]].period / 125u;
		uint32_t one = 0, two = 0;
		for (uint8_t i = 0; i < s->peak_n; i++) {
			uint32_t ago = at - s->peaks[i];
			if (ago + 12u >= line && ago <= line + 12u)
				one = ago;
			if (ago + 16u >= 2u * line && ago <= 2u * line + 16u)
				two = ago;
		}
		if (one != 0 && two != 0 && two - 2u * one + 8u <= 16u) {
			uint32_t t = s->t;
			begin(s, pd[k], SSTV_LATE);
			s->t = t - at + 1000u;		// this pulse ended at 1000
			s->edge_done = true;
			s->good = 3;
			s->period = two << 15;
			s->trk_base = ((int64_t)1000 << 16) - q16(s, modes[pd[k]].sync) + s->period;
			return;
		}
	}
	if (s->peak_n == sizeof s->peaks / sizeof s->peaks[0]) {
		memmove(s->peaks, s->peaks + 1, sizeof s->peaks - sizeof s->peaks[0]);
		s->peak_n--;
	}
	s->peaks[s->peak_n++] = at;
}

// --- The code before a picture: 30 ms of 1200 Hz, seven bits (1100 Hz is 1, 1300 Hz 0) from the lowest, their parity, 1200 Hz,
// after a leader of 1900 Hz. Of the known codes the likeliest is taken, so weak bits do no harm ---
static uint8_t tone_at(const sstv_rx_t *s, uint8_t back, uint8_t k) { return s->tone[(uint8_t)(s->hop_at - 1u - back) % SSTV_HOPS][k]; }

static uint16_t code_score(const sstv_rx_t *s, uint8_t *mode)
{
	uint16_t stop = tone_at(s, 0, 1), start = tone_at(s, 108, 1), best = 0, most = 0;
	if (stop < 40u || start < 40u || s->leader[(uint8_t)(s->hop_at - 121u) % SSTV_HOPS] < 32u)
		return 0;
	uint8_t one[8], zero[8];
	for (uint8_t b = 0; b < 8u; b++) {
		uint8_t back = (uint8_t)(96u - 12u * b);
		one[b] = tone_at(s, back, 0);
		zero[b] = tone_at(s, back, 2);
		most = (uint16_t)(most + (one[b] > zero[b] ? one[b] : zero[b]));
	}
	for (uint8_t k = 0; k < SSTV_MODES; k++) {
		uint8_t code = modes[k].code, parity = 0;
		uint16_t sum = 0;
		for (uint8_t b = 0; b < 8u; b++) {
			uint8_t bit = b < 7u ? code >> b & 1u : parity;
			parity ^= bit;
			sum = (uint16_t)(sum + (bit ? one[b] : zero[b]));
		}
		if (sum > best) {
			best = sum;
			*mode = k;
		}
	}
	if (most < 8u * 70u)
		return 0;
	if (best + most / 10u < most)
		*mode = SSTV_MODES;	// another format's
	return (uint16_t)(most + stop + start);	// the tones alone say where the code is, not whose it is
}

// Every 2.5 ms
static void code_hop(sstv_rx_t *s)
{
	uint8_t p = s->part_at, f[4], mode = 0;
	uint32_t e = 0;
	s->part_e[p] = (uint16_t)(s->hop_e >> 12 > 65535u ? 65535u : s->hop_e >> 12);
	for (uint8_t i = 0; i < 12u; i++)
		e += s->part_e[i];
	for (uint8_t k = 0; k < 4u; k++) {
		int32_t re = 0, im = 0;
		s->part_re[k][p] = (int16_t)(s->hop_re[k] >> 16);
		s->part_im[k][p] = (int16_t)(s->hop_im[k] >> 16);
		for (uint8_t i = 0; i < 12u; i++) {
			re += s->part_re[k][i];
			im += s->part_im[k][i];
		}
		re >>= 3;
		im >>= 3;
		uint32_t v = e < 8u ? 0 : (uint32_t)(re * re + im * im) / ((e * 15u >> 3) + 1u);
		f[k] = (uint8_t)(v > 255u ? 255u : v);
		s->hop_re[k] = s->hop_im[k] = 0;
	}
	s->hop_e = 0;
	// The leader: how many of the last 96 were 1900 Hz
	uint32_t is = f[3] >= 64u ? 1u : 0u;
	s->lead = (uint8_t)(s->lead + is - (s->lead_bits[2] >> 31));
	s->lead_bits[2] = s->lead_bits[2] << 1 | s->lead_bits[1] >> 31;
	s->lead_bits[1] = s->lead_bits[1] << 1 | s->lead_bits[0] >> 31;
	s->lead_bits[0] = s->lead_bits[0] << 1 | is;
	memcpy(s->tone[s->hop_at % SSTV_HOPS], f, 3);
	s->leader[s->hop_at % SSTV_HOPS] = s->lead;
	s->hop_at++;
	s->part_at = (uint8_t)((s->part_at + 1u) % 12u);
	uint16_t score = s->on && s->t < 1000u + SSTV_RATE / 4u ? 0 : code_score(s, &mode);	// (not the same one twice)
	if (s->code_age >= 3u) {	// judged: the next one begins once this one's tones are gone
		if (score == 0)
			s->code_best = s->code_age = 0;
	} else if (score > s->code_best) {
		s->code_best = score;
		s->code = mode;
		s->code_t = s->t;
		s->code_age = 0;
	} else if (s->code_best != 0 && ++s->code_age == 3u) {
		uint32_t t = s->t, at = s->code_t;
		mode = s->code;
		if (mode >= SSTV_MODES)
			return;
		begin(s, mode, 0);
		s->t = t - at + 1000u;		// the code ended at 1000
		s->edge = 1000u + modes[mode].sync / 125u;
		s->trk_base = ((int64_t)1000 << 16) + q16(s, modes[mode].base);
	}
}

void sstv_rx_feed(sstv_rx_t *s, const int16_t *pcm, uint16_t n)
{
	for (; n != 0; n--) {
		// The filter
		int32_t x = *pcm++ - (s->under >> 6);
		s->under += x;		// a carrier off its frequency puts a steady value under the sound, a subaudible tone a slow one
		x = limit(x, 32767);
		s->all_sum += (uint32_t)(x * x) >> 8;
		if (s->clipping)
			x = limit(x, (int32_t)(s->level * 3u / 2u));	// a weak signal's crackles are far louder than its tones
		s->in[s->in_at] = s->in[s->in_at + SSTV_TAPS] = (int16_t)x;
		s->in_at = (uint8_t)((s->in_at + 1u) % SSTV_TAPS);
		const int16_t *h = s->in + s->in_at;	// the oldest first
		int32_t re = h[12] * fir_re[12], im = 0;
		for (uint8_t i = 0; i < 12u; i++) {
			int32_t a = h[24u - i], b = h[i];	// (the newest is the first tap's)
			re += (a + b) * fir_re[i];
			im += (a - b) * fir_im[i];
		}
		sstv_iq_t z = { (int16_t)limit(re >> s->shift, 4095), (int16_t)limit(im >> s->shift, 4095) };
		s->block_sum += (uint32_t)(z.re * z.re + z.im * z.im) >> 4;
		if (++s->block_n == 40u) {	// kept between 1024 and 2300
			uint32_t is = root64(s->block_sum / 40u * 16u) * 2u << s->shift >> 14;
			s->level = (uint16_t)(s->level == 0 ? is : is > s->level ? s->level + (is - s->level + 7u) / 8u : s->level - (s->level - is) / 8u);
			// Only where the tones are most of the sound: clipped, another tone's harmonics would be among them
			s->all += (int32_t)(s->all_sum / 40u - s->all) / 8;
			s->clipping = s->all < (uint32_t)(s->level * s->level >> 8) * 3u / 2u;
			s->all_sum = 0;
			if (s->block_sum > 40u * (2300u * 2300u / 16u) && s->shift < 18u)
				s->shift++;
			else if (s->block_sum < 40u * (1024u * 1024u / 16u) && s->shift > 6u)
				s->shift--;
			s->block_n = 0;
			s->block_sum = 0;
		}
		s->t++;
		// The code's four tones
		static const uint8_t step[4] = { 11, 12, 13, 19 };
		for (uint8_t k = 0; k < 4u; k++) {
			uint32_t p = (uint32_t)s->osc * step[k];
			s->hop_re[k] += z.re * cos80(p);
			s->hop_im[k] -= z.re * sin80(p);
		}
		s->hop_e += (uint32_t)(z.re * z.re);
		// The pulses' tone, 1200 Hz made still
		uint32_t p = (uint32_t)s->osc * 12u;
		s->sum_re += (z.re * cos80(p) + z.im * sin80(p)) >> 2;
		s->sum_im += (z.im * cos80(p) - z.re * sin80(p)) >> 2;
		s->osc = (uint8_t)((s->osc + 1u) % 80u);
		sstv_iq_t old = s->late[s->late_at];
		s->late[s->late_at] = z;
		s->late_at = (uint8_t)((s->late_at + 1u) % SSTV_DELAY);
		if (s->on)
			points(s, old);
		s->last = old;
		if (++s->sum_n == 4u) {
			s->sync[s->sync_at] = (sstv_iq_t){ (int16_t)(s->sum_re >> 14), (int16_t)(s->sum_im >> 14) };
			s->sync_at = (uint8_t)((s->sync_at + 1u) % SSTV_SYNC_MAX);
			s->sum_n = 0;
			s->sum_re = s->sum_im = 0;
			if (s->on)
				track(s);
			else
				late_entry(s);
		}
		if (++s->hop_n == 20u) {
			s->hop_n = 0;
			code_hop(s);
		}
	}
}

const uint8_t *sstv_rx_pair(const sstv_rx_t *s, uint8_t *serial, uint16_t *row)
{
	uint8_t at = s->tail % SSTV_QUEUE;
	if (s->tail == s->head)
		return NULL;
	*serial = s->q_serial[at];
	*row = (uint16_t)(2u * s->q_row[at]);
	return s->q[at];
}

void sstv_rx_taken(sstv_rx_t *s) { s->tail++; }
