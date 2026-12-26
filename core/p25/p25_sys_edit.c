// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 sm00Z (changes)
// sm00Z: P25 trunked systems, their control channels and talk group policy edited in the codeplug's settings area
// (p25_sys_edit.h). The records are the CPS's (docs/spec/p25-codeplug.md 3, channel-modes.md 7): a system record at
// 0x0100 + n, its control channels as entries of class 0 (with the control flag) and the compact hunt list (class
// 129), its talk group policy as entries of class 128, all in the system entries 0x0200-0x02FF. Each edit reads what
// is stored and writes one batch (codeplug_kv_write), so it is all or nothing
#include <string.h>
#include "p25/p25_sys_edit.h"
#include "codeplug/codeplug_kv.h"
#include "codeplug/codeplug_records.h"
#include "codeplug/codeplug_tag.h"
#include "p25/p25_codeplug.h"

#if CONFIG_P25_TRUNK

#define TR_TYPE		3u	// the P25 trunked system type (p25-codeplug.md table)
#define TR_BLOCK	10u	// the type's block as this writer makes it
#define TR_HUNT_PER	15u	// control channels in one hunt entry (60 octets)
#define TR_POL_PER	21u	// talk groups in one policy entry (63 octets)
#define TR_ENTRY_MAX	(CODEPLUG_SYS_ENTRY_HDR + 64u)

// Each read is one walk of the settings area (codeplug_kv_begin/next), so a screen that lists ten systems reads the
// area a couple of times, not once an entry: a walk per entry (codeplug_sys_entry_next) made the Systems page take
// some 135 000 flash reads with a full state's codeplug, which held the UI task long enough for the watchdog

// A control channel where it is stored: the entry, its class, the offset of its RX Hz in the body, the frequency
typedef struct {
	uint16_t entry;
	uint8_t cls;
	uint8_t off;
	uint32_t hz;
} tr_ctl_t;

static uint32_t tr_rd32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t tr_order(const tr_ctl_t *x)
{
	return (x->cls == CODEPLUG_ENTRY_CHANNEL ? 0u : 1u) << 24 | (uint32_t)x->entry << 8 | x->off;
}

// Entry e's control channels (its value v, len bytes) from number *skip on into out: how many
static uint8_t tr_ctl_of(uint16_t e, const uint8_t *v, int len, uint16_t *skip, tr_ctl_t *out, uint8_t max)
{
	uint8_t n = 0;
	int blen = (len < (int)TR_ENTRY_MAX ? len : (int)TR_ENTRY_MAX) - (int)CODEPLUG_SYS_ENTRY_HDR;
	bool hunt = v[1] == P25_CP_ENTRY_HUNT;
	if (!hunt && (v[1] != CODEPLUG_ENTRY_CHANNEL || (v[3] & CODEPLUG_ENTRY_CONTROL) == 0 || blen < 6))
		return 0;
	for (int o = hunt ? 0 : 2; o + 4 <= blen && n < max; o += 4) {
		uint32_t f = tr_rd32(&v[CODEPLUG_SYS_ENTRY_HDR + o]);
		if (!hunt || f != 0) {
			if (*skip != 0)
				(*skip)--;
			else
				out[n++] = (tr_ctl_t){ e, v[1], (uint8_t)o, f };
		}
		if (!hunt)
			break;
	}
	return n;
}

