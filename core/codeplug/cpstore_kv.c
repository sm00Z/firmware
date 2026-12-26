// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The settings keys of a codeplug in the store (cpstore_kv.h, docs/spec/codeplug-store.md 7)
#include <string.h>
#include "config.h"
#include "codeplug/cpstore_kv.h"
#include "codeplug/cpstore.h"
#include "board.h"
#include "storage/storage.h"

#if CONFIG_CPSTORE

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return get16(p) | ((uint32_t)get16(p + 2) << 16); }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
static uint16_t least(uint32_t a, uint32_t b) { return (uint16_t)(a < b ? a : b); }

// ── The families with a table ──

typedef enum { F_NONE, F_SYSTEM, F_ENTRY, F_SECRET, F_TAG, F_SCANLIST, F_ARRAY } family_t;

static family_t family(uint16_t key, uint16_t *n)
{
	if (key >= CODEPLUG_KEY_SYSTEM && key < CODEPLUG_KEY_CH_TAG + 0x400u) {
		*n = (uint16_t)(key & 0xFFu);
		switch (key >> 8) {
		case CODEPLUG_KEY_SYSTEM >> 8: return F_SYSTEM;
		case CODEPLUG_KEY_SYS_CHAN >> 8: return F_ENTRY;
		case CODEPLUG_KEY_SYS_KEY >> 8: return F_SECRET;
		default: *n = (uint16_t)(key - CODEPLUG_KEY_CH_TAG); return F_TAG;
		}
	}
	if (key >= CODEPLUG_KEY_W2_SCANLIST && key < CODEPLUG_KEY_W2_SCANLIST + 16u) {
		*n = (uint16_t)(key - CODEPLUG_KEY_W2_SCANLIST);
		return F_SCANLIST;
	}
	if (key >= CODEPLUG_KEY_WIDE_TAG && key < CODEPLUG_KEY_WIDE_SCANLIST + 0x100u) {
		*n = (uint16_t)(key & 0xFFFu);
		return key < CODEPLUG_KEY_WIDE_ENTRY ? F_TAG : key < CODEPLUG_KEY_WIDE_SCANLIST ? F_ENTRY : F_SCANLIST;
	}
	return key == CODEPLUG_KEY_W2_CONTACT_MODE || key == CODEPLUG_KEY_W2_CONTACT_SYS || key == CODEPLUG_KEY_W2_CFOLDER ||
	       key == CODEPLUG_KEY_W2_CZONE || key == CODEPLUG_KEY_W2_CH_CLIST || key == CODEPLUG_KEY_SCAN_RECORD ? F_ARRAY : F_NONE;
}

// Where a family's value is: its table, the offset of the value's length (one byte for a tag) and of the value, and the
// longest one
typedef struct { uint8_t table, len_at, val_at; uint16_t max; } place_t;
static const place_t places[] = {
	[F_SYSTEM] = { CPSTORE_SYSTEMS, 0, 16, 496 },
	[F_ENTRY] = { CPSTORE_ENTRIES, 0, 12, 68 },
	[F_SECRET] = { CPSTORE_SYSTEMS, 2, 16, 496 },
	[F_TAG] = { CPSTORE_CHANNELS, 56, 64, 64 },
	[F_SCANLIST] = { CPSTORE_SCANLISTS, 0, 2, 638 },
};
#define SYS_FIRST	4u	// a system's first entry + 1
#define ENTRY_NEXT	2u	// an entry's next + 1
#define CH_SYSTEM	60u	// a channel's system + 1

static uint16_t len_of(family_t f, const uint8_t *r)
{
	return f == F_TAG ? r[0] : get16(r);
}

