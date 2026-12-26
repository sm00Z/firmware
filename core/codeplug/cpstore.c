// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The codeplug store (cpstore.h, docs/spec/codeplug-store.md)
#include <string.h>
#include "config.h"
#include "codeplug/cpstore.h"
#include "board.h"
#include "storage/storage.h"

#if CONFIG_CPSTORE

#define SECTOR		STORAGE_SECTOR
#define CHUNK		128u		// on the stack
#define LOG_HDR		8u		// a log sector's generation and its complement
#define LOG_ENTRY	8u
#define LOG_ENTRIES	((SECTOR - LOG_HDR) / LOG_ENTRY)
#define HDR_MAX		(CPSTORE_HDR + 64u * CPSTORE_ENTRY)

typedef struct {
	uint16_t first, sectors;	// in the copy; sectors 0: no such table
	uint16_t rec, per, cap;
} table_t;

typedef struct {
	uint32_t base;			// of the copy in the flash
	uint32_t seq;
	uint16_t used;			// sectors
	table_t t[CPSTORE_TYPES];
} copy_t;

static copy_t cur;			// base is an address only while open
static bool open_;
static uint32_t new_base, new_size;	// a new codeplug being written; new_size 0: none

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t get32(const uint8_t *p) { return get16(p) | ((uint32_t)get16(p + 2) << 16); }
static void put16(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }

static bool rd(uint32_t a, void *buf, uint32_t len) { return board.flash->read(a, buf, len); }

// A program checked by reading it back
static bool wr(uint32_t a, const uint8_t *p, uint32_t len)
{
	uint8_t c[CHUNK];
	if (!board.flash->write(a, p, len)) {
		return false;
	}
	for (uint32_t i = 0; i < len; i += CHUNK) {
		uint32_t n = len - i < CHUNK ? len - i : CHUNK;
		if (!rd(a + i, c, n) || memcmp(c, p + i, n) != 0) {
			return false;
		}
	}
	return true;
}

// The CRC of a sector, with len bytes at off taken from p instead (p NULL: as it is)
static bool sector_crc(uint32_t a, uint32_t off, const uint8_t *p, uint32_t len, uint32_t *crc)
{
	uint8_t c[CHUNK];
	*crc = 0;
	for (uint32_t i = 0; i < SECTOR; i += CHUNK) {
		if (!rd(a + i, c, CHUNK)) {
			return false;
		}
		if (p != NULL && off < i + CHUNK && off + len > i) {
			uint32_t from = off > i ? off : i, to = off + len < i + CHUNK ? off + len : i + CHUNK;
			memcpy(&c[from - i], &p[from - off], to - from);
		}
		*crc = storage_crc32(*crc, c, CHUNK);
	}
	return true;
}

static bool areas_ok(uint32_t a, uint32_t b, uint32_t size)
{
	return board.flash != NULL && size != 0 && size % SECTOR == 0 && size <= CPSTORE_SECTORS * SECTOR && a % SECTOR == 0 &&
	       b % SECTOR == 0 && a <= board.flash->size && size <= board.flash->size - a && b <= board.flash->size &&
	       size <= board.flash->size - b && (a + size <= b || b + size <= a);
}

// The copy at base, its header checked and its tables taken. The rest of its sectors aren't read
static bool load(uint32_t base, uint32_t size, copy_t *c)
{
	uint8_t h[CPSTORE_HDR], e[CPSTORE_ENTRY];
	uint32_t crc, want;
	memset(c, 0, sizeof(*c));
	if (!rd(base, h, sizeof(h)) || get32(h) != CPSTORE_MAGIC || get16(&h[4]) != CPSTORE_VERSION) {
		return false;
	}
	uint32_t len = get16(&h[6]), n = get16(&h[14]);
	c->base = base;
	c->seq = get32(&h[8]);
	c->used = get16(&h[12]);
	if (len != CPSTORE_HDR + n * CPSTORE_ENTRY || len > HDR_MAX || c->used < 2u || c->used > size / SECTOR) {
		return false;
	}
	crc = storage_crc32(0, h, sizeof(h));
	uint32_t taken = 1;
	for (uint32_t i = 0; i < n; i++) {
		if (!rd(base + CPSTORE_HDR + i * CPSTORE_ENTRY, e, sizeof(e))) {
			return false;
		}
		crc = storage_crc32(crc, e, sizeof(e));
		uint32_t type = get16(e), rec = get16(&e[2]), cap = get32(&e[4]), first = get16(&e[8]), sectors = get16(&e[10]),
			 per = get16(&e[12]);
		// In order and apart, so no two tables share a sector; a table's records inside its sectors
		if (first < taken || sectors == 0 || first + sectors > c->used || rec == 0 || per == 0 || per * rec > SECTOR ||
		    cap > per * sectors || cap > 0xFFFFu) {
			return false;
		}
		taken = first + sectors;
		if (type != 0 && type < CPSTORE_TYPES) {
			if (c->t[type].sectors != 0) {
				return false;
			}
			c->t[type] = (table_t){ .first = (uint16_t)first, .sectors = (uint16_t)sectors, .rec = (uint16_t)rec,
						.per = (uint16_t)per, .cap = (uint16_t)cap };
		}
	}
	const table_t *s = &c->t[CPSTORE_SUMS], *l = &c->t[CPSTORE_LOG];
	return rd(base + len, e, 4) && get32(e) == crc && s->sectors == 1u && s->rec == 4u && s->cap >= c->used &&
	       l->sectors >= 2u && l->rec == SECTOR && sector_crc(base + s->first * SECTOR, 0, NULL, 0, &want) &&
	       want == get32(&h[16]);
}

