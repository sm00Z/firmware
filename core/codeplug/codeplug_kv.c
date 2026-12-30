// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The codeplug settings area (docs/spec/codeplug-settings.md). Reads walk the flash a few bytes at a time (no sector
// in RAM; between calls only that the area was found valid, the keys it holds and where a few were found: checked,
// hot); a write applies a batch of sets and removes to the sector in
// the storage's shared buffer and rewrites it through the journal in one step, so a power cut leaves the old area or
// the new one
#include <string.h>
#include "codeplug.h"
#include "codeplug_kv.h"
#include "board.h"
#include "storage/storage.h"
#if CONFIG_CPSTORE
#include "codeplug/cpstore.h"
#include "codeplug/cpstore_kv.h"
#endif

#define ENTRY_HDR	4u	// key, length

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

// None while the open-firmware area holds another firmware's codeplug (codeplug_foreign): that is shown as no
// codeplug, so its bytes at 0xE000 aren't read as our keys nor written over before the user has answered
static bool area_addr(uint32_t *addr)
{
	const hal_flash_map_t *m = storage_map();
	if (m == NULL || codeplug_foreign() || board.flash->size == 0 || m->openfw_eeprom + CODEPLUG_KV_ADDR + STORAGE_SECTOR > board.flash->size) {
		return false;
	}
	*addr = m->openfw_eeprom + CODEPLUG_KV_ADDR;
	return true;
}

// The header's state; on CODEPLUG_KV_VALID the header length, data length and CRC it names (the entries unchecked)
static codeplug_kv_state_t header(const uint8_t h[CODEPLUG_KV_HDR], uint16_t *hdr, uint16_t *len, uint32_t *crc)
{
	if (get32(h) != CODEPLUG_KV_MAGIC) {
		for (unsigned i = 0; i < CODEPLUG_KV_HDR; i++) {
			if (h[i] != 0xFF) {
				return CODEPLUG_KV_BAD;
			}
		}
		return CODEPLUG_KV_EMPTY;
	}
	if (h[4] != CODEPLUG_KV_VERSION) {
		// No version 0 was ever written: a damaged byte, not a later firmware's area that must be left alone
		return h[4] > CODEPLUG_KV_VERSION ? CODEPLUG_KV_NEWER : CODEPLUG_KV_BAD;
	}
	*hdr = h[5];
	*len = get16(&h[6]);
	*crc = get32(&h[8]);
	return *hdr >= CODEPLUG_KV_HDR && (uint32_t)*hdr + *len <= STORAGE_SECTOR ? CODEPLUG_KV_VALID : CODEPLUG_KV_BAD;
}

// Every entry inside the data: true when the walk ends exactly at its end; *count entries
static bool walk_ok(const uint8_t *data, uint16_t len, uint16_t *count)
{
	uint32_t at = 0;
	*count = 0;
	while (at < len) {
		if (len - at < ENTRY_HDR || get16(&data[at + 2]) > len - at - ENTRY_HDR) {
			return false;
		}
		at += ENTRY_HDR + get16(&data[at + 2]);
		(*count)++;
	}
	return true;
}

// sm00Z (from RadioWorks 407628f, 46a8e55): the area as last found valid, so a lookup doesn't read it whole again for
// its CRC each time (on a statewide codeplug 385 flash reads for a key it doesn't hold, ~27 000 for a trunked
// channel's load). It counts as checked while its header reads the same byte for byte (a rewrite writes a new CRC or
// length) and neither serial moved (a write by the radio or the CPS). It also keeps a filter of the keys the area
// holds, two bits a key: a lookup of a key it says isn't there reads no entries. Under storage_lock
#define KEY_FILTER_BITS	1024u
static struct {
	uint32_t a, serial;
	uint16_t len, count;
	uint8_t kv;
	uint8_t h[CODEPLUG_KV_HDR];
	uint8_t keys[KEY_FILTER_BITS / 8u];
} checked;

// Where the area's last few keys looked up were found (their entry's offset in the data), for the area checked:
// emptied at every whole check
#define HOT_KEYS	8u
static struct {
	uint16_t key, at;
} hot[HOT_KEYS];
static uint8_t hot_next;

