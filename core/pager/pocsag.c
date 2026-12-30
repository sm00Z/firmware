// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Copyright (c) 2026 lyra XE1POC (the receiver this one grew from: DM32-nxdn-p25, experimental/data-rx/data_rx.h, MIT)
// Pager messages: pocsag.h, docs/spec/pagers.md
#include "pocsag.h"
#include <string.h>

#define SYNC	0x7CD215D8u
#define IDLE	0x7A89C197u
#define POLY	0x769u		// the BCH code's generator, x^10 + x^9 + x^8 + x^6 + x^5 + x^3 + 1
#define LANES	3u
#define NO_DATA	0x80000000u	// a word past repair

static const uint16_t bps[LANES] = { 512, 1200, 2400 };

typedef struct {	// a page in the log; its text follows
	uint32_t address, at_ms;
	uint8_t function : 2, lane : 2;
	uint8_t own, times, len;
} head_t;

static uint8_t ones(uint32_t v)
{
	uint8_t n = 0;
	for (; v != 0; v &= v - 1u) {
		n++;
	}
	return n;
}

static uint16_t next_syndrome(uint16_t s)
{
	return (uint16_t)((s & 0x200u) ? ((unsigned)s << 1 ^ POLY) & 0x3FFu : (unsigned)s << 1);
}

int pocsag_repair(uint32_t *word)
{
	uint16_t syn = 0;
	for (int i = 31; i >= 1; i--) {
		syn = (uint16_t)(next_syndrome(syn) ^ ((*word >> i) & 1u));
	}
	bool odd = ones(*word) & 1u;
	if (syn == 0) {
		*word ^= odd;		// the parity bit alone
		return odd;
	}
	uint16_t a = 1;			// what a wrong bit i leaves
	for (unsigned i = 1; i < 32u; i++, a = next_syndrome(a)) {
		if (a == syn) {
			*word ^= (1u << i) | !odd;
			return odd ? 1 : 2;
		}
		uint16_t b = 1;
		for (unsigned j = 1; !odd && j < i; j++, b = next_syndrome(b)) {
			if ((a ^ b) == syn) {
				*word ^= (1u << i) | (1u << j);
				return 2;
			}
		}
	}
	return -1;
}

void pocsag_init(pocsag_t *p)
{
	memset(p, 0, sizeof *p);
}

// --- The text ---

// The page's words read as characters of width bits, lowest first. Returns the length; *odd: the characters that a
// message of this kind doesn't have
static uint8_t read_text(const pocsag_t *p, unsigned width, char *out, uint8_t *odd)
{
	uint8_t len = 0, end = 0, bits = 0, v = 0;
	bool lost = false;
	*odd = 0;
	for (unsigned i = 0; i < p->n; i++) {
		for (int b = 19; b >= 0; b--) {
			lost = lost || (p->data[i] & NO_DATA);
			v |= (uint8_t)(((p->data[i] >> b) & 1u) << bits);
			if (++bits < width) {
				continue;
			}
			char c;
			if (lost) {
				c = '?';
			} else if (width == 4) {
				c = "0123456789*U -)("[v];
				*odd += c == '*' || c == 'U' || c == ')' || c == '(';
			} else {
				c = v >= 32 && v < 127 ? (char)v : ' ';
				*odd += v < 32 && v != 0 && v != 3 && v != 4 && v != 10 && v != 13;
			}
			if (len < POCSAG_TEXT_MAX) {
				out[len++] = c;
				end = c != ' ' ? len : end;	// spaces at the end only fill the word
			}
			bits = v = 0;
			lost = false;
		}
	}
	out[end] = '\0';
	return end;
}

// Function A means numbers and the others text, by custom, and some networks do otherwise: the other reading is taken
// where this one makes no sense and that one does
static uint8_t page_text(const pocsag_t *p, char *out)
{
	uint8_t odd7, odd4, len7 = read_text(p, 7, out, &odd7), len4 = read_text(p, 4, out, &odd4);
	bool text = p->function != 0 ? !(odd7 > len7 / 8u && odd4 == 0) : odd7 == 0 && len7 >= 4u && odd4 > len4 / 4u;
	return text ? read_text(p, 7, out, &odd7) : len4;
}

// --- The latest pages ---

static void drop(pocsag_t *p, uint16_t at)
{
	head_t h;
	memcpy(&h, &p->log[at], sizeof h);
	uint16_t size = (uint16_t)(sizeof h + h.len);
	memmove(&p->log[at], &p->log[at + size], (size_t)(p->used - at - size));
	p->used = (uint16_t)(p->used - size);
}