// A value in its table: its length from skip on, -1 when absent
static int record_get(family_t f, uint16_t n, uint16_t skip, void *buf, uint16_t max)
{
	const place_t *p = &places[f];
	uint8_t h[12];	// the length, and in a channel's record the first bytes of its tag: one read to see whose it is
	if (!cpstore_read(p->table, n, f == F_SECRET ? 0 : p->len_at, h, sizeof(h))) {
		return -1;
	}
	uint16_t len = f == F_SECRET ? get16(&h[2]) : len_of(f, h), at = p->val_at;
	if (f == F_SECRET) {
		at = (uint16_t)(at + get16(h));	// after the system's record
	}
	if (len == 0 || len > p->max) {
		return -1;
	}
	skip = least(skip, len);
	uint16_t left = (uint16_t)(len - skip), in = (uint16_t)(at - p->len_at);
	if (f == F_TAG && skip == 0 && in + max <= (uint16_t)sizeof(h)) {
		memcpy(buf, &h[in], least(left, max));
		return left;
	}
	return max == 0 || left == 0 || cpstore_read(p->table, n, (uint16_t)(at + skip), buf, least(left, max)) ? left : -1;
}

int cpstore_kv_system_entry(int *at, uint8_t system, void *buf, uint16_t max)
{
	uint8_t next[2];
	bool first = *at < 0;
	if (!cpstore_read(first ? CPSTORE_SYSTEMS : CPSTORE_ENTRIES, first ? system : (uint16_t)*at, first ? SYS_FIRST : ENTRY_NEXT,
			  next, 2)) {
		return -1;
	}
	int n = (int)get16(next) - 1;
	if (n <= *at) {
		return -1;	// the end, or a damaged chain: it runs up only, so a walk always ends
	}
	*at = n;
	return record_get(F_ENTRY, (uint16_t)n, 0, buf, max);
}

// What the key held as one byte a contact or channel, from its record
static int array_get(uint16_t key, uint16_t skip, uint8_t *buf, uint16_t max)
{
	bool ch = key == CODEPLUG_KEY_W2_CH_CLIST, mode = key == CODEPLUG_KEY_W2_CONTACT_MODE;
	cpstore_type_t t = ch ? CPSTORE_CHANNELS : CPSTORE_CONTACTS;
	uint8_t at = ch ? 57 : mode ? 24 : key == CODEPLUG_KEY_W2_CFOLDER ? 25 : key == CODEPLUG_KEY_W2_CONTACT_SYS ? 26 :
		     key == CODEPLUG_KEY_SCAN_RECORD ? CPSTORE_CONTACT_REC : 28;
	uint32_t size = mode ? cpstore_capacity(t) / 4u : cpstore_capacity(t);
	for (uint32_t i = skip; i < size && i < (uint32_t)skip + max; i++) {
		uint8_t v = 0;
		for (uint8_t k = 0; k < (mode ? 4u : 1u); k++) {
			uint8_t b;
			if (!cpstore_read(t, (uint16_t)(mode ? 4u * i + k : i), at, &b, 1)) {
				return -1;
			}
			v |= mode ? (uint8_t)((b & 3u) << (2u * k)) : b;
		}
		buf[i - skip] = v;
	}
	return skip < size ? (int)(size - skip) : 0;
}

// ── The settings areas ──

#define AREAS		8u
#define FILTER_BITS	512u
#define HOT		4u
static struct {
	uint8_t hdr[AREAS];		// an area's header length, 0 none
	uint16_t len[AREAS];		// ... and its data's
	uint8_t keys[FILTER_BITS / 8u];	// a filter of the keys held, two bits each
	struct { uint16_t key, at; uint8_t area; } hot[HOT];	// where a few were found
	uint8_t next_hot;
} areas;

static void filter_bits(uint16_t k, uint16_t *a, uint16_t *b)
{
	uint32_t h = (uint32_t)k * 2654435761u;
	*a = (uint16_t)((h >> 23) % FILTER_BITS);
	*b = (uint16_t)((h >> 13) % FILTER_BITS);
}

static uint8_t area_count(void)
{
	return (uint8_t)least(cpstore_capacity(CPSTORE_SETTINGS), AREAS);
}