// sys's control channels one after the other, in the hunt order the follower uses (p25_trunk_load), until fn returns
// false: the control channel entries by entry number, then the hunt list entries by entry number, each in its order. A
// store gives a system's entries in that order; a settings area doesn't, so there the whole list (TR_AREA_CTL at most)
// goes to all first
#define TR_AREA_CTL	32u
typedef bool (*tr_ctl_fn)(const tr_ctl_t *x, void *ctx);
static void tr_ctl_each(uint8_t sys, tr_ctl_t *all, tr_ctl_fn fn, void *ctx)
{
	uint8_t v[TR_ENTRY_MAX], n = 0;
	codeplug_kv_system_t w;
	tr_ctl_t x;
	uint16_t e, skip;
	int len;
	codeplug_kv_system_begin(&w, sys);
	if (w.store) {
		for (uint8_t pass = 0; pass < 2; pass++) {
			codeplug_kv_system_begin(&w, sys);
			while ((len = codeplug_kv_system_next(&w, &e, v, sizeof v)) >= 0) {
				if (len < (int)CODEPLUG_SYS_ENTRY_HDR || (v[1] == P25_CP_ENTRY_HUNT) != (pass == 1))
					continue;
				for (uint16_t k = 0; skip = k, tr_ctl_of(e, v, len, &skip, &x, 1) != 0; k++)
					if (!fn(&x, ctx))
						return;
			}
		}
		return;
	}
	skip = 0;
	while (n < TR_AREA_CTL && (len = codeplug_kv_system_next(&w, &e, v, sizeof v)) >= 0)
		if (len >= (int)CODEPLUG_SYS_ENTRY_HDR)
			n = (uint8_t)(n + tr_ctl_of(e, v, len, &skip, &all[n], (uint8_t)(TR_AREA_CTL - n)));
	for (uint8_t i = 1; i < n; i++) {
		x = all[i];
		int j = i - 1;
		while (j >= 0 && tr_order(&all[j]) > tr_order(&x)) {
			all[j + 1] = all[j];
			j--;
		}
		all[j + 1] = x;
	}
	for (uint8_t i = 0; i < n && fn(&all[i], ctx); i++) {
	}
}

// Control channel number skip, if there is one
typedef struct {
	uint16_t skip;
	bool found;
	tr_ctl_t x;
} tr_nth_t;

static bool tr_nth_fn(const tr_ctl_t *x, void *ctx)
{
	tr_nth_t *f = ctx;
	if (f->skip-- != 0)
		return true;
	f->x = *x;
	f->found = true;
	return false;
}

static bool tr_ctl_nth(uint8_t sys, tr_ctl_t *all, uint16_t n, tr_ctl_t *out)
{
	tr_nth_t f = { .skip = n };
	tr_ctl_each(sys, all, tr_nth_fn, &f);
	*out = f.x;
	return f.found;
}

uint8_t p25_sys_numbers(uint8_t *num, uint8_t max)
{
	uint8_t have[32], type, n = 0;
	codeplug_kv_cursor_t c;
	uint16_t key;
	int len;
	memset(have, 0, sizeof have);
	codeplug_kv_begin(&c, CODEPLUG_KEY_SYSTEM, (uint16_t)(CODEPLUG_KEY_SYSTEM + 0xFEu));
	while ((len = codeplug_kv_next(&c, &key, &type, 1)) >= 0)
		if (len >= (int)CODEPLUG_SYS_HDR && type == TR_TYPE)
			have[(key & 0xFFu) >> 3] |= (uint8_t)(1u << (key & 7u));
	for (unsigned k = 0; k < 0xFFu && n < max; k++)
		if (have[k >> 3] & (1u << (k & 7u)))
			num[n++] = (uint8_t)k;
	return n;
}