void pocsag_own(pocsag_t *p, const uint32_t *address, uint8_t n)
{
	p->own_n = n < POCSAG_OWN ? n : POCSAG_OWN;
	memcpy(p->own, address, p->own_n * sizeof p->own[0]);
}

static uint8_t own(const pocsag_t *p, uint32_t address)
{
	for (uint8_t i = 0; i < p->own_n; i++) {
		if (p->own[i] == address) {
			return (uint8_t)(i + 1u);
		}
	}
	return 0;
}

void pocsag_only(pocsag_t *p, bool only)
{
	p->only = only;
	p->writing = 1;
	for (uint16_t at = 0; only && at < p->used;) {
		if (p->log[at + offsetof(head_t, own)] == 0) {
			drop(p, at);
			p->changes++;
		} else {
			at = (uint16_t)(at + sizeof(head_t) + p->log[at + offsetof(head_t, len)]);
		}
	}
	p->writing = 0;
}

static bool page_end(pocsag_t *p)
{
	if (!p->paging) {
		return false;
	}
	p->paging = false;
	uint8_t who = own(p, p->address);
	if (p->only && who == 0) {
		return false;
	}
	if (p->fixes > 1u + p->n) {
		return false;	// noise passes for words with two bits repaired in each
	}
	char text[POCSAG_TEXT_MAX + 1u];
	head_t h = { .address = p->address, .at_ms = p->now_ms, .function = p->function & 3u, .lane = (p->lock - 1u) & 3u, .own = who,
		     .times = 1, .len = page_text(p, text) };
	bool again = false;
	p->writing = 1;
	for (uint16_t at = 0; at < p->used;) {	// the same page again: one line, moved to the front
		head_t old;
		memcpy(&old, &p->log[at], sizeof old);
		if (old.address == h.address && old.function == h.function && old.len == h.len &&
		    memcmp(&p->log[at + sizeof old], text, h.len) == 0) {
			h.times = (uint8_t)(old.times < 99u ? old.times + 1u : 99u);
			again = h.at_ms - old.at_ms < POCSAG_AGAIN_MS;
			drop(p, at);
			break;
		}
		at = (uint16_t)(at + sizeof old + old.len);
	}
	while (p->used + sizeof h + h.len > sizeof p->log) {
		drop(p, 0);
	}
	memcpy(&p->log[p->used], &h, sizeof h);
	memcpy(&p->log[p->used + sizeof h], text, h.len);
	p->used = (uint16_t)(p->used + sizeof h + h.len);
	p->changes++;
	p->writing = 0;
	p->called = p->called || (who != 0 && !again);
	return true;
}

bool pocsag_called(pocsag_t *p)
{
	bool called = p->called;
	p->called = false;
	return called;
}

uint16_t pocsag_count(const pocsag_t *p)
{
	uint16_t n = 0, used = p->used;
	for (size_t at = 0; at + sizeof(head_t) <= used && used <= sizeof p->log; n++) {
		at += sizeof(head_t) + p->log[at + offsetof(head_t, len)];
	}
	return n;
}

bool pocsag_page(const pocsag_t *p, uint16_t i, pocsag_page_t *out)
{
	uint32_t changes = p->changes;
	uint16_t n = pocsag_count(p), used = p->used;
	if (p->writing || i >= n || used > sizeof p->log) {
		return false;
	}
	head_t h;
	size_t at = 0;
	for (uint16_t k = (uint16_t)(n - 1u - i);; k--) {
		if (at + sizeof h > used) {
			return false;
		}
		memcpy(&h, &p->log[at], sizeof h);
		if (k == 0) {
			break;
		}
		at += sizeof h + h.len;
	}
	if (h.len > POCSAG_TEXT_MAX || h.lane >= LANES || at + sizeof h + h.len > sizeof p->log) {
		return false;
	}
	*out = (pocsag_page_t){ .address = h.address, .at_ms = h.at_ms, .bps = bps[h.lane], .function = h.function,
				.times = h.times, .len = h.len, .own = h.own };
	memcpy(out->text, &p->log[at + sizeof h], h.len);
	return !p->writing && changes == p->changes;
}