static bool entry_head(uint8_t area, uint16_t at, uint16_t *key, uint16_t *len)
{
	uint8_t e[4];
	if (at + 4u > areas.len[area] || !cpstore_read(CPSTORE_SETTINGS, area, (uint16_t)(areas.hdr[area] + at), e, 4)) {
		return false;
	}
	*key = get16(e);
	*len = get16(&e[2]);
	return *len <= areas.len[area] - at - 4u;
}

// The areas' lengths and the filter: made when a store is opened and after each write, not by a read, which the deepest
// stack paths go through
static __attribute__((noinline)) void areas_load(void)
{
	memset(&areas, 0, sizeof(areas));
	for (uint8_t i = 0; i < area_count(); i++) {
		uint8_t h[CODEPLUG_KV_HDR];
		uint16_t key, len, a, b;
		if (!cpstore_read(CPSTORE_SETTINGS, i, 0, h, sizeof(h)) || get32(h) != CODEPLUG_KV_MAGIC ||
		    h[4] != CODEPLUG_KV_VERSION || h[5] < CODEPLUG_KV_HDR || (uint32_t)h[5] + get16(&h[6]) > STORAGE_SECTOR) {
			continue;
		}
		areas.hdr[i] = h[5];
		areas.len[i] = get16(&h[6]);
		for (uint32_t at = 0; at < areas.len[i] && entry_head(i, (uint16_t)at, &key, &len); at += 4u + len) {
			filter_bits(key, &a, &b);
			areas.keys[a / 8u] |= (uint8_t)(1u << (a % 8u));
			areas.keys[b / 8u] |= (uint8_t)(1u << (b % 8u));
		}
	}
}

// Where key is: false when no area holds it
static bool area_find(uint16_t key, uint8_t *area, uint16_t *at)
{
	uint16_t a, b, k, len;
	filter_bits(key, &a, &b);
	if ((areas.keys[a / 8u] & (1u << (a % 8u))) == 0 || (areas.keys[b / 8u] & (1u << (b % 8u))) == 0) {
		return false;
	}
	for (unsigned i = 0; i < HOT; i++) {
		if (areas.hot[i].key == key) {
			*area = areas.hot[i].area;
			*at = areas.hot[i].at;
			return true;
		}
	}
	for (uint8_t i = 0; i < area_count(); i++) {
		for (uint32_t o = 0; o < areas.len[i] && entry_head(i, (uint16_t)o, &k, &len); o += 4u + len) {
			if (k == key) {
				areas.hot[areas.next_hot].key = key;
				areas.hot[areas.next_hot].at = *at = (uint16_t)o;
				areas.hot[areas.next_hot].area = *area = i;
				areas.next_hot = (uint8_t)((areas.next_hot + 1u) % HOT);
				return true;
			}
		}
	}
	return false;
}

static int area_value(uint8_t area, uint16_t at, uint16_t len, void *buf, uint16_t max, uint16_t skip)
{
	skip = least(skip, len);
	uint16_t left = (uint16_t)(len - skip);
	return max == 0 || left == 0 || cpstore_read(CPSTORE_SETTINGS, area, (uint16_t)(areas.hdr[area] + at + 4u + skip), buf,
						     least(left, max)) ? left : -1;
}

// ── Reading ──

static int one(uint16_t key, void *buf, uint16_t max, uint16_t skip)
{
	uint16_t n = 0, at, len, k;
	uint8_t area;
	family_t f = family(key, &n);
	if (f != F_NONE && f != F_ARRAY) {
		return record_get(f, n, skip, buf, max);
	}
	// A key kept per contact is in the settings too, empty, when any contact has one
	if (!area_find(key, &area, &at) || !entry_head(area, at, &k, &len)) {
		return -1;
	}
	return f == F_ARRAY ? array_get(key, skip, buf, max) : area_value(area, at, len, buf, max, skip);
}

