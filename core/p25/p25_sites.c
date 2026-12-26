// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Site memory (p25_sites.h, docs/spec/p25-sites.md). A save writes the whole list into the next sector of its area, the
// header last, so a cut leaves the list before it and every sector is erased once a round
#include "config.h"
#if CONFIG_P25_SITES
#include <string.h>
#include "p25/p25_sites.h"
#include "storage/storage.h"

#define MAGIC		0x54495352u	// bytes 52 53 49 54, "RSIT"
#define REC		16u		// a record's bytes, and the header's
#define F_NEAR		0x01u		// a neighbor of the site held at the save
#define NEW_MAX		32u		// noted since the start, or the last save

typedef struct {
	uint32_t magic, seq;
	uint16_t count;
	uint8_t version, unused;
	uint32_t crc;			// the 12 bytes before it, then the records
} head_t;

typedef struct {
	uint32_t net;			// WACN << 12 | system ID
	uint32_t hz;
	uint8_t rfss, site;
	int8_t dbm;
	uint8_t flags;
	uint32_t unused;
} rec_t;
_Static_assert(sizeof(head_t) == REC && sizeof(rec_t) == REC, "the stored layout");
_Static_assert(REC + P25_SITES_MAX * REC <= STORAGE_SECTOR, "the list fits one sector");

// Noted in RAM: the site held at [0], then the newest first
typedef struct {
	uint32_t net, hz;
	uint8_t rfss, site;
	int8_t dbm;
	uint8_t flags;
} note_t;
static note_t notes[NEW_MAX];
static volatile uint8_t nnotes;
static volatile bool fresh;		// something noted that no save has looked at
static volatile bool hold;		// the housekeeping task reads the notes: nothing is noted meanwhile
static volatile bool enabled = true, forget;
static bool saved_once;
static uint32_t t_saved;

static bool looked;			// the area was looked through since the start
static uint16_t cur;			// the sector with the newest list, NONE: there is none
static uint32_t seq;
static uint16_t stored;
#define NONE		0xFFFFu

void p25_sites_enable(bool on) { enabled = on; }
uint16_t p25_sites_count(void) { return stored; }
void p25_sites_forget(void) { forget = true; }

static bool same(const note_t *a, const note_t *b)
{
	return a->net == b->net && a->hz == b->hz && a->rfss == b->rfss && a->site == b->site;
}

void p25_sites_note(const p25_site_mem_t *s, bool here)
{
	if (!enabled || hold || forget || s->hz == 0 || s->wacn > 0xFFFFFu || s->sysid > 0xFFFu)
		return;
	note_t n = { .net = s->wacn << 12 | s->sysid, .hz = s->hz, .rfss = s->rfss, .site = s->site,
		     .dbm = here ? s->dbm : 0, .flags = here ? 0 : F_NEAR };
	uint8_t i = 0, count = nnotes;
	while (i < count && !same(&notes[i], &n))
		i++;
	if (i < count) {
		if (!here) {
			// Known: a neighbor again (a site heard before keeps its level)
			if (!(notes[i].flags & F_NEAR) && i != 0)
				notes[i].flags |= F_NEAR;
			return;
		}
		if (n.dbm == 0)
			n.dbm = notes[i].dbm;
		if (i == 0) {
			notes[0].dbm = n.dbm;
			return;
		}
	} else {
		if (count == NEW_MAX) {
			// Full: a neighbor never heard goes first, from the oldest; else the oldest
			i = NEW_MAX - 1u;
			while (i > 0 && !(notes[i].flags & F_NEAR && notes[i].dbm == 0))
				i--;
			if (i == 0) {
				if (!here)
					return;
				i = NEW_MAX - 1u;
			}
		} else {
			nnotes = (uint8_t)(count + 1u);
		}
	}
	// To the front, or (a neighbor) just after the site held: the ones between move one down
	uint8_t at = here || i == 0 ? 0 : 1;
	memmove(&notes[at + 1], &notes[at], (size_t)(i - at) * sizeof notes[0]);
	notes[at] = n;
	if (here)	// another site: the neighbors noted were the last one's, unless it names them too
		for (uint8_t k = 1; k < nnotes; k++)
			notes[k].flags &= (uint8_t)~F_NEAR;
	fresh = true;
}