void p25_sys_info(p25_sys_info_t *io, uint8_t n)
{
	uint8_t e[TR_ENTRY_MAX];
	tr_ctl_t x[TR_HUNT_PER + 1u];
	codeplug_kv_system_t w;
	codeplug_kv_cursor_t c;
	uint16_t en, none = 0;
	int len;
	for (uint8_t i = 0; i < n; i++) {
		p25_sys_info_t *s = &io[i];
		len = codeplug_kv_get((uint16_t)(CODEPLUG_KEY_SYSTEM + s->num), e, CODEPLUG_SYS_HDR + 10u);
		*s = (p25_sys_info_t){ .num = s->num };
		if (len < (int)CODEPLUG_SYS_HDR)
			continue;
		for (unsigned k = 0; k < CODEPLUG_NAME_LEN && e[12 + k] != 0 && e[12 + k] != 0xFF; k++)
			s->name[k] = (char)e[12 + k];
		s->hold_s = len >= (int)(CODEPLUG_SYS_HDR + 9u) ? e[CODEPLUG_SYS_HDR + 8u] : 0;
	}
	// Their control channels counted: in a store each system's own entries, in a settings area one walk for all
	codeplug_kv_system_begin(&w, 0);
	for (uint8_t i = 0; w.store && i < n; i++) {
		uint16_t ctl = 0;
		codeplug_kv_system_begin(&w, io[i].num);
		while ((len = codeplug_kv_system_next(&w, &en, e, sizeof e)) >= 0)
			if (len >= (int)CODEPLUG_SYS_ENTRY_HDR)
				ctl = (uint16_t)(ctl + tr_ctl_of(en, e, len, &none, x, TR_HUNT_PER + 1u));
		io[i].nctl = (uint8_t)(ctl < P25_SYS_CTL_MAX ? ctl : P25_SYS_CTL_MAX);
	}
	if (w.store)
		return;
	codeplug_kv_begin(&c, CODEPLUG_KEY_SYS_CHAN, (uint16_t)(CODEPLUG_KEY_SYS_CHAN + 0xFFu));
	while ((len = codeplug_kv_next(&c, &en, e, sizeof e)) >= 0) {
		for (uint8_t i = 0; len >= (int)CODEPLUG_SYS_ENTRY_HDR && i < n; i++) {
			if (io[i].num != e[0])
				continue;
			int ctl = io[i].nctl + tr_ctl_of(0, e, len, &none, x, TR_HUNT_PER + 1u);
			io[i].nctl = (uint8_t)(ctl < (int)TR_AREA_CTL ? ctl : (int)TR_AREA_CTL);
		}
	}
}

// The edits' list of a settings area's control channels: theirs alone (the storage task's), apart from the UI's reads
static tr_ctl_t loc[TR_AREA_CTL];

typedef struct {
	uint32_t *hz;
	uint8_t skip, n, max;
} tr_hz_t;

static bool tr_hz_fn(const tr_ctl_t *x, void *ctx)
{
	tr_hz_t *f = ctx;
	if (f->skip != 0)
		f->skip--;
	else
		f->hz[f->n++] = x->hz;
	return f->n < f->max;
}

uint8_t p25_sys_ctl(uint8_t sys, uint32_t *hz, uint8_t from, uint8_t max)
{
	static tr_ctl_t all[TR_AREA_CTL];	// the UI task's
	tr_hz_t f = { .hz = hz, .skip = from, .max = max };
	if (max != 0)
		tr_ctl_each(sys, all, tr_hz_fn, &f);
	return f.n;
}

uint32_t p25_sys_first_ctl(uint8_t sys)
{
	tr_ctl_t x;
	return tr_ctl_nth(sys, loc, 0, &x) ? x.hz : 0;
}

uint16_t p25_sys_prios(uint8_t sys, p25_prio_item_t *out, uint16_t max)
{
	uint8_t v[TR_ENTRY_MAX];
	codeplug_kv_system_t w;
	uint16_t e, n = 0;
	int len;
	codeplug_kv_system_begin(&w, sys);
	while (n < max && (len = codeplug_kv_system_next(&w, &e, v, sizeof v)) >= 0) {
		if (len < (int)CODEPLUG_SYS_ENTRY_HDR || v[1] != P25_CP_ENTRY_POLICY)
			continue;
		int blen = (len < (int)sizeof v ? len : (int)sizeof v) - (int)CODEPLUG_SYS_ENTRY_HDR;
		const uint8_t *body = &v[CODEPLUG_SYS_ENTRY_HDR];
		for (int o = 0; o + 3 <= blen && n < max; o += 3) {
			uint16_t tg = (uint16_t)(body[o] | body[o + 1] << 8);
			uint8_t f = body[o + 2] & (P25_POLICY_PRIO | P25_POLICY_LOCKOUT);
			if (tg == 0 || f == 0)
				continue;
			bool dup = false;
			for (uint16_t q = 0; q < n && !dup; q++)
				dup = out[q].tg == tg;
			if (!dup)
				out[n++] = (p25_prio_item_t){ tg, f };
		}
	}
	return n;
}