int cpstore_kv_next(codeplug_kv_cursor_t *c, uint16_t *key, void *buf, uint16_t max, uint16_t skip)
{
	uint8_t serial = codeplug_kv_serial();
	int found = -1;
	uint16_t n = 0, n2, len;
	if (c->done || (c->hdr != 0 && c->crc != serial)) {
		c->done = 1;	// at its end, or the codeplug changed under the walk
		return -1;
	}
	if (c->lo == c->hi) {
		c->done = 1;
		*key = c->lo;
		return one(c->lo, buf, max, skip);
	}
	family_t f = family(c->lo, &n);
	if (c->hdr == 0) {
		c->hdr = 1;
		c->crc = serial;
		c->first = c->lo;	// the family's next key
		c->len = 0;		// the area, and at: the offset in it
	}
	if (f != F_NONE && f == family(c->hi, &n2)) {
		while (found < 0 && c->first <= c->hi) {
			*key = c->first++;
			family(*key, &n);
			if (n >= cpstore_capacity(places[f].table)) {
				break;
			}
			found = record_get(f, n, skip, buf, max);
		}
		c->done = found < 0;
		return found;
	}
	while (found < 0 && c->len < area_count()) {
		uint8_t area = (uint8_t)c->len;
		uint16_t at = c->at;
		if (!entry_head(area, at, key, &len)) {
			c->len++;
			c->at = 0;
			continue;
		}
		c->at = (uint16_t)(at + 4u + len);
		if (*key >= c->lo && *key <= c->hi && family(*key, &n) == F_NONE) {
			found = area_value(area, at, len, buf, max, skip);
		}
	}
	c->done = found < 0;
	return found;
}

// ── Writing ──

// A batch that touches more than one sector is written to the REDO sector first, so it is finished after a power cut:
// magic, the bytes of its ops, their CRC-32, systems whose chains it changes; then each op as key, len and value
#define REDO_MAGIC	0x4F444552u	// "REDO"
#define REDO_HDR	20u
#define REDO_SYS	12u		// their number, then up to SYS_MAX of them
#define SYS_MAX		4u
#define SETTING_MAX	64u		// a setting's longest value in such a batch

// The ops, from RAM or from the REDO sector
typedef struct {
	const codeplug_kv_op_t *ram;	// NULL: at flash, bytes long
	uint8_t n;
	uint32_t flash, bytes;
	// the walk
	uint8_t i;
	uint32_t at;
} batch_t;
typedef struct {
	uint16_t key, len;		// len without CODEPLUG_KV_HEAD
	bool head, remove;
	const uint8_t *ram;
	uint32_t flash;
} op_t;

static bool op_next(batch_t *b, op_t *o)
{
	uint16_t len;
	if (b->ram != NULL) {
		if (b->i >= b->n) {
			return false;
		}
		o->key = b->ram[b->i].key;
		len = b->ram[b->i].len;
		o->ram = b->ram[b->i].value;
		b->i++;
	} else {
		uint8_t e[4];
		if (b->at + 4u > b->bytes || !board.flash->read(b->flash + b->at, e, 4)) {
			return false;
		}
		o->key = get16(e);
		len = get16(&e[2]);
		o->ram = NULL;
		o->flash = b->flash + b->at + 4u;
	}
	o->remove = len == CODEPLUG_KV_REMOVE;
	o->head = !o->remove && (len & CODEPLUG_KV_HEAD) != 0;
	o->len = o->remove ? 0 : (uint16_t)(len & ~CODEPLUG_KV_HEAD);
	b->at += 4u + o->len;
	return true;
}

static void rewind_ops(batch_t *b)
{
	b->i = 0;
	b->at = 0;
}

static bool op_bytes(const op_t *o, uint8_t *to)
{
	if (o->len != 0 && o->ram != NULL) {
		memcpy(to, o->ram, o->len);
	}
	return o->len == 0 || o->ram != NULL || board.flash->read(o->flash, to, o->len);
}