static uint8_t kv_serial;	// codeplug_kv_serial(): one byte, only compared for a change

static uint32_t key_hash(uint16_t k)
{
	return (uint32_t)k * 2654435761u;
}

// (the helpers below are kept out of check_flash and kv_next_at, which the deepest stack paths go through: noinline)
static __attribute__((noinline)) void filter_add(uint8_t *f, uint16_t k)
{
	uint32_t h = key_hash(k), b1 = (h >> 22) % KEY_FILTER_BITS, b2 = (h >> 12) % KEY_FILTER_BITS;
	f[b1 / 8u] |= (uint8_t)(1u << (b1 % 8u));
	f[b2 / 8u] |= (uint8_t)(1u << (b2 % 8u));
}

static bool filter_has(const uint8_t *f, uint16_t k)
{
	uint32_t h = key_hash(k), b1 = (h >> 22) % KEY_FILTER_BITS, b2 = (h >> 12) % KEY_FILTER_BITS;
	return (f[b1 / 8u] & (1u << (b1 % 8u))) != 0 && (f[b2 / 8u] & (1u << (b2 % 8u))) != 0;
}

// Whether the area at a, its header h, is the one checked holds: *count its entries. Else checked forgets it (and the
// hot keys), its header kept for checked_keep
static __attribute__((noinline)) bool checked_hit(uint32_t a, const uint8_t h[CODEPLUG_KV_HDR], uint16_t *count)
{
	if (checked.len != 0 && checked.a == a && checked.serial == codeplug_serial() && checked.kv == kv_serial &&
	    memcmp(checked.h, h, CODEPLUG_KV_HDR) == 0) {
		*count = checked.count;
		return true;
	}
	memcpy(checked.h, h, CODEPLUG_KV_HDR);
	checked.len = 0;
	memset(checked.keys, 0, sizeof(checked.keys));
	memset(hot, 0, sizeof(hot));
	return false;
}

// The area at a found valid whole: len bytes of data, count entries (their keys already in the filter)
static __attribute__((noinline)) void checked_keep(uint32_t a, uint16_t len, uint16_t count)
{
	checked.a = a;
	checked.serial = codeplug_serial();
	checked.kv = kv_serial;
	checked.count = count;
	checked.len = len;	// last: it counts from here (0 for an empty area: never counts, as before)
}

// The area in flash, checked (magic, version, bounds, CRC, every entry inside the data). On CODEPLUG_KV_VALID: where
// the data starts, its length and its CRC. Under storage_lock
static codeplug_kv_state_t check_flash(uint32_t *data, uint16_t *len, uint16_t *count, uint32_t *crc)
{
	uint8_t b[CODEPLUG_KV_HDR];	// small chunks: no RAM of its own, little stack (the debug link's view runs deep)
	uint32_t a;
	uint16_t hdr;
	*count = 0;
	if (!area_addr(&a) || !board.flash->read(a, b, CODEPLUG_KV_HDR)) {
		return CODEPLUG_KV_EMPTY;
	}
	codeplug_kv_state_t s = header(b, &hdr, len, crc);
	if (s != CODEPLUG_KV_VALID) {
		return s;
	}
	*data = a + hdr;
	if (checked_hit(a, b, count)) {	// (b is reused for the data below)
		return CODEPLUG_KV_VALID;
	}
	uint32_t c = 0, at = 0, entry = 0;
	while (at < *len) {
		uint32_t n = *len - at < sizeof(b) ? *len - at : sizeof(b);
		if (!board.flash->read(*data + at, b, n)) {
			return CODEPLUG_KV_BAD;
		}
		c = storage_crc32(c, b, n);
		at += n;
	}
	if (c != *crc) {
		return CODEPLUG_KV_BAD;
	}
	while (entry < *len) {	// the entries' framing, a header at a time, and their keys into the filter
		if (*len - entry < ENTRY_HDR || !board.flash->read(*data + entry, b, ENTRY_HDR) ||
		    get16(&b[2]) > *len - entry - ENTRY_HDR) {
			return CODEPLUG_KV_BAD;
		}
		filter_add(checked.keys, get16(b));
		entry += ENTRY_HDR + get16(&b[2]);
		(*count)++;
	}
	checked_keep(a, *len, *count);
	return CODEPLUG_KV_VALID;
}