uint8_t p25_sys_prio_any(uint16_t tg)
{
	uint8_t v[TR_ENTRY_MAX], best = 0;
	static uint8_t num[64];		// one task's
	uint8_t n = p25_sys_numbers(num, sizeof num);
	for (uint8_t s = 0; s < n && best != 1u; s++) {
		codeplug_kv_system_t w;
		uint16_t e;
		int len;
		codeplug_kv_system_begin(&w, num[s]);
		while ((len = codeplug_kv_system_next(&w, &e, v, sizeof v)) >= 0) {
			if (len < (int)CODEPLUG_SYS_ENTRY_HDR || v[1] != P25_CP_ENTRY_POLICY)
				continue;
			if (len > (int)sizeof v)
				len = sizeof v;
			for (int o = CODEPLUG_SYS_ENTRY_HDR; o + 3 <= len; o += 3) {
				uint8_t f = v[o + 2] & P25_POLICY_PRIO;
				if ((v[o] | v[o + 1] << 8) == tg && f != 0 && (best == 0 || f < best))
					best = f;
			}
		}
	}
	return best;
}

void p25_sys_timing(uint16_t t[3])
{
	uint8_t b[6];
	t[0] = t[1] = t[2] = 0;
	if (codeplug_kv_get(CODEPLUG_KEY_SCAN_PRIO_TIMING, b, sizeof b) >= 6)
		for (int i = 0; i < 3; i++)
			t[i] = (uint16_t)(b[2 * i] | b[2 * i + 1] << 8);
}

// The lowest entry number no entry uses, CODEPLUG_KV_NONE when all are
static uint16_t tr_free_entry(void)
{
	uint8_t used[32];
	codeplug_kv_cursor_t c;
	uint16_t key, count = codeplug_kv_records(CODEPLUG_REC_ENTRY);
	if (count > 0x100u) {	// a store: a lookup reads one record
		for (uint16_t e = 0; e < count; e++)
			if (codeplug_kv_get(codeplug_kv_record(CODEPLUG_REC_ENTRY, e), NULL, 0) < 0)
				return e;
		return CODEPLUG_KV_NONE;
	}
	memset(used, 0, sizeof used);
	codeplug_kv_begin(&c, codeplug_kv_record(CODEPLUG_REC_ENTRY, 0), codeplug_kv_record(CODEPLUG_REC_ENTRY, (uint16_t)(count - 1u)));
	while (codeplug_kv_next(&c, &key, NULL, 0) >= 0) {
		uint8_t e = (uint8_t)key;
		used[e >> 3] |= (uint8_t)(1u << (e & 7u));
	}
	for (uint16_t e = 0; e < count; e++)
		if (!(used[e >> 3] & (1u << (e & 7u))))
			return e;
	return CODEPLUG_KV_NONE;
}

// An entry's whole value (header and body) into v: its length, -1 when absent
static int tr_entry_get(uint16_t entry, uint8_t *v)
{
	return codeplug_kv_get(codeplug_kv_record(CODEPLUG_REC_ENTRY, entry), v, TR_ENTRY_MAX);
}

static void tr_put32(uint8_t *p, uint32_t x)
{
	p[0] = (uint8_t)x;
	p[1] = (uint8_t)(x >> 8);
	p[2] = (uint8_t)(x >> 16);
	p[3] = (uint8_t)(x >> 24);
}