// Op o on its record r, which the sector buffer holds. False when it doesn't fit
static bool record_apply(family_t f, const op_t *o, uint8_t *r)
{
	const place_t *p = &places[f];
	uint8_t *v = &r[p->val_at];
	uint16_t was = len_of(f, &r[p->len_at]), len = o->head && was > o->len ? was : o->len;
	if (f == F_SYSTEM || f == F_SECRET) {
		uint16_t sys = get16(r), sec = get16(&r[2]);
		if ((uint32_t)len + (f == F_SYSTEM ? sec : sys) > p->max || (uint32_t)sys + sec > p->max || (f == F_SECRET && sys == 0 && len != 0)) {
			return false;
		}
		if (f == F_SECRET) {
			v += sys;
		} else if (len == 0) {
			sec = 0;	// a system that goes takes its secret with it
		} else {
			memmove(&v[len], &v[sys], sec);
		}
		put16(r, f == F_SYSTEM ? len : sys);
		put16(&r[2], f == F_SYSTEM ? sec : len);
		if (!op_bytes(o, v)) {
			return false;
		}
		uint32_t end = 16u + (uint32_t)get16(r) + get16(&r[2]);
		memset(&r[end], 0, 512u - end);
		return true;
	}
	if (len > p->max || !op_bytes(o, v)) {
		return false;
	}
	memset(&v[len], 0, p->max - len);
	if (f == F_TAG) {
		r[p->len_at] = (uint8_t)len;
		put16(&r[CH_SYSTEM], len > 1u && v[0] != 0 && v[0] != 0xFF && v[1] != 0xFF ? v[1] + 1u : 0u);
	} else {
		put16(&r[p->len_at], len);
	}
	return true;
}

// The ops of families with a table, a sector at a time
static bool apply_records(batch_t *b, uint8_t *buf, bool *changed)
{
	uint32_t done = 0, sector;		// sectors come in no order: those below done are written
	op_t o;
	uint16_t n = 0;
	for (;;) {
		sector = 0xFFFFFFFFu;
		for (rewind_ops(b); op_next(b, &o); ) {
			family_t f = family(o.key, &n);
			if (f == F_NONE) {
				continue;
			}
			uint32_t a = cpstore_addr(places[f].table, n) & ~(STORAGE_SECTOR - 1u);
			sector = a >= done && a < sector ? a : sector;
		}
		if (sector == 0xFFFFFFFFu) {
			return true;
		}
		if (!board.flash->read(sector, buf, STORAGE_SECTOR)) {
			return false;
		}
		for (rewind_ops(b); op_next(b, &o); ) {
			family_t f = family(o.key, &n);
			uint32_t a = f == F_NONE ? 0 : cpstore_addr(places[f].table, n);
			if (f != F_NONE && a - sector < STORAGE_SECTOR && !record_apply(f, &o, &buf[a - sector])) {
				return false;
			}
		}
		if (!cpstore_put_sector(sector, buf, changed)) {
			return false;
		}
		done = sector + STORAGE_SECTOR;
	}
}

static bool area_holds(const uint8_t *b, uint16_t key)
{
	if (get32(b) != CODEPLUG_KV_MAGIC) {
		return false;
	}
	uint32_t end = (uint32_t)b[5] + get16(&b[6]);
	for (uint32_t o = b[5]; o + 4u <= end && end <= STORAGE_SECTOR; o += 4u + get16(&b[o + 2u])) {
		if (get16(&b[o]) == key) {
			return true;
		}
	}
	return false;
}

