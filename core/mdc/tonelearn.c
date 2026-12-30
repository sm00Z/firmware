// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "tonelearn.h"

#if !defined(CONFIG_TONE_LEARN) || CONFIG_TONE_LEARN	// the firmware passes the switch; host tests take it on

#include <string.h>
#include "firetone.h"

#define TOL_PERMILLE	15u	// firetone.c's
#define GAP_BLOCKS	2u	// blocks without the tone it survives, as the fire tones' decoder does

static bool near(uint32_t got, uint32_t want)
{
	uint32_t d = got > want ? got - want : want - got;
	return want != 0 && d * 1000u <= want * TOL_PERMILLE;
}

static uint16_t pitch(const tonelearn_seg_t *s) { return (uint16_t)((s->sum + s->n / 2u) / s->n); }

static void told(tonelearn_t *t, const tonelearn_seg_t *a, const tonelearn_seg_t *b)
{
	if (t->ready || a->n > TONELEARN_LONGEST || (b != NULL && b->n > TONELEARN_LONGEST)) {
		return;
	}
	t->page.a_dhz = pitch(a);
	t->page.a_ds = (uint8_t)a->n;
	t->page.b_dhz = b != NULL ? pitch(b) : 0;
	t->page.b_ds = b != NULL ? (uint8_t)b->n : 0;
	t->ready = true;
}

// Two tones right after each other. How many of them are used up
static uint8_t pair(tonelearn_t *t, const tonelearn_seg_t *a, const tonelearn_seg_t *b)
{
	if (b->n >= TONELEARN_B_MIN) {
		told(t, a, b);
		return 2;
	}
	return 1;
}

// The tone being heard is over. last: nothing follows it
static void over(tonelearn_t *t, bool last)
{
	tonelearn_seg_t c = t->cur;
	memset(&t->cur, 0, sizeof t->cur);
	t->gap = 0;
	t->next_dhz = 0;
	if (c.n >= TONELEARN_SINGLE_MIN && t->segs == 0) {
		told(t, &c, NULL);	// too long for an A
	} else if (c.n >= TONELEARN_A_MIN) {
		if (t->segs == 2) {
			// The third in a row: much longer than the second, the second is its A and the first was ahead of the page
			uint8_t used = c.n * 2u > t->seg[1].n * 3u && t->seg[0].n < t->seg[1].n ? 1 : pair(t, &t->seg[0], &t->seg[1]);
			t->seg[0] = t->seg[1];
			t->segs = (uint8_t)(2u - used);
		}
		t->seg[t->segs++] = c;
	}
	if (last) {
		if (t->segs == 2) {
			(void)pair(t, &t->seg[0], &t->seg[1]);
		}
		t->segs = 0;
	}
}

void tonelearn_reset(tonelearn_t *t)
{
	memset(t, 0, sizeof *t);
}

void tonelearn_end(tonelearn_t *t)
{
	over(t, true);
}

void tonelearn_block(tonelearn_t *t, uint16_t dhz)
{
	tonelearn_seg_t *c = &t->cur;
	if (dhz == 0) {
		t->next_dhz = 0;
		if (c->n != 0 && ++t->gap > GAP_BLOCKS) {
			over(t, true);
		}
		return;
	}
	if (c->n != 0 && !near(dhz, pitch(c))) {
		if (!near(dhz, t->next_dhz)) {
			t->next_dhz = dhz;	// one block of it may be the change itself
			return;
		}
		uint16_t first = t->next_dhz;
		over(t, false);
		c->sum = first;
		c->n = 1;
	}
	t->next_dhz = 0;
	t->gap = 0;
	if (c->n <= TONELEARN_LONGEST) {
		c->sum += dhz;
		c->n++;
	}
}

bool tonelearn_digits(const char *s, tonelearn_page_t *out)
{
	static const char order[] = "0123456789ABCD*#";
	uint8_t code[4] = { 0 }, n = 0;
	for (; s[n] != '\0'; n++) {
		const char *at = strchr(order, s[n]);
		if (at == NULL || n >= FIRETONE_DTMF_MAX) {
			return false;
		}
		code[n / 2u] |= (uint8_t)((uint32_t)(at - order) << ((n & 1u) * 4u));
	}
	if (n < TONELEARN_DIGITS_MIN) {
		return false;
	}
	out->a_dhz = (uint16_t)(FIRETONE_DTMF_MARK | n);
	out->b_dhz = (uint16_t)(code[0] | (uint16_t)code[1] << 8);
	out->a_ds = code[2];
	out->b_ds = code[3];
	return true;
}

bool tonelearn_same(uint16_t a1, uint16_t b1, uint8_t la1, uint8_t lb1, uint16_t a2, uint16_t b2, uint8_t la2, uint8_t lb2)
{
	if (a1 >= FIRETONE_DTMF_MARK || a2 >= FIRETONE_DTMF_MARK) {
		return a1 == a2 && b1 == b2 && la1 == la2 && lb1 == lb2;
	}
	return near(a1, a2) && (b1 == 0) == (b2 == 0) && (b1 == 0 || near(b1, b2));
}

#endif