uint8_t pocsag_last(const pocsag_t *p, uint8_t own, char *out, size_t size)
{
	uint32_t changes = p->changes;
	uint16_t used = p->used;
	uint8_t which = 0;
	head_t h;
	if (out != NULL)
		out[0] = '\0';
	for (size_t at = 0; !p->writing && at + sizeof h <= used && used <= sizeof p->log; at += sizeof h + h.len) {
		memcpy(&h, &p->log[at], sizeof h);
		if (h.own == 0 || (own != 0 && h.own != own) || at + sizeof h + h.len > used)
			continue;
		which = h.own;
		if (out != NULL) {
			size_t n = h.len < size ? h.len : size - 1u;
			memcpy(out, &p->log[at + sizeof h], n);
			out[n] = '\0';
		}
	}
	return p->writing || changes != p->changes ? 0 : which;
}

// --- The words ---

static bool take_word(pocsag_t *p, uint32_t w)
{
	if (p->slot == 16) {
		p->slot = 0;
		if (ones(w ^ SYNC) <= 4u) {	// at its known place a worn sync word will do
			return false;
		}
		bool changed = page_end(p);	// the transmission is over
		p->lock = 0;
		return changed;
	}
	uint8_t slot = p->slot++;
	int fixed = pocsag_repair(&w);
	if (fixed < 0) {
		// A hole in the page, unless too much is gone
		if (p->paging && (++p->lost > 2u || p->n == POCSAG_WORDS)) {
			return page_end(p);
		}
		if (p->paging) {
			p->data[p->n++] = NO_DATA;
		}
		return false;
	}
	if (w >> 31) {
		if (p->paging && p->n < POCSAG_WORDS) {
			p->data[p->n++] = (w >> 11) & 0xFFFFFu;
			p->fixes = (uint8_t)(p->fixes + fixed);
			p->lost = 0;
		}
		return false;
	}
	while (p->paging && p->n != 0 && (p->data[p->n - 1u] & NO_DATA)) {
		p->n--;		// holes at the end are not the page's
	}
	bool changed = page_end(p);
	if (w != IDLE && fixed < 2) {
		p->address = ((w >> 13) << 3) + slot / 2u;
		p->function = (uint8_t)((w >> 11) & 3u);
		p->n = p->lost = 0;
		p->fixes = (uint8_t)fixed;
		p->paging = true;
	}
	return changed;
}

bool pocsag_feed(pocsag_t *p, const int16_t *pcm, size_t n, uint32_t now_ms)
{
	bool changed = false;
	p->now_ms = now_ms;
	for (size_t k = 0; k < n; k++) {
		// The middle: the average while the bits alternate. Not in a page, which isn't half ones: there it is told by
		// each bit, so it follows a path that lets a long run of one level sag (below)
		int32_t x = pcm[k] - (p->dc >> 12);
		p->dc += p->lock ? 0 : x * 8;
		for (uint8_t i = 0; i < LANES; i++) {
			pocsag_lane_t *l = &p->lane[i];
			int32_t rate = bps[i], phase = l->phase;
			if (p->lock != 0 && p->lock != i + 1u) {
				continue;
			}
			l->sum += x;
			bool first = phase < 4000;
			phase += rate;
			if (first && phase >= 4000) {
				l->half = l->sum;
			}
			if (phase >= 8000) {
				bool one = l->sum > 0;
				if (one != (l->word & 1u)) {
					l->size += ((l->sum < 0 ? -l->sum : l->sum) - l->size) / (p->lock ? 16 : 4);
					// Half a bit before the change and half a bit after make nothing when the clock is right
					int32_t size = l->sum >> 8, off = l->before + l->half;
					if (size != 0) {
						off = off / size * (p->lock ? 1 : 4);	// 256: half a bit, as far as it can be
						int32_t most = p->lock ? 125 : 1000;
						phase += off > most ? most : off < -most ? -most : off;
					}
				}
				if (p->lock) {
					p->dc += ((l->sum - (one ? l->size : -l->size)) >> 3) * 512;	// at 512 bit/s a quarter of the way
				}
				phase -= 8000;
				l->before = l->sum - l->half;
				l->word = l->word << 1 | one;
				l->sum = 0;
				if (p->lock == 0) {
					uint32_t d = l->word ^ SYNC;
					uint8_t wrong = ones(d);
					if (wrong <= 1u || wrong >= 31u) {
						p->inverted = wrong > 1u;
						p->lock = (uint8_t)(i + 1u);
						p->bits = p->slot = 0;
						p->paging = false;
					}
				} else if (++p->bits == 32) {
					p->bits = 0;
					changed |= take_word(p, p->inverted ? ~l->word : l->word);
				}
			}
			l->phase = (int16_t)phase;
		}
	}
	return changed;
}