bool cpstore_open(uint32_t a, uint32_t b, uint32_t size)
{
	copy_t other;
	storage_lock();
	open_ = false;
	if (areas_ok(a, b, size)) {
		bool first = load(a, size, &cur), second = load(b, size, &other);
		if (second && (!first || (int32_t)(other.seq - cur.seq) > 0)) {
			cur = other;
		}
		open_ = first || second;
	}
	storage_unlock();
	return open_;
}

bool cpstore_active(void) { return open_; }
uint32_t cpstore_seq(void) { return open_ ? cur.seq : 0; }

uint16_t cpstore_capacity(cpstore_type_t t)
{
	return open_ && t < CPSTORE_TYPES ? cur.t[t].cap : 0;
}

static uint32_t sector_at(uint32_t n) { return cur.base + n * SECTOR; }

static uint32_t record_at(const table_t *t, uint16_t n)
{
	return sector_at(t->first + n / t->per) + (uint32_t)(n % t->per) * t->rec;
}

bool cpstore_read(cpstore_type_t type, uint16_t n, uint16_t off, void *buf, uint16_t len)
{
	bool ok = false;
	storage_lock();
	if (n < cpstore_capacity(type)) {
		const table_t *t = &cur.t[type];
		uint16_t have = off >= t->rec ? 0 : (uint16_t)(t->rec - off);
		have = have < len ? have : len;
		memset((uint8_t *)buf + have, 0, len - have);
		ok = have == 0 || rd(record_at(t, n) + off, buf, have);
	}
	storage_unlock();
	return ok;
}

// ── The CRCs ──

// The log's sector in use: its number from the table's start and the entries in it. False: none yet
static bool log_find(uint16_t *at, uint32_t *gen, uint16_t *count)
{
	const table_t *l = &cur.t[CPSTORE_LOG];
	uint8_t e[LOG_ENTRY];
	bool found = false;
	for (uint16_t i = 0; i < l->sectors; i++) {
		if (rd(sector_at(l->first + i), e, LOG_HDR) && get32(e) == ~get32(&e[4]) && (!found || get32(e) > *gen)) {
			found = true;
			*at = i;
			*gen = get32(e);
		}
	}
	if (!found) {
		return false;
	}
	// Entries are appended: the first blank one ends them
	uint16_t lo = 0, hi = LOG_ENTRIES;
	while (lo < hi) {
		uint16_t mid = (uint16_t)((lo + hi) / 2u);
		static const uint8_t blank[LOG_ENTRY] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
		if (!rd(sector_at(l->first + *at) + LOG_HDR + mid * LOG_ENTRY, e, LOG_ENTRY)) {
			return false;
		}
		if (memcmp(e, blank, LOG_ENTRY) == 0) {
			hi = mid;
		} else {
			lo = (uint16_t)(mid + 1u);
		}
	}
	*count = lo;
	return true;
}

// Tells a whole entry from a torn one
static uint16_t entry_check(uint16_t sector, uint32_t crc)
{
	return (uint16_t)~(sector ^ crc ^ (crc >> 16));
}

// Entry i of log sector at: false when it is torn (a cut while it was appended) or unreadable
static bool log_entry(uint16_t at, uint16_t i, uint16_t *sector, uint32_t *crc)
{
	uint8_t e[LOG_ENTRY];
	if (!rd(sector_at(cur.t[CPSTORE_LOG].first + at) + LOG_HDR + i * LOG_ENTRY, e, LOG_ENTRY)) {
		return false;
	}
	*sector = get16(e);
	*crc = get32(&e[4]);
	return entry_check(*sector, *crc) == get16(&e[2]);
}