// Setting o, or its removal. One area is written, or two when it no longer fits where it was: the new one first
static bool apply_setting(const op_t *o, uint8_t *buf, bool *changed)
{
	uint8_t v[SETTING_MAX];
	codeplug_kv_op_t op = { o->key, o->remove ? CODEPLUG_KV_REMOVE : (uint16_t)(o->len | (o->head ? CODEPLUG_KV_HEAD : 0u)), o->ram };
	if (o->ram == NULL && o->len != 0) {
		if (o->len > sizeof(v) || !op_bytes(o, v)) {
			return false;
		}
		op.value = v;
	}
	bool ch = false, held = false;
	uint8_t to = AREAS;
	// Pass 0: the area that holds it. Pass 1: one with room. Pass 2: out of the area that held it
	for (uint8_t pass = 0; pass < 3u; pass++) {
		for (uint8_t i = 0; i < area_count(); i++) {
			uint32_t a = cpstore_addr(CPSTORE_SETTINGS, i);
			if (!board.flash->read(a, buf, STORAGE_SECTOR)) {
				return false;
			}
			bool has = area_holds(buf, o->key);
			held = held || has;
			if (pass == 1u ? has : !has || i == to) {
				continue;
			}
			codeplug_kv_op_t gone = { o->key, CODEPLUG_KV_REMOVE, NULL };
			if (codeplug_kv_edit(buf, pass == 2u ? &gone : &op, 1, &ch)) {
				if (ch && !cpstore_put_sector(a, buf, changed)) {
					return false;
				}
				if (pass == 0 && !o->remove) {
					return true;
				}
				if (pass == 1u) {
					to = i;
					break;
				}
			}
		}
		if (pass == 0 && held && o->head && !o->remove) {
			return false;	// no room to grow, and moved it would lose its later bytes
		}
		if ((pass == 0 && o->remove) || (pass == 1u && (to == AREAS || !held))) {
			return o->remove || to != AREAS;
		}
	}
	return true;
}

// The chains of the systems in sys[0..n), made from the entries in number order
static bool relink(const uint8_t *sys, uint8_t n, uint8_t *buf, bool *changed)
{
	uint16_t next[SYS_MAX] = { 0 }, cap = cpstore_capacity(CPSTORE_ENTRIES);
	for (uint32_t i = cap; n != 0 && i > 0; ) {
		uint32_t base = cpstore_addr(CPSTORE_ENTRIES, (uint16_t)(i - 1u)) & ~(STORAGE_SECTOR - 1u), a;
		bool ch = false;
		if (!board.flash->read(base, buf, STORAGE_SECTOR)) {
			return false;
		}
		while (i > 0 && (a = cpstore_addr(CPSTORE_ENTRIES, (uint16_t)(i - 1u))) >= base) {
			uint8_t *r = &buf[a - base];
			uint16_t to = 0;
			for (uint8_t k = 0; k < n; k++) {
				if (get16(r) != 0 && r[places[F_ENTRY].val_at] == sys[k]) {
					to = next[k];
					next[k] = (uint16_t)i;
				}
			}
			bool ours = get16(r) == 0;	// a free entry points nowhere
			for (uint8_t k = 0; k < n; k++) {
				ours = ours || r[places[F_ENTRY].val_at] == sys[k];
			}
			if (ours && get16(&r[ENTRY_NEXT]) != to) {
				put16(&r[ENTRY_NEXT], to);
				ch = true;
			}
			i--;
		}
		if (ch && !cpstore_put_sector(base, buf, changed)) {
			return false;
		}
	}
	for (uint8_t k = 0; k < n; k++) {
		uint8_t h[2], want[2];
		if (!cpstore_read(CPSTORE_SYSTEMS, sys[k], 0, h, 2)) {
			continue;	// past the table
		}
		put16(want, get16(h) != 0 ? next[k] : 0u);
		if (!cpstore_read(CPSTORE_SYSTEMS, sys[k], SYS_FIRST, h, 2)) {
			return false;
		}
		if (memcmp(h, want, 2) != 0) {
			uint32_t a = cpstore_addr(CPSTORE_SYSTEMS, sys[k]), base = a & ~(STORAGE_SECTOR - 1u);
			if (!board.flash->read(base, buf, STORAGE_SECTOR)) {
				return false;
			}
			memcpy(&buf[a - base + SYS_FIRST], want, 2);
			if (!cpstore_put_sector(base, buf, changed)) {
				return false;
			}
		}
	}
	return true;
}