static bool tr_set(uint16_t key, const void *v, uint16_t len)
{
	codeplug_kv_op_t op = { key, len, v };
	return codeplug_kv_write(&op, 1);
}

// A system record's whole value: the header and the type's block, as stored (len) or a fresh one
static int tr_record(uint8_t sys, uint8_t *v, uint16_t cap)
{
	return codeplug_kv_get((uint16_t)(CODEPLUG_KEY_SYSTEM + sys), v, cap);
}

static void tr_name_into(uint8_t *v, const char *name)
{
	memset(&v[12], 0, CODEPLUG_NAME_LEN);
	for (unsigned i = 0; i < CODEPLUG_NAME_LEN && name[i] != '\0'; i++)
		v[12 + i] = (uint8_t)name[i];
}

bool p25_sys_new(uint8_t sys, const char *name)
{
	uint8_t v[CODEPLUG_SYS_HDR + TR_BLOCK];
	codeplug_system_t s;
	uint8_t tmp[CODEPLUG_SYS_HDR + 4u];
	if (sys == CODEPLUG_SYSTEM_NONE || codeplug_system(sys, &s, tmp, 4u) >= 0)
		return false;	// taken meanwhile
	memset(v, 0, sizeof v);
	v[0] = TR_TYPE;
	v[3] = 5;	// the identity: WACN and system ID
	tr_name_into(v, name);
	uint8_t *b = &v[CODEPLUG_SYS_HDR];
	b[0] = b[1] = b[2] = 0xFF;	// any WACN
	b[3] = b[4] = 0xFF;		// any system ID
	// b[5..6] 0: any control channel NAC; options, hold and the roaming threshold 0: the radio's
	return tr_set((uint16_t)(CODEPLUG_KEY_SYSTEM + sys), v, sizeof v);
}

// name != NULL: renamed; else the hold after a call set to hold_s
static bool tr_sys_patch(uint8_t sys, const char *name, uint8_t hold_s)
{
	uint8_t v[CODEPLUG_SYS_HDR + 64u];
	int len = tr_record(sys, v, sizeof v);
	if (len < (int)CODEPLUG_SYS_HDR || v[0] != TR_TYPE)
		return false;
	if (name != NULL) {
		tr_name_into(v, name);
	} else {	// the hold: offset 8 of the type's block
		if (len < (int)(CODEPLUG_SYS_HDR + 9u)) {
			memset(&v[len], 0, (size_t)(CODEPLUG_SYS_HDR + 9u - (unsigned)len));
			len = (int)(CODEPLUG_SYS_HDR + 9u);
		}
		v[CODEPLUG_SYS_HDR + 8u] = hold_s;
	}
	return tr_set((uint16_t)(CODEPLUG_KEY_SYSTEM + sys), v, (uint16_t)len);
}

bool p25_sys_rename(uint8_t sys, const char *name) { return tr_sys_patch(sys, name, 0); }
bool p25_sys_hold(uint8_t sys, uint8_t hold_s) { return tr_sys_patch(sys, NULL, hold_s); }