// --- The flash (under storage_lock) ---

static uint32_t area(uint16_t *sectors)
{
	const hal_flash_map_t *m = storage_map();
	if (m == NULL || m->sites_size < 2u * STORAGE_SECTOR || !storage_ready())
		return 0;
	*sectors = (uint16_t)(m->sites_size / STORAGE_SECTOR);
	return m->sites_addr;
}

static bool rd(uint32_t addr, void *buf, uint32_t len) { return board.flash->read(addr, buf, len); }

#define CHUNK	8u	// records read at once

static uint32_t crc_of(uint32_t addr, const head_t *h)
{
	rec_t r[CHUNK];
	uint32_t crc = storage_crc32(0, h, 12);
	for (uint16_t i = 0; i < h->count; i += CHUNK) {
		uint16_t n = (uint16_t)(h->count - i < (int)CHUNK ? h->count - i : (int)CHUNK);
		if (!rd(addr + REC + i * REC, r, n * REC))
			return ~h->crc;
		crc = storage_crc32(crc, r, n * REC);
	}
	return crc;
}

static bool whole(uint32_t addr, head_t *h)
{
	return rd(addr, h, sizeof *h) && h->magic == MAGIC && h->version == 1 && h->count <= P25_SITES_MAX &&
	       crc_of(addr, h) == h->crc;
}

static void look(uint32_t base, uint16_t sectors)
{
	if (looked)
		return;
	looked = true;
	cur = NONE;
	stored = 0;
	for (uint16_t i = 0; i < sectors; i++) {
		head_t h;
		if (whole(base + i * STORAGE_SECTOR, &h) && (cur == NONE || (int32_t)(h.seq - seq) > 0)) {
			cur = i;
			seq = h.seq;
			stored = h.count;
		}
	}
}

static bool find_note(const rec_t *r, uint8_t *at)
{
	note_t n = { .net = r->net, .hz = r->hz, .rfss = r->rfss, .site = r->site };
	for (uint8_t i = 0; i < nnotes; i++)
		if (same(&notes[i], &n)) {
			*at = i;
			return true;
		}
	return false;
}

typedef struct {
	uint32_t addr, crc;
	uint16_t count;
	bool ok;
} out_t;

static void put(out_t *o, const rec_t *r)
{
	if (!o->ok || o->count >= P25_SITES_MAX)
		return;
	o->ok = board.flash->write(o->addr + REC + o->count * REC, r, REC);
	o->crc = storage_crc32(o->crc, r, REC);
	o->count++;
}

static void put_note(out_t *o, const note_t *n)
{
	rec_t r = { .net = n->net, .hz = n->hz, .rfss = n->rfss, .site = n->site, .dbm = n->dbm, .flags = n->flags,
		    .unused = 0xFFFFFFFFu };
	put(o, &r);
}

// The records' CRC starts with the header's first 12 bytes, which hold the count: counted before it is written
static uint16_t kept(uint32_t from, uint16_t count)
{
	rec_t r[CHUNK];
	uint16_t k = 0;
	uint8_t at;
	for (uint16_t i = 0; i < count; i += CHUNK) {
		uint16_t n = (uint16_t)(count - i < (int)CHUNK ? count - i : (int)CHUNK);
		if (!rd(from + REC + i * REC, r, n * REC))
			return k;
		for (uint16_t j = 0; j < n; j++)
			k = (uint16_t)(k + !find_note(&r[j], &at));
	}
	return k;
}