static bool apply(batch_t *b, const uint8_t *sys, uint8_t nsys, uint8_t *buf, bool *changed)
{
	op_t o;
	uint16_t n;
	if (!apply_records(b, buf, changed)) {
		return false;
	}
	for (rewind_ops(b); op_next(b, &o); ) {
		if (family(o.key, &n) == F_NONE && !apply_setting(&o, buf, changed)) {
			return false;
		}
	}
	return relink(sys, nsys, buf, changed);
}

static bool sys_add(uint8_t *sys, uint8_t *n, uint8_t s)
{
	for (uint8_t i = 0; i < *n; i++) {
		if (sys[i] == s) {
			return true;
		}
	}
	if (*n == SYS_MAX) {
		return false;
	}
	sys[(*n)++] = s;
	return true;
}

// Whether every op can be done, before anything is written; the systems whose chains change
static __attribute__((noinline)) bool check(const codeplug_kv_op_t *ops, uint8_t n, uint8_t *sys, uint8_t *nsys, bool *redo)
{
	uint32_t room = 0, need = 0;
	*nsys = 0;
	*redo = n > 1u;
	for (uint8_t i = 0; i < n; i++) {
		uint16_t rec = 0;
		family_t f = family(ops[i].key, &rec);
		bool remove = ops[i].len == CODEPLUG_KV_REMOVE;
		uint16_t len = remove ? 0 : (uint16_t)(ops[i].len & ~CODEPLUG_KV_HEAD);
		if (f == F_ARRAY || (f != F_NONE && (rec >= cpstore_capacity(places[f].table) || len > places[f].max ||
						     (f == F_ENTRY && !remove && len == 0)))) {
			return false;
		}
		if (f == F_NONE) {
			need += remove ? 0 : 4u + len;
			if (n > 1u && len > SETTING_MAX) {
				return false;
			}
		} else if (f == F_ENTRY) {
			uint8_t was;
			*redo = true;
			if ((record_get(F_ENTRY, rec, 0, &was, 1) > 0 && !sys_add(sys, nsys, was)) ||
			    (!remove && !sys_add(sys, nsys, *(const uint8_t *)ops[i].value))) {
				return false;
			}
		} else if (f == F_SYSTEM) {
			int was = record_get(F_SYSTEM, rec, 0, NULL, 0);
			if ((was < 0) != remove) {	// it comes or goes: entries that name it join it, or have none
				*redo = true;
				if (!sys_add(sys, nsys, (uint8_t)rec)) {
					return false;
				}
			}
			// With its secret it has to fit (a batch that sets both is checked by the write)
			int sec = record_get(F_SECRET, rec, 0, NULL, 0);
			if (!remove && (uint32_t)len + (sec > 0 ? (uint32_t)sec : 0u) > places[f].max) {
				return false;
			}
		} else if (f == F_SECRET && !remove && n == 1u && record_get(F_SYSTEM, rec, 0, NULL, 0) < 0) {
			return false;
		}
	}
	for (uint8_t i = 0; i < area_count(); i++) {
		uint32_t left = STORAGE_SECTOR - (areas.hdr[i] != 0 ? (uint32_t)areas.hdr[i] + areas.len[i] : CODEPLUG_KV_HDR);
		room = left > room ? left : room;
	}
	return need <= room;
}