// The system, its entries and secret, and the tags of its channels (each a plain receive channel then: the base
// record is the safe stand-in). In as many batches as they take, the system's own record in the last: a power cut
// between two leaves a system with fewer channels, which can be deleted again, never entries without their system
bool p25_sys_delete(uint8_t sys)
{
	static codeplug_kv_op_t ops[64];
	const uint8_t cap = sizeof ops / sizeof ops[0];
	uint8_t v[2];
	uint16_t e, tags = codeplug_kv_records(CODEPLUG_REC_TAG);
	const uint16_t top = codeplug_kv_record(CODEPLUG_REC_TAG, (uint16_t)(tags - 1u));
	uint16_t next = codeplug_kv_record(CODEPLUG_REC_TAG, 0);	// the tags before it are done
	bool tagged = false;	// all of them
	for (;;) {
		uint8_t n = 0;
		codeplug_kv_cursor_t c;
		codeplug_kv_begin(&c, next, top);
		int len = -1;
		while (!tagged && n < cap - 2u && (len = codeplug_kv_next(&c, &e, v, 2)) >= 0)
			if (len >= 2 && v[0] == CODEPLUG_KIND_P25_TRUNK && v[1] == sys)
				ops[n++] = (codeplug_kv_op_t){ e, CODEPLUG_KV_REMOVE, NULL };
		// A store gives them by number, so the next batch goes on from here; a settings area is walked again
		if (tags > 0x400u && len >= 0)
			next = e;
		tagged = tagged || len < 0;
		codeplug_kv_system_t w;
		codeplug_kv_system_begin(&w, sys);
		while (n < cap - 2u && codeplug_kv_system_next(&w, &e, v, 1) >= 0)
			ops[n++] = (codeplug_kv_op_t){ codeplug_kv_record(CODEPLUG_REC_ENTRY, e), CODEPLUG_KV_REMOVE, NULL };
		bool last = n < cap - 2u;
		if (last) {
			ops[n++] = (codeplug_kv_op_t){ (uint16_t)(CODEPLUG_KEY_SYSTEM + sys), CODEPLUG_KV_REMOVE, NULL };
			ops[n++] = (codeplug_kv_op_t){ (uint16_t)(CODEPLUG_KEY_SYS_KEY + sys), CODEPLUG_KV_REMOVE, NULL };
		}
		if (!codeplug_kv_write(ops, n))
			return false;
		if (last)
			return true;
	}
}

typedef struct {
	uint32_t hz;
	uint16_t n, last;	// how many there are, and the last hunt entry
	bool there;
} tr_add_t;

static bool tr_add_fn(const tr_ctl_t *x, void *ctx)
{
	tr_add_t *f = ctx;
	f->n++;
	f->there = x->hz == f->hz;
	if (x->cls == P25_CP_ENTRY_HUNT)
		f->last = x->entry;
	return !f->there;
}

bool p25_sys_ctl_add(uint8_t sys, uint32_t hz)
{
	uint8_t v[TR_ENTRY_MAX];
	tr_add_t f = { .hz = hz, .last = CODEPLUG_KV_NONE };
	if (tr_record(sys, NULL, 0) < 0)
		return false;	// no such system: an entry without one is reached by nothing
	tr_ctl_each(sys, loc, tr_add_fn, &f);
	if (f.there)
		return true;
	if (f.n >= (codeplug_kv_records(CODEPLUG_REC_ENTRY) > 0x100u ? P25_SYS_CTL_MAX : TR_AREA_CTL))
		return false;
	const uint16_t last = f.last;
	// The last hunt entry with room, else a new one
	if (last != CODEPLUG_KV_NONE) {
		int len = tr_entry_get(last, v);
		if (len >= (int)CODEPLUG_SYS_ENTRY_HDR && len + 4 <= (int)(CODEPLUG_SYS_ENTRY_HDR + TR_HUNT_PER * 4u)) {
			tr_put32(&v[len], hz);
			return tr_set(codeplug_kv_record(CODEPLUG_REC_ENTRY, last), v, (uint16_t)(len + 4));
		}
	}
	uint16_t e = tr_free_entry();
	if (e == CODEPLUG_KV_NONE)
		return false;
	v[0] = sys;
	v[1] = P25_CP_ENTRY_HUNT;
	v[2] = CODEPLUG_GROUP_NONE;
	v[3] = 0;
	tr_put32(&v[4], hz);
	return tr_set(codeplug_kv_record(CODEPLUG_REC_ENTRY, e), v, 8u);
}