static bool has_sum(uint16_t n)
{
	static const uint8_t none[] = { CPSTORE_SUMS, CPSTORE_LOG, CPSTORE_CONTACT_EDITED, CPSTORE_REDO };
	for (unsigned i = 0; i < sizeof(none); i++) {
		const table_t *t = &cur.t[none[i]];
		if (n >= t->first && n < t->first + t->sectors) {
			return false;
		}
	}
	return n != 0 && n < cur.used;
}

// Whether crc is one of the last two on record for sector n (last_only: the last)
static bool sum_ok(uint16_t n, uint32_t crc, bool last_only)
{
	const unsigned most = last_only ? 1u : 2u;
	uint16_t at = 0, count = 0, s;
	uint32_t gen = 0, c;
	unsigned seen = 0;
	if (log_find(&at, &gen, &count)) {
		while (count-- > 0 && seen < most) {
			if (log_entry(at, count, &s, &c) && s == n) {
				if (c == crc) {
					return true;
				}
				seen++;
			}
		}
	}
	uint8_t e[4];
	return seen < most && rd(sector_at(cur.t[CPSTORE_SUMS].first) + n * 4u, e, 4) && get32(e) == crc;
}

bool cpstore_sector_ok(uint16_t n)
{
	uint32_t crc;
	storage_lock();
	bool ok = open_ && n < cur.used && (!has_sum(n) || (sector_crc(sector_at(n), 0, NULL, 0, &crc) && sum_ok(n, crc, false)));
	storage_unlock();
	return ok;
}

static bool log_put(uint32_t a, uint16_t sector, uint32_t crc)
{
	uint8_t e[LOG_ENTRY];
	put16(e, sector);
	put16(&e[2], entry_check(sector, crc));
	put32(&e[4], crc);
	return wr(a, e, sizeof(e));
}

// A log sector with room: the one in use, or the next with the last CRC of each sector carried over. *a: its free entry
static bool log_room(uint32_t *a)
{
	const table_t *l = &cur.t[CPSTORE_LOG];
	uint16_t at = 0, count = 0, n = 0, s;
	uint32_t gen = 0, crc;
	uint8_t done[CPSTORE_SECTORS / 8u] = { 0 }, h[LOG_HDR];
	bool have = log_find(&at, &gen, &count);
	if (have && count < LOG_ENTRIES) {
		*a = sector_at(l->first + at) + LOG_HDR + count * LOG_ENTRY;
		return true;
	}
	uint16_t next = have ? (uint16_t)((at + 1u) % l->sectors) : 0;
	uint32_t to = sector_at(l->first + next);
	if (!board.flash->erase(to)) {
		return false;
	}
	while (have && count-- > 0) {
		if (!log_entry(at, count, &s, &crc) || s >= cur.used || (done[s / 8u] & (1u << (s % 8u))) != 0) {
			continue;
		}
		done[s / 8u] |= (uint8_t)(1u << (s % 8u));
		// What the sector holds, when that is one of its two CRCs (a write cut short left the older); a damaged
		// one keeps its last, so it stays known as damaged
		uint32_t is;
		if (sector_crc(sector_at(s), 0, NULL, 0, &is) && sum_ok(s, is, false)) {
			crc = is;
		}
		if (!log_put(to + LOG_HDR + n++ * LOG_ENTRY, s, crc)) {
			return false;
		}
	}
	put32(h, gen + 1u);
	put32(&h[4], ~(gen + 1u));
	*a = to + LOG_HDR + n * LOG_ENTRY;
	return wr(to, h, sizeof(h)) && n < LOG_ENTRIES;
}

// ── Contacts ──

uint16_t cpstore_edited(uint16_t k)
{
	uint8_t e[2];
	return cpstore_read(CPSTORE_CONTACT_EDITED, k, 0, e, 2) && get16(e) != 0xFFFFu ? get16(e) : 0;
}

// Contact number (from 1) in the edited ones; false when there is no room
static bool edited_add(uint16_t number)
{
	uint16_t k = 0, n;
	uint8_t e[2];
	while ((n = cpstore_edited(k)) != 0) {
		if (n == number) {
			return true;
		}
		k++;
	}
	put16(e, number);
	return k < cpstore_capacity(CPSTORE_CONTACT_EDITED) && wr(record_at(&cur.t[CPSTORE_CONTACT_EDITED], k), e, 2);
}