// Whether the walk's area (its data at data, len bytes, CRC crc) is the one checked holds. Under storage_lock
static bool walk_checked(uint32_t data, uint16_t len, uint32_t crc)
{
	return checked.len != 0 && checked.len == len && get32(&checked.h[8]) == crc &&
	       checked.a + checked.h[5] == data;	// (h[5]: the header length, h[8]: the data CRC)
}

// Where the area's entry of key k starts, from the hot keys; -1 not known
static __attribute__((noinline)) int hot_at(uint16_t k)
{
	for (unsigned i = 0; i < HOT_KEYS; i++) {
		if (hot[i].key == k) {
			return hot[i].at;
		}
	}
	return -1;
}

codeplug_kv_state_t codeplug_kv_check(const uint8_t *sector)
{
	uint16_t hdr, len, count;
	uint32_t crc;
	codeplug_kv_state_t s = header(sector, &hdr, &len, &crc);
	if (s != CODEPLUG_KV_VALID) {
		return s;
	}
	return storage_crc32(0, &sector[hdr], len) == crc && walk_ok(&sector[hdr], len, &count) ? CODEPLUG_KV_VALID :
												 CODEPLUG_KV_BAD;
}

void codeplug_kv_begin_all(codeplug_kv_cursor_t *c, uint16_t lo, uint16_t hi)
{
	codeplug_kv_begin(c, lo, hi);
	c->all = 1;
}

// noinline: LTO would copy it into its callers, which costs flash
__attribute__((noinline)) void codeplug_kv_begin(codeplug_kv_cursor_t *c, uint16_t lo, uint16_t hi)
{
	memset(c, 0, sizeof(*c));
	c->lo = lo != 0 ? lo : 1u;		// 0x0000 and 0xFFFF are no keys
	c->hi = hi != 0xFFFFu ? hi : 0xFFFEu;
	c->first = CODEPLUG_KV_NONE;
	c->done = c->lo > c->hi;
}

// Where the walk's data starts: the area checked whole at the first call, its header compared at each later one (a
// rewrite gives it a new CRC or length), so a walk never reads entries at offsets of an area that is gone. Under
// storage_lock
static bool walk_data(codeplug_kv_cursor_t *c, uint32_t *data)
{
	uint32_t a, crc;
	uint16_t len, count, hdr;
	if (c->hdr == 0) {
		if (check_flash(data, &len, &count, &crc) != CODEPLUG_KV_VALID || !area_addr(&a)) {
			return false;
		}
		c->crc = crc;
		c->len = len;
		c->hdr = (uint8_t)(*data - a);
		return true;
	}
	uint8_t h[CODEPLUG_KV_HDR];
	if (!area_addr(&a) || !board.flash->read(a, h, sizeof(h)) || header(h, &hdr, &len, &crc) != CODEPLUG_KV_VALID ||
	    hdr != c->hdr || len != c->len || crc != c->crc) {
		return false;
	}
	*data = a + hdr;
	return true;
}

// sm00Z: a lookup of one key from the start, in the area checked holds: none of its entries read when the filter says
// the key isn't there (c->at to the end), or straight to its entry when a lookup found it since the whole check
// (true: the entry there is to be checked to be the key's). Under storage_lock
static __attribute__((noinline)) bool one_start(codeplug_kv_cursor_t *c, uint32_t data)
{
	if (c->lo != c->hi || c->first != CODEPLUG_KV_NONE || c->at != 0 || !walk_checked(data, c->len, c->crc)) {
		return false;
	}
	if (!filter_has(checked.keys, c->lo)) {
		c->at = c->len;
		return false;
	}
	int h = hot_at(c->lo);
	if (h > 0 && h < c->len) {
		c->at = (uint16_t)h;
		return true;
	}
	return false;
}