bool p25_sys_ctl_del(uint8_t sys, uint8_t idx)
{
	tr_ctl_t l;
	uint8_t v[TR_ENTRY_MAX];
	if (!tr_ctl_nth(sys, loc, idx, &l))
		return false;
	uint16_t key = codeplug_kv_record(CODEPLUG_REC_ENTRY, l.entry);
	if (l.cls != P25_CP_ENTRY_HUNT)
		return tr_set(key, NULL, CODEPLUG_KV_REMOVE);
	int len = tr_entry_get(l.entry, v);
	unsigned at = CODEPLUG_SYS_ENTRY_HDR + l.off;
	if (len < (int)(at + 4u))
		return false;
	memmove(&v[at], &v[at + 4u], (size_t)len - at - 4u);
	len -= 4;
	return len <= (int)CODEPLUG_SYS_ENTRY_HDR ? tr_set(key, NULL, CODEPLUG_KV_REMOVE) : tr_set(key, v, (uint16_t)len);
}

// Control channel idx hunted first: its frequency and the first one's change places. A control channel entry that
// takes another frequency loses its channel number and inbound frequency (a listen-only radio needs neither)
bool p25_sys_ctl_top(uint8_t sys, uint8_t idx)
{
	tr_ctl_t two[2];
	if (idx == 0)
		return true;
	if (!tr_ctl_nth(sys, loc, 0, &two[0]) || !tr_ctl_nth(sys, loc, idx, &two[1]))
		return false;
	static codeplug_kv_op_t ops[2];
	static uint8_t v[2][TR_ENTRY_MAX];
	const uint32_t to[2] = { two[1].hz, two[0].hz };
	uint8_t nops = 0;
	for (uint8_t k = 0; k < 2; k++) {
		const tr_ctl_t *l = &two[k];
		uint8_t *p = v[nops];
		bool same = nops == 1 && two[0].entry == l->entry;
		int len = 0;
		if (same)
			p = v[0];	// both in one hunt entry: one value
		else if ((len = tr_entry_get(l->entry, p)) < (int)(CODEPLUG_SYS_ENTRY_HDR + l->off + 4u))
			return false;
		tr_put32(&p[CODEPLUG_SYS_ENTRY_HDR + l->off], to[k]);
		if (l->cls == CODEPLUG_ENTRY_CHANNEL) {
			p[CODEPLUG_SYS_ENTRY_HDR] = p[CODEPLUG_SYS_ENTRY_HDR + 1] = 0;	// given by its frequency only
			tr_put32(&p[CODEPLUG_SYS_ENTRY_HDR + 6], 0);
		}
		if (!same) {
			ops[nops] = (codeplug_kv_op_t){ codeplug_kv_record(CODEPLUG_REC_ENTRY, l->entry), (uint16_t)len, p };
			nops++;
		}
	}
	return codeplug_kv_write(ops, nops);
}