bool cpstore_index_at(uint16_t pos, uint32_t *key, uint16_t *number)
{
	uint8_t e[6];
	if (!cpstore_read(CPSTORE_CONTACT_INDEX, pos, 0, e, sizeof(e)) || get32(e) == 0xFFFFFFFFu) {
		return false;
	}
	*key = get32(e);
	*number = get16(&e[4]);
	return true;
}

uint16_t cpstore_index_find(uint32_t key)
{
	uint16_t lo = 0, hi = cpstore_capacity(CPSTORE_CONTACT_INDEX), n;
	uint32_t k;
	while (lo < hi) {
		uint16_t mid = (uint16_t)(lo + (hi - lo) / 2u);
		if (cpstore_index_at(mid, &k, &n) && k < key) {
			lo = (uint16_t)(mid + 1u);
		} else {
			hi = mid;
		}
	}
	return lo;
}

// ── Edits ──

uint32_t cpstore_addr(cpstore_type_t t, uint16_t n)
{
	return n < cpstore_capacity(t) ? record_at(&cur.t[t], n) : 0;
}

bool cpstore_holds(uint32_t addr)
{
	return open_ && addr >= cur.base && addr - cur.base < cur.used * SECTOR;
}

// The table that has the sector of addr, CPSTORE_TYPES none
static uint8_t table_at(uint32_t addr)
{
	uint32_t s = (addr - cur.base) / SECTOR;
	uint8_t t = 1;
	while (t < CPSTORE_TYPES && (cur.t[t].sectors == 0 || s < cur.t[t].first || s >= (uint32_t)cur.t[t].first + cur.t[t].sectors)) {
		t++;
	}
	return t;
}

// Whether an edit may write there: a table that isn't the store's own
static bool editable(uint32_t addr, uint8_t *t)
{
	*t = cpstore_holds(addr) && storage_ready() ? table_at(addr) : (uint8_t)CPSTORE_TYPES;
	return *t < CPSTORE_TYPES && has_sum((uint16_t)((addr - cur.base) / SECTOR)) && *t != CPSTORE_CONTACT_INDEX;
}

// The CRC a sector will have on record before it is rewritten. A damaged sector isn't edited: its new CRC would make the
// damage look right
static bool log_edit(uint16_t sector, uint32_t is, uint32_t crc)
{
	uint32_t slot;
	// After an edit that was cut short or failed, the CRC of what the sector holds is on record first: it must be
	// one of the last two when this edit is cut short as well
	return sum_ok(sector, is, false) &&
	       (sum_ok(sector, is, true) || (log_room(&slot) && log_put(slot, sector, is))) && log_room(&slot) &&
	       log_put(slot, sector, crc);
}

bool cpstore_write_addr(uint32_t addr, const void *buf, uint32_t len)
{
	uint8_t t;
	uint32_t crc, is;
	storage_lock();
	bool ok = editable(addr, &t) && len != 0 && addr % SECTOR + len <= SECTOR;
	if (ok) {
		uint16_t sector = (uint16_t)((addr - cur.base) / SECTOR);
		ok = sector_crc(sector_at(sector), 0, NULL, 0, &is) && sector_crc(sector_at(sector), addr % SECTOR, buf, len, &crc);
		if (ok && is != crc) {
			uint32_t n = (uint32_t)(sector - cur.t[t].first) * cur.t[t].per + addr % SECTOR / cur.t[t].rec;
			// (the index is by ID: what is after the 24 bytes of the contact itself doesn't change it)
			ok = (t != CPSTORE_CONTACTS || addr % SECTOR % cur.t[t].rec >= 24u || edited_add((uint16_t)(n + 1u))) && log_edit(sector, is, crc) &&
			     storage_write(addr, buf, len);
		} else if (ok) {
			ok = sum_ok(sector, is, false);
		}
	}
	storage_unlock();
	return ok;
}

bool cpstore_write(cpstore_type_t type, uint16_t n, uint16_t off, const void *buf, uint16_t len)
{
	storage_lock();
	bool ok = n < cpstore_capacity(type) && (uint32_t)off + len <= cur.t[type].rec &&
		  cpstore_write_addr(record_at(&cur.t[type], n) + off, buf, len);
	storage_unlock();
	return ok;
}

bool cpstore_put_sector(uint32_t addr, const uint8_t *data, bool *changed)
{
	uint8_t t;
	uint32_t is, crc = storage_crc32(0, data, SECTOR);
	storage_lock();
	bool ok = addr % SECTOR == 0 && editable(addr, &t) && t != CPSTORE_CONTACTS && sector_crc(addr, 0, NULL, 0, &is);
	if (ok && is != crc) {
		*changed = true;
		ok = log_edit((uint16_t)((addr - cur.base) / SECTOR), is, crc) && storage_sector_write(addr, data);
	}
	storage_unlock();
	return ok;
}