static bool redo_write(const codeplug_kv_op_t *ops, uint8_t n, const uint8_t *sys, uint8_t nsys)
{
	uint32_t a = cpstore_addr(CPSTORE_REDO, 0), at = REDO_HDR, crc = 0;
	uint8_t h[REDO_HDR];
	if (a == 0 || !board.flash->erase(a)) {
		return false;
	}
	for (uint8_t i = 0; i < n; i++) {
		uint8_t e[4];
		uint16_t len = ops[i].len == CODEPLUG_KV_REMOVE ? 0 : (uint16_t)(ops[i].len & ~CODEPLUG_KV_HEAD);
		put16(e, ops[i].key);
		put16(&e[2], ops[i].len);
		if (at + 4u + len > STORAGE_SECTOR || !board.flash->write(a + at, e, 4) ||
		    (len != 0 && !board.flash->write(a + at + 4u, ops[i].value, len))) {
			return false;
		}
		crc = storage_crc32(crc, e, 4);
		crc = len != 0 ? storage_crc32(crc, ops[i].value, len) : crc;
		at += 4u + len;
	}
	memset(h, 0xFF, sizeof(h));
	put32(&h[4], at - REDO_HDR);
	put32(&h[8], crc);
	h[REDO_SYS] = nsys;
	memcpy(&h[REDO_SYS + 1u], sys, nsys);
	put32(h, storage_crc32(crc, &h[4], REDO_HDR - 4u) ^ REDO_MAGIC);	// one word that says the rest is whole
	return board.flash->write(a, h, sizeof(h));
}

// The ops of a whole REDO record. False: there is none
static bool redo_read(batch_t *b, uint8_t *sys, uint8_t *nsys)
{
	uint32_t a = cpstore_addr(CPSTORE_REDO, 0), crc = 0;
	uint8_t h[REDO_HDR], c[64];
	if (a == 0 || !board.flash->read(a, h, sizeof(h)) || get32(&h[4]) > STORAGE_SECTOR - REDO_HDR || h[REDO_SYS] > SYS_MAX ||
	    get32(h) != (storage_crc32(get32(&h[8]), &h[4], REDO_HDR - 4u) ^ REDO_MAGIC)) {
		return false;
	}
	memset(b, 0, sizeof(*b));
	b->flash = a + REDO_HDR;
	b->bytes = get32(&h[4]);
	for (uint32_t i = 0; i < b->bytes; i += sizeof(c)) {
		uint16_t n = least(b->bytes - i, sizeof(c));
		if (!board.flash->read(b->flash + i, c, n)) {
			return false;
		}
		crc = storage_crc32(crc, c, n);
	}
	*nsys = h[REDO_SYS];
	memcpy(sys, &h[REDO_SYS + 1u], SYS_MAX);
	return crc == get32(&h[8]);
}

static bool redo_done(void)
{
	static const uint8_t zero[4] = { 0 };
	return board.flash->write(cpstore_addr(CPSTORE_REDO, 0), zero, sizeof(zero));
}

bool cpstore_kv_write(const codeplug_kv_op_t *ops, uint8_t n, bool *changed)
{
	uint8_t sys[SYS_MAX], nsys;
	batch_t b = { .ram = ops, .n = n };
	bool redo;
	*changed = false;
	if (!storage_ready() || !check(ops, n, sys, &nsys, &redo)) {
		return false;
	}
	uint8_t *buf = storage_buffer_acquire();
	if (buf == NULL) {
		return false;
	}
	bool ok = !redo || (redo_write(ops, n, sys, nsys) && redo_read(&b, sys, &nsys));
	ok = ok && apply(&b, sys, nsys, buf, changed);
	// A batch that failed is not tried again at the next start: it would do later what the caller was told wasn't done
	if (redo) {
		redo_done();
	}
	storage_buffer_release();
	areas_load();
	return ok;
}

void cpstore_kv_resume(void)
{
	uint8_t sys[SYS_MAX], nsys;
	batch_t b;
	bool changed = false;
	if (!storage_ready() || !redo_read(&b, sys, &nsys)) {
		areas_load();
		return;
	}
	uint8_t *buf = storage_buffer_acquire();
	if (buf != NULL) {
		if (apply(&b, sys, nsys, buf, &changed)) {
			redo_done();
		}
		storage_buffer_release();
	}
	areas_load();
}

#endif