// The notes and the stored list merged into sector to
static bool write_list(uint32_t to, uint32_t from, uint16_t count)
{
	uint8_t n = nnotes;
	uint32_t total = n + (uint32_t)kept(from, count);
	head_t h = { .magic = MAGIC, .seq = seq + 1u, .version = 1, .unused = 0xFF,
		     .count = (uint16_t)(total < P25_SITES_MAX ? total : P25_SITES_MAX) };
	out_t o = { .addr = to, .ok = board.flash->erase(to) };
	o.crc = storage_crc32(0, &h, 12);
	if (n)
		put_note(&o, &notes[0]);
	// Its neighbors, then the ones heard before it, then the rest as stored: each group the strongest first where the
	// levels are known (a level is negative; 0, never heard, goes last)
	for (uint8_t near = 1; near != 0xFF; near--) {
		int last = -200;
		for (int left = 1; left;) {	// by level, from the strongest: a pass per level present
			int best = -1000;
			for (uint8_t i = 1; i < n; i++) {
				int lv = notes[i].dbm ? notes[i].dbm : -199;
				if (((notes[i].flags & F_NEAR) != 0) == (near != 0) && (last == -200 || lv < last) && lv > best)
					best = lv;
			}
			left = best > -1000;
			for (uint8_t i = 1; left && i < n; i++) {
				int lv = notes[i].dbm ? notes[i].dbm : -199;
				if (((notes[i].flags & F_NEAR) != 0) == (near != 0) && lv == best)
					put_note(&o, &notes[i]);
			}
			last = best;
		}
	}
	rec_t r[CHUNK];
	uint8_t at;
	for (uint16_t i = 0; i < count && o.ok; i += CHUNK) {
		uint16_t k = (uint16_t)(count - i < (int)CHUNK ? count - i : (int)CHUNK);
		o.ok = rd(from + REC + i * REC, r, k * REC);
		for (uint16_t j = 0; j < k; j++) {
			if (find_note(&r[j], &at))
				continue;
			r[j].flags = 0;
			put(&o, &r[j]);
		}
	}
	h.crc = o.crc;
	head_t back;
	return o.ok && o.count == h.count && board.flash->write(to, &h, sizeof h) && whole(to, &back) &&
	       back.seq == h.seq && back.crc == h.crc;
}

// Whether the notes say nothing new: the site held is the first stored, and every one of them is stored. A level kept
// there is taken over by a note that has none
static bool nothing_new(uint32_t from, uint16_t count)
{
	rec_t r[CHUNK];
	uint8_t at, found = 0;
	bool first = false;
	for (uint16_t i = 0; i < count; i += CHUNK) {
		uint16_t n = (uint16_t)(count - i < (int)CHUNK ? count - i : (int)CHUNK);
		if (!rd(from + REC + i * REC, r, n * REC))
			return false;
		for (uint16_t j = 0; j < n; j++) {
			if (!find_note(&r[j], &at))
				continue;
			found++;
			if (notes[at].dbm == 0)
				notes[at].dbm = r[j].dbm;
			first |= i + j == 0 && at == 0;
		}
	}
	return first && found >= nnotes;
}

static void save(void)
{
	uint16_t sectors;
	hold = true;
	storage_lock();
	uint32_t base = area(&sectors);
	if (base != 0) {
		look(base, sectors);
		uint32_t from = cur != NONE ? base + cur * STORAGE_SECTOR : base;
		uint16_t count = cur != NONE ? stored : 0;
		fresh = false;
		if (nnotes && !nothing_new(from, count)) {
			// The next sector; one that doesn't take the list is passed over
			for (uint8_t t = 1; t <= 3 && t < sectors; t++) {
				uint16_t to = (uint16_t)((cur != NONE ? cur + t : t - 1u) % sectors);
				if (write_list(base + to * STORAGE_SECTOR, from, count)) {
					uint32_t total = nnotes + (uint32_t)kept(from, count);
					stored = (uint16_t)(total < P25_SITES_MAX ? total : P25_SITES_MAX);
					cur = to;
					seq++;
					break;
				}
			}
		}
	}
	storage_unlock();
	hold = false;
}

static void forget_all(void)
{
	uint16_t sectors;
	hold = true;
	storage_lock();
	uint32_t base = area(&sectors);
	if (base != 0) {
		look(base, sectors);
		// The oldest first, so a cut leaves the newest and not one from before it
		for (uint16_t k = 1; k <= sectors; k++) {
			uint32_t a = base + (uint32_t)((cur != NONE ? cur + k : k) % sectors) * STORAGE_SECTOR;
			uint32_t magic;
			if (rd(a, &magic, sizeof magic) && magic == MAGIC)
				board.flash->erase(a);
		}
		cur = NONE;
		stored = 0;
	}
	nnotes = 0;
	fresh = false;
	storage_unlock();
	forget = false;
	hold = false;
}