// sm00Z: one key found at at, in the area checked holds: kept with the hot keys. Under storage_lock
static __attribute__((noinline)) void hot_note(const codeplug_kv_cursor_t *c, uint32_t data, uint16_t k, uint16_t at)
{
	if (walk_checked(data, c->len, c->crc) && hot_at(k) < 0) {
		hot[hot_next].key = k;
		hot[hot_next].at = at;
		hot_next = (uint8_t)((hot_next + 1u) % HOT_KEYS);
	}
}

// Whether an entry from offset from up to the one at end has key k (a walk's duplicate check, in flash)
static bool seen_flash(uint32_t data, uint32_t from, uint32_t end, uint16_t k)
{
	uint8_t e[ENTRY_HDR];
	for (uint32_t at = from; at < end; at += ENTRY_HDR + get16(&e[2])) {
		if (!board.flash->read(data + at, e, ENTRY_HDR) || get16(e) == k) {
			return true;	// a read that fails: skip the entry rather than give a value that may not count
		}
	}
	return false;
}

// In the open-firmware codeplug's area: the walk's next entry in range, its value from skip bytes on: the entry's length from there (at most max bytes
// copied to buf), -1 at the end
static __attribute__((noinline)) int area_next_at(codeplug_kv_cursor_t *c, uint16_t *key, void *buf, uint16_t max, uint16_t skip)
{
	uint32_t data;
	int found = -1;
	if (!c->done && walk_data(c, &data)) {
		uint8_t e[ENTRY_HDR];
		bool jumped = one_start(c, data);
		while (found < 0 && c->at < c->len && board.flash->read(data + c->at, e, ENTRY_HDR)) {
			uint16_t k = get16(e), n = get16(&e[2]);
			if (jumped) {
				jumped = false;
				if (k != c->lo || n > c->len - c->at - ENTRY_HDR) {
					memset(hot, 0, sizeof(hot));	// not where it was: a walk from the start, as without
					c->at = 0;
					continue;
				}
			}
			uint32_t at = c->at;
			c->at = (uint16_t)(at + ENTRY_HDR + n);
			if (k < c->lo || k > c->hi) {
				continue;
			}
			if (c->all) {
				// every entry: the caller keeps its own duplicate check (codeplug_kv_begin_all)
			} else if (c->first == CODEPLUG_KV_NONE) {
				c->first = (uint16_t)at;
			} else if (seen_flash(data, c->first, at, k)) {
				continue;	// a later entry of a key: no reader takes it (docs/spec/codeplug-settings.md 4)
			}
			if (c->lo == c->hi && at != 0) {
				hot_note(c, data, k, (uint16_t)at);
			}
			uint16_t from = skip < n ? skip : n, left = (uint16_t)(n - from);
			if (max != 0 && left != 0 && !board.flash->read(data + at + ENTRY_HDR + from, buf, left < max ? left : max)) {
				break;
			}
			*key = k;
			found = left;
		}
	}
	c->done = found < 0;
	return found;
}

// ... in the codeplug in use (apart from the above, whose frame a walk of the store has no use for)
static int kv_next_at(codeplug_kv_cursor_t *c, uint16_t *key, void *buf, uint16_t max, uint16_t skip)
{
	storage_lock();
#if CONFIG_CPSTORE
	int found = cpstore_active() ? cpstore_kv_next(c, key, buf, max, skip) : area_next_at(c, key, buf, max, skip);
#else
	int found = area_next_at(c, key, buf, max, skip);
#endif
	storage_unlock();
	return found;
}

int codeplug_kv_next(codeplug_kv_cursor_t *c, uint16_t *key, void *buf, uint16_t max)
{
	return kv_next_at(c, key, buf, max, 0);
}

uint8_t codeplug_kv_serial(void)
{
	return (uint8_t)(kv_serial + codeplug_serial());	// both only go up: the sum moves when either does
}

int codeplug_kv_get(uint16_t key, void *buf, uint16_t max)
{
	codeplug_kv_cursor_t c;
	uint16_t k;
	codeplug_kv_begin(&c, key, key);
	return codeplug_kv_next(&c, &k, buf, max);
}