// The policy entries that name tg written without it, and one with room (else a new one) with its flags (0: left out)
bool p25_sys_prio_set(uint8_t sys, uint16_t tg, uint8_t flags)
{
	enum { TOUCHED = 4 };	// entries one edit changes: one that names tg, and one that takes it; more only when tg is there twice
	static codeplug_kv_op_t ops[TOUCHED];
	static uint8_t v[TOUCHED][TR_ENTRY_MAX];
	uint8_t x[TR_ENTRY_MAX], nops = 0, to = TOUCHED;
	uint16_t e, room = CODEPLUG_KV_NONE, count = 0;
	codeplug_kv_system_t w;
	int len;
	if (tr_record(sys, NULL, 0) < 0)
		return false;	// (as p25_sys_ctl_add)
	codeplug_kv_system_begin(&w, sys);
	while ((len = codeplug_kv_system_next(&w, &e, x, sizeof x)) >= 0) {
		if (len < (int)CODEPLUG_SYS_ENTRY_HDR || len > (int)sizeof x || x[1] != P25_CP_ENTRY_POLICY)
			continue;
		int k = CODEPLUG_SYS_ENTRY_HDR;
		bool had = false;
		for (int o = k; o + 3 <= len; o += 3) {
			uint16_t t = (uint16_t)(x[o] | x[o + 1] << 8);
			had = had || t == tg;
			if (t == tg || t == 0 || (x[o + 2] & (P25_POLICY_PRIO | P25_POLICY_LOCKOUT)) == 0)
				continue;
			memmove(&x[k], &x[o], 3);
			k += 3;
			count++;
		}
		bool fits = k + 3 <= (int)(CODEPLUG_SYS_ENTRY_HDR + TR_POL_PER * 3u);
		if (!had) {
			room = fits && room == CODEPLUG_KV_NONE ? e : room;
			continue;
		}
		if (nops == TOUCHED - 1)
			return false;
		memcpy(v[nops], x, sizeof x);
		to = fits && to == TOUCHED ? nops : to;
		ops[nops] = (codeplug_kv_op_t){ codeplug_kv_record(CODEPLUG_REC_ENTRY, e), (uint16_t)k, v[nops] };
		nops++;
	}
	if (flags != 0) {
		if (count >= P25_SYS_PRIO_MAX)
			return false;
		if (to == TOUCHED) {	// not where it was: the first with room, else a new entry
			to = nops;
			uint8_t *q = v[to];
			int k = CODEPLUG_SYS_ENTRY_HDR;
			if (room != CODEPLUG_KV_NONE) {
				if ((len = tr_entry_get(room, q)) < k)
					return false;
				for (int o = k; o + 3 <= len; o += 3) {
					if ((q[o] | q[o + 1]) != 0 && (q[o + 2] & (P25_POLICY_PRIO | P25_POLICY_LOCKOUT)) != 0) {
						memmove(&q[k], &q[o], 3);
						k += 3;
					}
				}
			} else if ((room = tr_free_entry()) == CODEPLUG_KV_NONE) {
				return false;
			} else {
				q[0] = sys;
				q[1] = P25_CP_ENTRY_POLICY;
				q[2] = CODEPLUG_GROUP_NONE;
				q[3] = 0;
			}
			ops[nops++] = (codeplug_kv_op_t){ codeplug_kv_record(CODEPLUG_REC_ENTRY, room), (uint16_t)k, q };
		}
		uint8_t *q = &v[to][ops[to].len];
		q[0] = (uint8_t)tg;
		q[1] = (uint8_t)(tg >> 8);
		q[2] = flags;
		ops[to].len = (uint16_t)(ops[to].len + 3u);
	}
	for (uint8_t i = 0; i < nops; i++)
		if (ops[i].len <= CODEPLUG_SYS_ENTRY_HDR)
			ops[i] = (codeplug_kv_op_t){ ops[i].key, CODEPLUG_KV_REMOVE, NULL };
	return nops == 0 || codeplug_kv_write(ops, nops);
}

bool p25_sys_timing_set(const uint16_t t[3])
{
	uint8_t b[6];
	if (t[0] == 0 && t[1] == 0 && t[2] == 0)
		return tr_set(CODEPLUG_KEY_SCAN_PRIO_TIMING, NULL, CODEPLUG_KV_REMOVE);
	for (int i = 0; i < 3; i++) {
		b[2 * i] = (uint8_t)t[i];
		b[2 * i + 1] = (uint8_t)(t[i] >> 8);
	}
	return tr_set(CODEPLUG_KEY_SCAN_PRIO_TIMING, b, sizeof b);
}

void p25_sys_sites(uint8_t v[2])
{
	v[0] = v[1] = 1;
	(void)codeplug_kv_get(CODEPLUG_KEY_SCAN_SITES, v, 2);
	v[0] = v[0] != 0;
	if (v[1] > 2)
		v[1] = 1;
}

bool p25_sys_sites_set(const uint8_t v[2])
{
	return tr_set(CODEPLUG_KEY_SCAN_SITES, v, 2);
}

#endif