void p25_sites_poll(uint32_t now, bool busy)
{
	if (busy)
		return;
	if (forget)
		forget_all();
	if (!looked) {
		uint16_t sectors;
		storage_lock();
		uint32_t base = area(&sectors);
		if (base != 0)
			look(base, sectors);
		storage_unlock();
	}
	if (!fresh || !enabled)
		return;
	if (!saved_once) {	// the first save comes sooner: a site held a minute
		saved_once = true;
		t_saved = now - P25_SITES_SAVE_MS + P25_SITES_FIRST_MS;
	}
	if ((uint32_t)(now - t_saved) < P25_SITES_SAVE_MS)
		return;
	t_saved = now;
	save();
}

void p25_sites_flush(void)
{
	if (fresh && enabled && !forget)
		save();
}

static bool add(uint32_t *hz, uint8_t *n, uint8_t max, uint32_t f)
{
	for (uint8_t i = 0; i < *n; i++)
		if (hz[i] == f)
			return true;
	if (*n >= max)
		return false;
	hz[(*n)++] = f;
	return true;
}

uint8_t p25_sites_list(uint32_t wacn, uint16_t sysid, uint32_t *hz, uint8_t max)
{
	bool any_w = wacn == 0 || wacn > 0xFFFFFu, any_s = sysid == 0 || sysid > 0xFFFu;
	uint32_t mask = (any_w ? 0 : 0xFFFFF000u) | (any_s ? 0 : 0xFFFu);
	uint32_t net = ((any_w ? 0 : wacn << 12) | (any_s ? 0 : sysid)) & mask;
	uint8_t n = 0;
	uint16_t sectors;
	if (!enabled || forget || mask == 0)
		return 0;
	storage_lock();		// (the notes don't move meanwhile: the caller is the task that lets the follower run)
	for (uint8_t near = 1; near != 0xFF; near--)	// the site held and its neighbors, then the others heard since
		for (uint8_t i = 0; i < nnotes; i++)
			if ((notes[i].net & mask) == net && (i == 0 || (notes[i].flags & F_NEAR)) == (near != 0))
				add(hz, &n, max, notes[i].hz);
	uint32_t base = area(&sectors);
	if (base != 0) {
		look(base, sectors);
		rec_t r[CHUNK];
		bool room = true;
		for (uint16_t i = 0; cur != NONE && room && i < stored; i += CHUNK) {
			uint16_t k = (uint16_t)(stored - i < (int)CHUNK ? stored - i : (int)CHUNK);
			if (!rd(base + cur * STORAGE_SECTOR + REC + i * REC, r, k * REC))
				break;
			for (uint16_t j = 0; j < k && room; j++)
				if ((r[j].net & mask) == net)
					room = add(hz, &n, max, r[j].hz);
		}
	}
	storage_unlock();
	return n;
}

static uint16_t place(const p25_follow_cc_t *cc, uint8_t ncc, const uint32_t *more, uint16_t own, uint32_t hz)
{
	uint16_t i = 0;
	while (i < own && (i < ncc ? cc[i].hz : more[i - ncc]) != hz)
		i++;
	return i;
}

uint8_t p25_sites_order(p25_follow_cc_t *cc, uint8_t ncc, uint32_t *more, uint8_t nmore, uint8_t max,
			const uint32_t *known, uint8_t n)
{
	const uint16_t own = (uint16_t)(ncc + nmore);
	if (ncc == 0)
		return nmore;
	for (uint8_t i = 0; i < ncc; i++)
		if (cc[i].hz == 0)
			return nmore;
	for (uint8_t k = 0; k < n && nmore < max; k++)
		if (place(cc, ncc, more, own, known[k]) == own)
			more[nmore++] = known[k];
	// The known ones to the front, the last of them first; the others keep their order
	for (uint8_t k = n; k-- > 0;) {
		uint16_t i = place(cc, ncc, more, own, known[k]);
		if (i == own || i == 0)
			continue;
		p25_follow_cc_t e = { .hz = known[k], .site = 0xFF };
		if (i < ncc) {
			e = cc[i];
		} else {
			memmove(&more[1], &more[0], (size_t)(i - ncc) * sizeof more[0]);
			more[0] = cc[ncc - 1u].hz;
			i = (uint16_t)(ncc - 1u);
		}
		memmove(&cc[1], &cc[0], i * sizeof cc[0]);
		cc[0] = e;
	}
	return nmore;
}
#endif