// W2WFP (docs/spec/w2wfp.md 18.2): a long value read in pieces, for a scan list the radio walks a chunk at a time
// instead of holding whole. The same check of the area per call as codeplug_kv_get
int codeplug_kv_get_at(uint16_t key, uint16_t offset, void *buf, uint16_t max)
{
	codeplug_kv_cursor_t c;
	uint16_t k;
	codeplug_kv_begin(&c, key, key);
	return kv_next_at(&c, &k, buf, max, offset);
}

bool codeplug_kv_get_id(uint16_t key, uint32_t *id)
{
	uint8_t v[CODEPLUG_KV_SCALAR];
	return codeplug_kv_id(v, codeplug_kv_get(key, v, sizeof(v)), id);
}

codeplug_kv_state_t codeplug_kv_info(uint16_t *length, uint16_t *entries)
{
	uint32_t data, crc;
	uint16_t len = 0, count = 0;
	storage_lock();
	codeplug_kv_state_t s = check_flash(&data, &len, &count, &crc);
	storage_unlock();
	*length = s == CODEPLUG_KV_VALID ? len : 0;
	*entries = s == CODEPLUG_KV_VALID ? count : 0;
	return s;
}

bool codeplug_kv_keep(uint32_t addr, const uint8_t *sector)
{
	uint32_t a, data, crc;
	uint16_t len, count;
	if (!area_addr(&a) || addr != a) {
		return false;	// another sector, or a foreign codeplug's bytes: written as they come
	}
	storage_lock();
	codeplug_kv_state_t s = check_flash(&data, &len, &count, &crc);
	storage_unlock();
	return s == CODEPLUG_KV_NEWER || (s == CODEPLUG_KV_VALID && codeplug_kv_check(sector) != CODEPLUG_KV_VALID);
}

bool codeplug_kv_commit(uint32_t addr, const uint8_t *sector)
{
	return !codeplug_superseded(addr, STORAGE_SECTOR) && (codeplug_kv_keep(addr, sector) || storage_sector_write(addr, sector));
}

// Whether an entry before the one at end has key k
static bool seen(const uint8_t *d, uint32_t end, uint16_t k)
{
	for (uint32_t at = 0; at < end; at += ENTRY_HDR + get16(&d[at + 2])) {
		if (get16(&d[at]) == k) {
			return true;
		}
	}
	return false;
}

// Take out the entry at at, which ends at next: the entries after it close the gap
static uint32_t cut(uint8_t *d, uint32_t len, uint32_t at, uint32_t next)
{
	memmove(&d[at], &d[next], len - next);
	return len - (next - at);
}

// One op on the entries d[0..*len): a set replaces the key's first entry in place or appends one (with
// CODEPLUG_KV_HEAD only its first bytes, the stored value's later ones kept), a remove takes out every entry of the
// key. *changed when a byte changed. False if a set doesn't fit in room
static bool apply(uint8_t *d, uint16_t *len, uint32_t room, const codeplug_kv_op_t *o, bool *changed)
{
	uint32_t l = *len, at = 0;
	codeplug_kv_op_t set = *o;
	const codeplug_kv_op_t *op = &set;
	bool head = set.len != CODEPLUG_KV_REMOVE && (set.len & CODEPLUG_KV_HEAD) != 0;
	if (head) {
		set.len &= (uint16_t)~CODEPLUG_KV_HEAD;
	}
	while (at < l && get16(&d[at]) != op->key) {
		at += ENTRY_HDR + get16(&d[at + 2]);
	}
	if (op->len == CODEPLUG_KV_REMOVE) {
		while (at < l) {
			uint32_t next = at + ENTRY_HDR + get16(&d[at + 2]);
			if (get16(&d[at]) == op->key) {
				l = cut(d, l, at, next);
				*changed = true;
			} else {
				at = next;
			}
		}
	} else if (at < l) {
		uint16_t n = get16(&d[at + 2]);
		uint32_t next = at + ENTRY_HDR + n;
		if (head && n > op->len) {	// the fields this writer knows; the later ones stay
			if (op->len != 0 && memcmp(&d[at + ENTRY_HDR], op->value, op->len) != 0) {
				memcpy(&d[at + ENTRY_HDR], op->value, op->len);
				*changed = true;
			}
		} else if (n != op->len || (n != 0 && memcmp(&d[at + ENTRY_HDR], op->value, n) != 0)) {
			if (l - n + op->len > room) {
				return false;
			}
			memmove(&d[at + ENTRY_HDR + op->len], &d[next], l - next);
			put16(&d[at + 2], op->len);
			if (op->len != 0) {
				memcpy(&d[at + ENTRY_HDR], op->value, op->len);
			}
			l = l - n + op->len;
			*changed = true;
		}
	} else {
		if (l + ENTRY_HDR + op->len > room) {
			return false;
		}
		put16(&d[l], op->key);
		put16(&d[l + 2], op->len);
		if (op->len != 0) {
			memcpy(&d[l + ENTRY_HDR], op->value, op->len);
		}
		l += ENTRY_HDR + op->len;
		*changed = true;
	}
	*len = (uint16_t)l;
	return true;
}