// ── A new codeplug ──

bool cpstore_new_begin(uint32_t a, uint32_t b, uint32_t size)
{
	storage_lock();
	new_size = 0;
	bool ok = areas_ok(a, b, size) && storage_ready() && (!open_ || cur.base == a || cur.base == b);
	if (ok) {
		new_base = open_ && cur.base == a ? b : a;
		ok = board.flash->erase(new_base);
	}
	if (ok) {
		new_size = size;
	}
	storage_unlock();
	return ok;
}

bool cpstore_new_put(uint16_t n, const uint8_t *data)
{
	storage_lock();
	uint8_t c[64];
	uint32_t at = new_base + n * SECTOR, i = 0;
	bool ok = n != 0 && n < new_size / SECTOR;
	// A sector that is so already isn't erased: most of them, when a codeplug is written again
	while (ok && i < SECTOR && rd(at + i, c, sizeof(c)) && memcmp(c, data + i, sizeof(c)) == 0) {
		i += sizeof(c);
	}
	if (ok && i < SECTOR) {
		ok = board.flash->erase(at) && wr(at, data, SECTOR);
	}
	storage_unlock();
	return ok;
}

// Whether sector s belongs to a table the header (its n bytes) says is kept without a CRC. *sums: the SUMS sector
static bool header_exempt(const uint8_t *header, uint32_t n, uint32_t s, uint32_t *sums)
{
	bool out = false;
	for (uint32_t i = CPSTORE_HDR; i + CPSTORE_ENTRY <= n; i += CPSTORE_ENTRY) {
		uint32_t type = get16(&header[i]), first = get16(&header[i + 8u]);
		if (type == CPSTORE_SUMS) {
			*sums = first;
		}
		out |= (type == CPSTORE_SUMS || type == CPSTORE_LOG || type == CPSTORE_CONTACT_EDITED || type == CPSTORE_REDO) &&
		       s >= first && s < first + get16(&header[i + 10u]);
	}
	return out;
}

int cpstore_new_step(const uint8_t *header, uint16_t len, uint16_t *at)
{
	copy_t c;
	uint8_t h[CPSTORE_HDR], e[4];
	int done = 0;
	storage_lock();
	uint32_t n = len >= CPSTORE_HDR + 4u ? get16(&header[6]) : 0, crc, sums = 0, s = *at;
	bool ok = new_size != 0 && n >= CPSTORE_HDR && n + 4u == len && n <= HDR_MAX && get32(header) == CPSTORE_MAGIC &&
		  storage_crc32(0, header, n) == get32(&header[n]);
	uint32_t used = ok ? get16(&header[12]) : 0;
	(void)header_exempt(header, ok ? n : 0, 0, &sums);
	ok = ok && used <= new_size / SECTOR && sums != 0 && sums < used;
	if (ok && s != 0 && s < used) {
		ok = header_exempt(header, n, s, &sums) || (rd(new_base + sums * SECTOR + s * 4u, e, 4) &&
		     sector_crc(new_base + s * SECTOR, 0, NULL, 0, &crc) && crc == get32(e));
	} else if (ok && s >= used) {
		memcpy(h, header, sizeof(h));
		put32(&h[8], open_ ? cur.seq + 1u : 1u);
		crc = storage_crc32(storage_crc32(0, h, sizeof(h)), &header[CPSTORE_HDR], n - CPSTORE_HDR);
		put32(e, crc);
		// The magic last: until it is there this is no codeplug
		ok = wr(new_base + 4u, &h[4], CPSTORE_HDR - 4u) && wr(new_base + CPSTORE_HDR, &header[CPSTORE_HDR], n - CPSTORE_HDR) &&
		     wr(new_base + n, e, 4) && wr(new_base, h, 4) && load(new_base, new_size, &c);
		if (ok) {
			cur = c;
			open_ = true;
			done = 1;
		} else {
			board.flash->erase(new_base);	// a header that didn't take
		}
	}
	*at = (uint16_t)(s + 1u);
	if (!ok || done != 0) {
		new_size = 0;
	}
	storage_unlock();
	return ok ? done : -1;
}

bool cpstore_new_commit(const uint8_t *header, uint16_t len)
{
	uint16_t at = 0;
	int r;
	while ((r = cpstore_new_step(header, len, &at)) == 0) {
	}
	return r > 0;
}

uint32_t cpstore_sector_addr(uint32_t n)
{
	return cur.base + n * SECTOR;
}

uint16_t cpstore_used(void)
{
	return open_ ? cur.used : 0;
}

#endif