// Apply the ops to the area in b (a whole sector); with *changed, b is the new area: later entries of any key dropped
// (no reader sees them), the rest 0xFF, the header and CRC made. A sector that isn't a valid area starts a new one.
// False if an op doesn't fit or the area is a newer version
#if CONFIG_CPSTORE
#define edit	codeplug_kv_edit	// the store's settings areas are edited with it too
#else
static
#endif
bool edit(uint8_t *b, const codeplug_kv_op_t *ops, uint8_t n, bool *changed)
{
	uint16_t hdr = CODEPLUG_KV_HDR, len = 0;
	uint32_t crc;
	codeplug_kv_state_t s = codeplug_kv_check(b);
	if (s == CODEPLUG_KV_NEWER) {
		return false;	// a later firmware's area: never ours to rewrite
	}
	if (s == CODEPLUG_KV_VALID) {
		header(b, &hdr, &len, &crc);
	} else {
		memset(b, 0, CODEPLUG_KV_HDR);	// nothing in it could be read: start over
	}
	uint8_t *d = &b[hdr];
	uint32_t room = STORAGE_SECTOR - hdr;
	*changed = false;
	for (uint8_t i = 0; i < n; i++) {
		if (!apply(d, &len, room, &ops[i], changed)) {
			return false;
		}
	}
	if (!*changed) {
		return true;
	}
	for (uint32_t at = 0; at < len; ) {
		uint32_t next = at + ENTRY_HDR + get16(&d[at + 2]);
		if (seen(d, at, get16(&d[at]))) {
			len = (uint16_t)cut(d, len, at, next);
		} else {
			at = next;
		}
	}
	memset(&d[len], 0xFF, room - len);	// erased, as the sector after the data
	put32(&b[0], CODEPLUG_KV_MAGIC);
	b[4] = CODEPLUG_KV_VERSION;
	b[5] = (uint8_t)hdr;
	put16(&b[6], len);
	put32(&b[8], storage_crc32(0, d, len));
	// bytes 12 up to hdr stay as found (spec 2.4: the continuation, a later version's header fields); a new area's are 0
	return true;
}

bool codeplug_kv_write(const codeplug_kv_op_t *ops, uint8_t n)
{
	uint32_t a;
	for (uint8_t i = 0; i < n; i++) {
		uint16_t len = ops[i].len != CODEPLUG_KV_REMOVE ? (uint16_t)(ops[i].len & ~CODEPLUG_KV_HEAD) : 0;
		if (ops[i].key == 0 || ops[i].key == 0xFFFFu || (len != 0 && ops[i].value == NULL)) {
			return false;
		}
	}
#if CONFIG_CPSTORE
	if (cpstore_active()) {
		bool wrote;
		storage_lock();
		bool done = cpstore_kv_write(ops, n, &wrote);
		kv_serial = (uint8_t)(kv_serial + wrote);
		storage_unlock();
		return done;
	}
#endif
	if (!area_addr(&a)) {
		return false;
	}
	storage_lock();
	uint8_t *b = storage_buffer_acquire();
	bool changed = false, wrote = false;	// wrote: a sector write was tried
	bool ok = b != NULL && board.flash->read(a, b, STORAGE_SECTOR) && edit(b, ops, n, &changed) &&
		  (!changed || (wrote = true, storage_sector_write(a, b)));
	if (b != NULL) {
		storage_buffer_release();
	}
	if (wrote) {
		// the radio core takes the new values when it sees it move: no codeplug reload. Also after a write that
		// failed: what was read before may be gone (W2WFP 646d83e)
		kv_serial++;
	}
	storage_unlock();
	return ok;
}

bool codeplug_kv_set(uint16_t key, const void *value, uint16_t len)
{
	codeplug_kv_op_t op = { key, len, value };
	return len != CODEPLUG_KV_REMOVE && codeplug_kv_write(&op, 1);
}

bool codeplug_kv_set_u32(uint16_t key, uint32_t value)
{
	uint8_t v[4];
	put32(v, value);
	return codeplug_kv_set(key, v, sizeof(v));
}

bool codeplug_kv_remove(uint16_t key)
{
	codeplug_kv_op_t op = { key, CODEPLUG_KV_REMOVE, NULL };
	return codeplug_kv_write(&op, 1);
}

// --- sm00Z: record families, wider in a store (codeplug_kv.h) ---

static const struct { uint16_t base, count, wide, wide_count; } records[] = {
	[CODEPLUG_REC_TAG] = { CODEPLUG_KEY_CH_TAG, 0x400u, CODEPLUG_KEY_WIDE_TAG, 0x1000u },
	[CODEPLUG_REC_ENTRY] = { CODEPLUG_KEY_SYS_CHAN, 0x100u, CODEPLUG_KEY_WIDE_ENTRY, 0x1000u },
	[CODEPLUG_REC_SCANLIST] = { CODEPLUG_KEY_W2_SCANLIST, 16u, CODEPLUG_KEY_WIDE_SCANLIST, 0x100u },
};

uint16_t codeplug_kv_records(codeplug_rec_t f)
{
#if CONFIG_CPSTORE
	static const uint8_t table[] = {
		[CODEPLUG_REC_TAG] = CPSTORE_CHANNELS, [CODEPLUG_REC_ENTRY] = CPSTORE_ENTRIES,
		[CODEPLUG_REC_SCANLIST] = CPSTORE_SCANLISTS,
	};
	if (cpstore_active()) {
		uint16_t n = cpstore_capacity((cpstore_type_t)table[f]);
		return n < records[f].wide_count ? n : records[f].wide_count;
	}
#endif
	return records[f].count;
}

uint16_t codeplug_kv_record(codeplug_rec_t f, uint16_t n)
{
	if (n >= codeplug_kv_records(f)) {
		return CODEPLUG_KV_NONE;	// no key: absent when read, refused when written
	}
#if CONFIG_CPSTORE
	if (cpstore_active()) {
		return (uint16_t)(records[f].wide + n);
	}
#endif
	return (uint16_t)(records[f].base + n);
}

void codeplug_kv_system_begin(codeplug_kv_system_t *w, uint8_t system)
{
	w->at = -1;
	w->system = system;
	w->store = false;
#if CONFIG_CPSTORE
	w->store = cpstore_active();
	w->c.crc = codeplug_kv_serial();
	if (w->store) {
		return;
	}
#endif
	codeplug_kv_begin(&w->c, CODEPLUG_KEY_SYS_CHAN, (uint16_t)(CODEPLUG_KEY_SYS_CHAN + 0xFFu));
}

int codeplug_kv_system_next(codeplug_kv_system_t *w, uint16_t *n, void *buf, uint16_t max)
{
	int len;
#if CONFIG_CPSTORE
	if (w->store) {
		storage_lock();
		// (it ends when the codeplug changed under it, as codeplug_kv_next does)
		len = cpstore_active() && w->c.crc == codeplug_kv_serial() ? cpstore_kv_system_entry(&w->at, w->system, buf, max) : -1;
		storage_unlock();
		*n = (uint16_t)w->at;
		return len;
	}
#endif
	uint16_t key;
	while ((len = codeplug_kv_next(&w->c, &key, buf, max)) >= 0) {
		if (len >= 1 && *(const uint8_t *)buf == w->system) {
			*n = (uint16_t)(key - CODEPLUG_KEY_SYS_CHAN);
			break;
		}
	}
	return len;
}
