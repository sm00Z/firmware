// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// Call recordings (callrec.h). A sector is 16 pages of 256 bytes, each with its own header and checksum, written in order
// and never changed but for the marks. A call is its voice pages and one page that ends it and says what it was; a call
// without that page (a power cut) is none. Sectors are used in the order of their addresses, over and over; the lap in a
// page's header is the round it was written in, so (lap, address) is the order in time whatever was skipped.
// Analog calls (CONFIG_FM_RECORD) have a ring of their own, the end of the area, so neither kind makes room for the other
#include "config.h"
#if CONFIG_CALL_RECORD
#include "storage/callrec.h"
#include <string.h>
#include "board.h"
#include "storage/storage.h"

#define SECTOR		STORAGE_SECTOR
#define PAGE		256u
#define PAGES		(SECTOR / PAGE)
#define HDR		16u
#define ROOM		(PAGE - HDR)
#define MAGIC		0xC5u
#define MAGIC_ANALOG	0xC6u		// in the analog calls' ring
#define RINGS		(CONFIG_FM_RECORD ? 2u : 1u)
#define RING_MIN	16u		// sectors, when it has any
#define KIND_END	3u		// else the codec of the frames in the page
#define AHEAD		4u		// sectors kept erased for the next call: 30 s of P25, 45 s of DMR
#define SCAN_STEP	64u		// sectors a poll looks through at the start
#define NONE		0xFFFFu

// The end page's marks, the only bytes changed later (bits go from 1 to 0): an odd number of zeros in the first 4 bytes
// means locked, so a call can be locked and unlocked 16 times
#define MARK_LOCK	(PAGE - 8u)
#define MARK_DEL	(PAGE - 4u)
#define CRC_LEN		(PAGE - 8u)

enum { Q_START = 0xF0, Q_FRAME, Q_LOST, Q_END, Q_DROP };
#define Q_INFO		28u
#define Q_KEEP		80u		// room frames leave for what starts and ends calls

typedef struct { uint8_t kind, n; uint32_t lap, call; } hdr_t;

// The queue: head by the voice path's task, tail by the housekeeping task
static struct {
	uint8_t *b;
	uint16_t size;
	volatile uint16_t head, tail;
	uint8_t codec;			// of the call being put in, 0 none
	bool gap;
	uint32_t lost;
} q;

// A ring. The functions below work on the one R points at, under storage_lock
static struct ring {
	uint16_t lo[2], hi[2];		// the ranges in sectors
	uint16_t total;
	bool found;			// where to go on is known
	bool ready;			// ... and which sectors to spare
	uint16_t scan;
	uint16_t head;			// the sector being written, NONE before the first
	uint8_t page;			// its next page, PAGES when full
	uint32_t lap;
	uint16_t ahead[AHEAD];
	uint32_t ahead_lap[AHEAD];
	uint8_t nahead;
	uint16_t locked, prio, bad;
	uint32_t erases;
} rings[RINGS], *R = rings;
#define a	(*R)
static uint16_t area[4];			// both rings': the ranges in sectors, and the share in use
static uint16_t base;				// the area's first sector, bit 0 of the maps
static uint8_t share, share_used;		// percent for analog calls
static uint32_t next_call = 1;			// counts over both
static uint8_t keep[CALLREC_SECTORS_MAX / 8u];		// holds (part of) a locked call
static uint8_t spare[CALLREC_SECTORS_MAX / 8u];		// ... of a priority call
static uint8_t worn[CALLREC_SECTORS_MAX / 8u];

// The call being written
static struct {
	uint8_t codec;			// 0: none
	uint8_t ring;
	uint8_t queued;			// the codec of the frames queued, also when the call was given up
	uint8_t n;			// frames in buf
	uint16_t frames, pages;
	uint32_t first_lap;
	uint16_t first_sector;
	uint8_t first_page;
} w;
static uint8_t buf[PAGE];

static struct walk { callrec_ref_t r; uint32_t from; } older[CONFIG_FM_RECORD ? RINGS : 1u];	// callrec_prev's

static uint32_t get32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

static uint8_t frame_len(uint8_t codec) { return codec == CALLREC_IMBE ? 11u : 7u; }
static uint8_t page_frames(uint8_t codec) { return (uint8_t)((CRC_LEN - HDR) / frame_len(codec)); }

// --- Sectors ---

static bool usable(uint16_t s)
{
	return (s >= a.lo[0] && s < a.hi[0]) || (s >= a.lo[1] && s < a.hi[1]);
}
static uint16_t bit_of(uint16_t s) { return (uint16_t)(s - base); }
static uint8_t magic(void) { return R == rings ? MAGIC : MAGIC_ANALOG; }
static bool bit(const uint8_t *map, uint16_t s) { return (map[bit_of(s) / 8u] >> (bit_of(s) % 8u) & 1u) != 0; }
static void bit_set(uint8_t *map, uint16_t s, uint16_t *count)
{
	if (!bit(map, s)) {
		map[bit_of(s) / 8u] |= (uint8_t)(1u << (bit_of(s) % 8u));
		(*count)++;
	}
}

static uint16_t first_sector(void) { return a.lo[0] < a.hi[0] ? a.lo[0] : a.lo[1]; }
static uint16_t last_sector(void) { return (uint16_t)((a.lo[1] < a.hi[1] ? a.hi[1] : a.hi[0]) - 1u); }

// The sector after s, round the area; *lap goes up when it starts over
static uint16_t next_sector(uint16_t s, uint32_t *lap)
{
	if (s == last_sector()) {
		(*lap)++;
		return first_sector();
	}
	s++;
	return usable(s) ? s : a.lo[1];
}

static uint32_t page_addr(uint16_t s, uint8_t p) { return (uint32_t)s * SECTOR + p * PAGE; }

// Over all the header says, so one a power cut left half written isn't taken for a page
static uint8_t check(const uint8_t b[12])
{
	uint8_t c = 0x5A;
	for (uint8_t i = 0; i < 12; i++)
		c = i == 3 ? c : (uint8_t)((uint8_t)(c << 1 | c >> 7) ^ b[i]);
	return c;
}

static bool header(uint16_t s, uint8_t p, hdr_t *h)
{
	uint8_t b[12];
	if (!usable(s) || !board.flash->read(page_addr(s, p), b, sizeof b) || b[0] != magic() || b[1] == 0 || b[1] > KIND_END ||
	    b[3] != check(b))
		return false;
	*h = (hdr_t){ .kind = b[1], .n = b[2], .lap = get32(&b[4]), .call = get32(&b[8]) };
	return true;
}

static uint32_t page_crc(const uint8_t *b)
{
	return storage_crc32(storage_crc32(0, b, 12), b + HDR, CRC_LEN - HDR);
}

// A whole page into b: false when its checksum is wrong
static bool page_read(uint16_t s, uint8_t p, uint8_t b[PAGE])
{
	return usable(s) && board.flash->read(page_addr(s, p), b, PAGE) && b[0] == magic() && get32(&b[12]) == page_crc(b);
}

// The lap a sector was written in; 0: it holds nothing of ours
static uint32_t sector_lap(uint16_t s)
{
	hdr_t h;
	return header(s, 0, &h) ? h.lap : 0;
}

// --- The end page ---

static bool locked_mark(const uint8_t b[PAGE])
{
	uint32_t z = ~get32(&b[MARK_LOCK]);
	bool odd = false;
	for (; z != 0; z &= z - 1u)
		odd = !odd;
	return odd;
}

static void ref_of(const uint8_t b[PAGE], uint16_t s, uint8_t p, callrec_ref_t *r)
{
	const uint8_t *d = b + HDR;
	*r = (callrec_ref_t){ .call = get32(&b[8]), .lap = get32(&b[4]), .sector = s, .page = p, .first_lap = get32(&d[24]),
			      .first_sector = get16(&d[28]), .first_page = d[30], .pages = get16(&d[32]) };
}

static void info_of(const uint8_t b[PAGE], callrec_info_t *i)
{
	const uint8_t *d = b + HDR;
	*i = (callrec_info_t){ .time = get32(d), .dst = get32(&d[4]), .src = get32(&d[8]), .channel = get16(&d[12]),
			       .frames = get16(&d[14]), .codec = d[16], .flags = d[17], .prio = d[18], .rfss = d[19],
			       .site = d[20], .system = d[21], .tz = (int8_t)d[22] };
	if (locked_mark(b))
		i->flags |= CALLREC_F_LOCKED;
}

// The call's sectors in map: those between its first and its last that were written then, not the ones skipped
static uint16_t spread(const callrec_ref_t *r, uint8_t *map, uint16_t *count)
{
	uint16_t s = r->first_sector, more = 0;
	uint32_t lap = r->first_lap;
	for (uint16_t k = 0; k <= a.total && usable(s); k++) {
		if (sector_lap(s) == lap && !bit(map, s)) {
			more++;
			if (count != NULL)
				bit_set(map, s, count);
		}
		if (s == r->sector)
			break;
		s = next_sector(s, &lap);
	}
	return more;
}

// Its first page is still there, so all of it is
static bool whole(const callrec_ref_t *r)
{
	hdr_t h;
	return header(r->first_sector, r->first_page, &h) && h.call == r->call && h.lap == r->first_lap;
}

// --- Where to go on, and which sectors to spare ---

static bool blank(uint16_t s, uint8_t from)
{
	uint8_t b[64];
	for (uint32_t at = page_addr(s, from); at < page_addr(s, PAGES); at += sizeof b) {
		if (!board.flash->read(at, b, sizeof b))
			return false;
		for (uint8_t i = 0; i < sizeof b; i++)
			if (b[i] != 0xFF)
				return false;
	}
	return true;
}

static void scan_start(void)
{
	a.found = a.ready = false;
	a.scan = first_sector();
	a.nahead = 0;
	a.head = NONE;
	a.page = PAGES;
	a.lap = 1;
	a.locked = a.prio = 0;
}

// The newest sector: the highest lap's highest address, by the first headers. One whose first page isn't whole (a power cut
// in it, or something that isn't ours) isn't it: the next lower is looked for
static void find_head(void)
{
	uint32_t best = 0, below_lap = UINT32_MAX, dummy = 0;
	uint16_t below = 0;
	for (uint8_t tries = 0; tries < 8u; tries++) {
		uint16_t s = first_sector();
		best = 0;
		for (uint16_t k = 0; k < a.total; k++, s = next_sector(s, &dummy)) {
			uint32_t lap = sector_lap(s);
			if (lap >= best && lap != 0 && (lap < below_lap || (lap == below_lap && s < below))) {
				best = lap;
				a.head = s;
			}
		}
		if (best == 0 || page_read(a.head, 0, buf))
			break;
		below_lap = best;
		below = a.head;
		best = 0;
	}
	a.found = true;
	if (best == 0) {
		a.head = NONE;
		return;
	}
	a.lap = best;
	a.page = 0;
	for (uint8_t p = 0; p < PAGES; p++) {
		hdr_t h;
		if (header(a.head, p, &h) && h.call >= next_call && page_read(a.head, p, buf))
			next_call = h.call + 1u;
	}
	for (uint8_t p = PAGES; p-- > 0 && a.page == 0;)	// after the last page anything was put in, whole or not
		if (!blank(a.head, p))
			a.page = (uint8_t)(p + 1u);
}

// Sectors of locked and priority calls. SCAN_STEP a call; the last one makes it ready
static void scan_step(void)
{
	for (uint16_t k = 0; k < SCAN_STEP; k++) {
		for (uint8_t p = 0; p < PAGES; p++) {
			hdr_t h;
			uint8_t b[PAGE];
			callrec_ref_t r;
			callrec_info_t i;
			if (!header(a.scan, p, &h)) {
				if (p == 0)
					break;
				continue;
			}
			if (h.kind != KIND_END || !page_read(a.scan, p, b))
				continue;
			ref_of(b, a.scan, p, &r);
			info_of(b, &i);
			if (b[MARK_DEL] != 0xFF || !whole(&r))
				continue;
			if (i.flags & CALLREC_F_LOCKED)
				spread(&r, keep, &a.locked);
			if (i.prio == 1)
				spread(&r, spare, &a.prio);
		}
		if (a.scan == last_sector()) {
			a.ready = true;
			return;
		}
		uint32_t dummy = 0;
		a.scan = next_sector(a.scan, &dummy);
	}
}

// --- Writing ---

// One more sector erased for what comes: the next one that isn't spared. False: none could be
static bool erase_ahead(void)
{
	uint32_t lap = a.nahead != 0 ? a.ahead_lap[a.nahead - 1u] : a.lap;
	uint16_t s = a.nahead != 0 ? a.ahead[a.nahead - 1u] : a.head;

	for (uint16_t k = 0; k < a.total; k++) {
		s = s == NONE ? first_sector() : next_sector(s, &lap);
		bool taken = s == a.head || bit(worn, s) || bit(keep, s);
		for (uint8_t i = 0; i < a.nahead; i++)
			taken |= s == a.ahead[i];
		if (taken)
			continue;
		// A priority call's sector stays one round, while they take no more than a quarter of the space
		if (bit(spare, s) && a.prio <= a.total / 4u && sector_lap(s) + 1u == lap)
			continue;
		if (!blank(s, 0)) {
			a.erases++;
			if (!board.flash->erase(page_addr(s, 0)) || !blank(s, 0)) {
				bit_set(worn, s, &a.bad);
				continue;
			}
		}
		if (bit(spare, s)) {
			spare[bit_of(s) / 8u] &= (uint8_t)~(1u << (bit_of(s) % 8u));
			a.prio--;
		}
		a.ahead[a.nahead] = s;
		a.ahead_lap[a.nahead++] = lap;
		return true;
	}
	return false;
}

static bool take_sector(void)
{
	if (a.nahead == 0 && (!a.ready || !erase_ahead()))
		return false;
	a.head = a.ahead[0];
	a.lap = a.ahead_lap[0];
	a.page = 0;
	a.nahead--;
	memmove(&a.ahead[0], &a.ahead[1], a.nahead * sizeof a.ahead[0]);
	memmove(&a.ahead_lap[0], &a.ahead_lap[1], a.nahead * sizeof a.ahead_lap[0]);
	return true;
}

// buf as the next page. False: no sector to put it in
static bool put_page(uint8_t kind, uint8_t n)
{
	for (uint8_t tries = 0; tries < 4u; tries++) {
		if (a.page >= PAGES && !take_sector())
			return false;
		if (kind == KIND_END && w.pages == 0)
			return false;
		if (w.pages == 0) {
			w.first_lap = a.lap;
			w.first_sector = a.head;
			w.first_page = a.page;
		}
		buf[0] = magic();
		buf[1] = kind;
		buf[2] = n;
		put32(&buf[4], a.lap);
		put32(&buf[8], next_call);
		buf[3] = check(buf);
		put32(&buf[12], page_crc(buf));
		uint32_t at = page_addr(a.head, a.page++);
		bool ok = board.flash->write(at, buf, PAGE);
		uint8_t back[64];
		for (uint32_t o = 0; ok && o < PAGE; o += sizeof back)
			ok = board.flash->read(at + o, back, sizeof back) && memcmp(back, &buf[o], sizeof back) == 0;
		if (ok) {
			w.pages++;
			return true;
		}
		// A page that doesn't hold: the rest of the sector isn't used, what it has already stays
		bit_set(worn, a.head, &a.bad);
		a.page = PAGES;
	}
	return false;
}

static bool put_frames(void)
{
	bool ok = w.n == 0 || put_page(w.codec, w.n);
	w.n = 0;
	memset(buf, 0xFF, sizeof buf);
	return ok;
}

static void call_start(uint8_t codec)
{
	R = &rings[(codec & CALLREC_ANALOG) != 0 && RINGS > 1u ? RINGS - 1u : 0];
	codec &= (uint8_t)~CALLREC_ANALOG;
	memset(&w, 0, sizeof w);
	w.ring = (uint8_t)(R - rings);
	w.queued = codec;
	w.codec = a.total != 0 ? codec : 0;
	memset(buf, 0xFF, sizeof buf);
}

static void call_frame(const uint8_t *f)
{
	if (w.codec == 0 || w.frames == UINT16_MAX)
		return;
	memcpy(&buf[HDR + w.n * frame_len(w.codec)], f, frame_len(w.codec));
	w.n++;
	w.frames++;
	if (w.n == page_frames(w.codec) && !put_frames())
		w.codec = 0;		// nowhere to put it: the call is given up
}

static void call_end(const uint8_t *info)
{
	if (w.codec == 0 || w.frames == 0 || !put_frames()) {
		w.codec = 0;
		return;
	}
	uint8_t *d = buf + HDR;
	memcpy(d, info, Q_INFO);
	put16(&d[14], w.frames);
	d[16] = w.codec;
	put32(&d[24], w.first_lap);
	put16(&d[28], w.first_sector);
	d[30] = w.first_page;
	put16(&d[32], w.pages);
	if (put_page(KIND_END, 0)) {
		if (d[18] == 1u) {
			callrec_ref_t r = { .first_lap = w.first_lap, .first_sector = w.first_sector, .sector = a.head };
			spread(&r, spare, &a.prio);
		}
		next_call++;
	}
	w.codec = 0;
}

// --- The queue ---

static uint16_t q_used(uint16_t head, uint16_t tail) { return (uint16_t)(head >= tail ? head - tail : q.size - tail + head); }

static bool q_put(uint8_t tag, const uint8_t *d, uint8_t n, uint16_t leave)
{
	uint16_t h = q.head;
	if (q.b == NULL || q_used(h, __atomic_load_n(&q.tail, __ATOMIC_ACQUIRE)) + n + 1u + leave >= q.size)
		return false;
	for (uint8_t i = 0; i <= n; i++) {
		q.b[h] = i == 0 ? tag : d[i - 1u];
		h = h + 1u == q.size ? 0 : (uint16_t)(h + 1u);
	}
	__atomic_store_n(&q.head, h, __ATOMIC_RELEASE);
	return true;
}

static void q_take(uint8_t *d, uint8_t n)
{
	uint16_t t = q.tail;
	for (uint8_t i = 0; i < n; i++) {
		d[i] = q.b[t];
		t = t + 1u == q.size ? 0 : (uint16_t)(t + 1u);
	}
	__atomic_store_n(&q.tail, t, __ATOMIC_RELEASE);
}

void callrec_start(uint8_t codec)
{
	q.gap = false;
	q.codec = q_put(Q_START, &codec, 1, 0) ? codec : 0;
}

bool callrec_frame(const uint8_t *f)
{
	if (q.codec == 0)
		return false;
	if (!(f != NULL ? q_put(Q_FRAME, f, frame_len(q.codec & (uint8_t)~CALLREC_ANALOG), Q_KEEP) : q_put(Q_LOST, NULL, 0, Q_KEEP))) {
		q.gap = true;
		q.lost++;
	}
	return true;
}

void callrec_end(const callrec_info_t *i)
{
	uint8_t d[Q_INFO];
	if (q.codec == 0)
		return;
	q.codec = 0;
	if (i == NULL) {
		(void)q_put(Q_DROP, NULL, 0, 0);
		return;
	}
	memset(d, 0xFF, sizeof d);
	put32(&d[0], i->time);
	put32(&d[4], i->dst);
	put32(&d[8], i->src);
	put16(&d[12], i->channel);
	d[17] = (uint8_t)((i->flags & ~(CALLREC_F_LOCKED | CALLREC_F_GAP)) | (q.gap ? CALLREC_F_GAP : 0));
	d[18] = i->prio;
	d[19] = i->rfss;
	d[20] = i->site;
	d[21] = i->system;
	d[22] = (uint8_t)i->tz;
	(void)q_put(Q_END, d, sizeof d, 0);
}

static void drain(void)
{
	R = &rings[w.ring];
	while (q.b != NULL && q.tail != __atomic_load_n(&q.head, __ATOMIC_ACQUIRE)) {
		uint8_t tag, d[Q_INFO];
		for (uint8_t i = 0; i < RINGS; i++) {
			const struct ring *r = &rings[i];
			if (r->total != 0 && (!r->found || (!r->ready && r->nahead == 0 && r->page >= PAGES)))
				return;		// soon: the area is still being looked through
		}
		q_take(&tag, 1);
		switch (tag) {
		case Q_START:
			q_take(d, 1);
			call_start(d[0]);
			break;
		case Q_FRAME:
			q_take(d, frame_len(w.queued));
			call_frame(d);
			break;
		case Q_LOST:
			memset(d, 0xFF, sizeof d);
			call_frame(d);
			break;
		case Q_END:
			q_take(d, sizeof d);
			call_end(d);
			break;
		default:
			w.codec = 0;
			break;
		}
	}
}

// --- The housekeeping task ---

void callrec_begin(uint8_t *queue, uint16_t size)
{
	memset(&q, 0, sizeof q);
	memset(rings, 0, sizeof rings);
	memset(area, 0, sizeof area);
	memset(&w, 0, sizeof w);
	memset(worn, 0, sizeof worn);
	memset(older, 0, sizeof older);
	q.b = queue;
	q.size = size;
	share = share_used = 0;
	next_call = 1;
	for (R = rings; R < rings + RINGS; R++) {
		a.head = NONE;
		a.page = PAGES;
	}
	R = rings;
}

void callrec_share(uint8_t percent) { share = RINGS > 1u && percent <= 100u ? percent : 0; }


void callrec_area(uint32_t lo1, uint32_t hi1, uint32_t lo2, uint32_t hi2)
{
	const uint16_t at[4] = { (uint16_t)(lo1 / SECTOR), (uint16_t)(hi1 / SECTOR), (uint16_t)(lo2 / SECTOR), (uint16_t)(hi2 / SECTOR) };
	if (memcmp(at, area, sizeof at) == 0 && share == share_used)
		return;
	storage_lock();
	memcpy(area, at, sizeof area);
	share_used = share;
	uint16_t n1 = at[0] < at[1] ? (uint16_t)(at[1] - at[0]) : 0, n2 = at[2] < at[3] ? (uint16_t)(at[3] - at[2]) : 0;
	uint16_t total = (uint16_t)(n1 + n2);
	base = n1 != 0 ? at[0] : at[2];
	if (total < 2u * AHEAD || (uint16_t)((n2 != 0 ? at[3] : at[1]) - 1u - base) >= CALLREC_SECTORS_MAX)
		total = 0;
	uint16_t analog = (uint16_t)((uint32_t)total * share / 100u);
	if (share != 0 && analog < RING_MIN)
		analog = total >= 2u * RING_MIN ? RING_MIN : 0;
	if (share < 100u && share != 0 && (uint16_t)(total - analog) < RING_MIN)
		analog = total >= 2u * RING_MIN ? (uint16_t)(total - RING_MIN) : 0;
	uint16_t cut = (uint16_t)(total - analog);	// sectors before the analog calls' ring
	memset(worn, 0, sizeof worn);
	memset(keep, 0, sizeof keep);
	memset(spare, 0, sizeof spare);
	memset(older, 0, sizeof older);
	w.codec = 0;			// a call being written ends here, without its end page
	w.ring = 0;
	for (uint8_t i = 0; i < RINGS; i++) {
		// Its sectors are the from-th to the to-th of the area
		uint16_t from = i == 0 ? 0 : cut, to = i == 0 ? cut : total;
		R = &rings[i];
		a.lo[0] = (uint16_t)(at[0] + (from < n1 ? from : n1));
		a.hi[0] = (uint16_t)(at[0] + (to < n1 ? to : n1));
		a.lo[1] = (uint16_t)(at[2] + (from > n1 ? from - n1 : 0));
		a.hi[1] = (uint16_t)(at[2] + (to > n1 ? to - n1 : 0));
		a.total = (uint16_t)(to - from);
		a.bad = 0;
		scan_start();
	}
	R = rings;
	storage_unlock();
}

static uint16_t sectors(void)
{
	uint16_t n = 0;
	for (uint8_t i = 0; i < RINGS; i++)
		n = (uint16_t)(n + rings[i].total);
	return n;
}

void callrec_poll(bool hold)
{
	if (hold || sectors() == 0 || !storage_ready())
		return;
	storage_lock();
	for (R = rings; R < rings + RINGS; R++) {
		if (a.total == 0)
			continue;
		if (!a.found)
			find_head();
		else if (!a.ready)
			scan_step();
	}
	drain();
	for (R = rings; R < rings + RINGS; R++)
		if (a.total != 0 && a.ready && w.codec == 0 && a.nahead < AHEAD && erase_ahead())
			break;			// between calls, one a poll
	R = rings;
	storage_unlock();
}

void callrec_flush(void)
{
	if (sectors() == 0 || !storage_ready())
		return;
	storage_lock();
	drain();
	R = rings;
	storage_unlock();
}

// --- Listing, reading, marking ---

// In the ring R
static bool ring_prev(callrec_ref_t *r, callrec_info_t *info)
{
	bool got = false;
	if (a.total == 0 || !a.found || a.head == NONE)
		return false;
	bool first = r->call == 0;
	uint32_t lap = first ? a.lap : r->lap;
	uint16_t s = first ? a.head : r->sector;
	uint8_t p = first ? PAGES : r->page;
	while (lap != 0 && usable(s)) {
		// This lap's sectors, from s down
		for (;;) {
			while (!got && sector_lap(s) == lap && p > 0) {
				uint8_t b[PAGE];
				callrec_ref_t t;
				hdr_t h;
				p--;
				if (!header(s, p, &h) || h.kind != KIND_END || h.lap != lap || !page_read(s, p, b) ||
				    b[MARK_DEL] != 0xFF)
					continue;
				ref_of(b, s, p, &t);
				if (whole(&t)) {
					*r = t;
					info_of(b, info);
					got = true;
				}
			}
			if (got || s == first_sector())
				break;
			s = s == a.lo[1] ? (uint16_t)(a.hi[0] - 1u) : (uint16_t)(s - 1u);
			p = PAGES;
		}
		if (got)
			break;
		// The next older lap anything is left of
		uint32_t before = 0, dummy = 0;
		s = first_sector();
		for (uint16_t k = 0; k < a.total; k++, s = next_sector(s, &dummy)) {
			uint32_t l = sector_lap(s);
			if (l < lap && l > before)
				before = l;
		}
		lap = before;
		s = last_sector();
		p = PAGES;
	}
	return got;
}

// The ring a call is in. Its place, or the first one's when it is in none
static struct ring *ring_of(const callrec_ref_t *r)
{
	for (R = rings; R < rings + RINGS; R++)
		if (usable(r->sector))
			return R;
	return rings;
}

static bool mark_page(const callrec_ref_t *r, uint8_t b[PAGE])
{
	return page_read(r->sector, r->page, b) && b[1] == KIND_END && get32(&b[8]) == r->call && get32(&b[4]) == r->lap && whole(r);
}

#if CONFIG_FM_RECORD
// The call is where it was; info: and not deleted, what it is. Not inlined: its page is off the stack when the walk goes on
static __attribute__((noinline)) bool still(const callrec_ref_t *r, callrec_info_t *info)
{
	uint8_t b[PAGE];
	if (!mark_page(r, b) || (info != NULL && b[MARK_DEL] != 0xFF))
		return false;
	if (info != NULL)
		info_of(b, info);
	return true;
}

// The newest call of ring i with a number below call (0: the newest). Where the walk through that ring is, is kept: a list
// goes from the newest to the oldest, so each call is looked for once
static bool below(uint8_t i, uint32_t call, callrec_ref_t *out, callrec_info_t *info)
{
	struct walk *o = &older[i];
	R = &rings[i];
	if (call != 0 && o->from >= call && o->r.call != 0 && o->r.call < call && still(&o->r, info)) {
		*out = o->r;
		return true;
	}
	callrec_ref_t r = { 0 };
	if (call != 0 && o->r.call >= call && still(&o->r, NULL))
		r = o->r;		// on from there
	while (ring_prev(&r, info)) {
		if (call == 0 || r.call < call) {
			*o = (struct walk){ .r = r, .from = call != 0 ? call : UINT32_MAX };
			*out = r;
			return true;
		}
	}
	return false;
}

bool callrec_prev(callrec_ref_t *r, callrec_info_t *info)
{
	callrec_ref_t best = { 0 }, t;
	callrec_info_t bi, ti;
	storage_lock();
	for (uint8_t i = 0; i < RINGS; i++) {
		if (below(i, r->call, &t, &ti) && t.call > best.call) {
			best = t;
			bi = ti;
		}
	}
	R = rings;
	storage_unlock();
	if (best.call == 0)
		return false;
	*r = best;
	*info = bi;
	return true;
}
#else
bool callrec_prev(callrec_ref_t *r, callrec_info_t *info)
{
	storage_lock();
	bool got = ring_prev(r, info);
	storage_unlock();
	return got;
}
#endif

uint8_t callrec_read(const callrec_ref_t *r, uint8_t codec, uint16_t at, uint8_t *out, uint8_t n)
{
	// Where the last read was, so the next one of the same call doesn't look for it from the start
	static struct { uint32_t call, lap; uint16_t page, s; uint8_t p; } last;
	const uint8_t per = page_frames(codec), len = frame_len(codec);
	const uint16_t want = at / per;
	uint8_t got = 0;

	if (want >= r->pages)
		return 0;
	storage_lock();
	R = ring_of(r);
	if (a.total == 0) {
		storage_unlock();
		return 0;
	}
	if (last.call != r->call || last.page > want || last.lap < r->first_lap || last.lap > r->lap) {
		last.call = r->call;
		last.lap = r->first_lap;
		last.page = 0;
		last.s = r->first_sector;
		last.p = r->first_page;
	}
	for (uint16_t k = 0; k <= a.total;) {
		// Page (s, p): the call's, or in the rest of a sector that failed, or of a sector that was skipped
		hdr_t h;
		if (last.p < PAGES && sector_lap(last.s) == last.lap && header(last.s, last.p, &h) && h.call == r->call &&
		    h.lap == last.lap) {
			if (h.kind != codec)
				break;		// its end
			if (last.page == want) {
				uint8_t b[PAGE];
				bool ok = page_read(last.s, last.p, b);
				for (uint8_t from = (uint8_t)(at % per); from < h.n && h.n <= per && got < n; got++, from++) {
					memset(&out[got * CALLREC_FRAME_MAX], 0xFF, CALLREC_FRAME_MAX);
					if (ok)
						memcpy(&out[got * CALLREC_FRAME_MAX], &b[HDR + from * len], len);
				}
				break;
			}
			last.page++;
			last.p++;
			continue;
		}
		k++;
		last.p = 0;
		last.s = next_sector(last.s, &last.lap);
	}
	if (got == 0)
		last.call = 0;
	R = rings;
	storage_unlock();
	return got;
}

static void rescan(void)
{
	a.ready = false;
	a.scan = first_sector();
	a.locked = 0;
	for (uint16_t i = 0; i < 2; i++)		// this ring's
		for (uint16_t k = a.lo[i]; k < a.hi[i]; k++)
			keep[bit_of(k) / 8u] &= (uint8_t)~(1u << (bit_of(k) % 8u));
}

bool callrec_lock(const callrec_ref_t *r, bool on)
{
	uint8_t b[PAGE];
	bool ok = false;
	storage_lock();
	R = ring_of(r);
	if (a.found && mark_page(r, b) && (!on || b[MARK_DEL] == 0xFF)) {	// (a deleted call locked would hold space nobody sees)
		uint32_t v = get32(&b[MARK_LOCK]);
		if (locked_mark(b) == on) {
			ok = true;
		} else if (v != 0 && (!on || a.locked + spread(r, keep, NULL) <= a.total / 2u)) {
			put32(&b[MARK_LOCK], v & (v - 1u));
			ok = board.flash->write(page_addr(r->sector, r->page) + MARK_LOCK, &b[MARK_LOCK], 4);
			if (ok && on) {
				spread(r, keep, &a.locked);
			} else if (ok) {
				// Other locked calls may share its sectors: all are looked at again, and nothing is erased meanwhile
				rescan();
			}
		}
	}
	R = rings;
	storage_unlock();
	return ok;
}

bool callrec_delete(const callrec_ref_t *r)
{
	uint8_t b[PAGE];
	const uint8_t gone = 0;
	storage_lock();
	R = ring_of(r);
	bool was = mark_page(r, b);
	bool lock = was && locked_mark(b);
	bool ok = was && board.flash->write(page_addr(r->sector, r->page) + MARK_DEL, &gone, 1);
	if (ok && lock)
		rescan();
	R = rings;
	storage_unlock();
	return ok;
}

void callrec_stats(callrec_stats_t *o)
{
	memset(o, 0, sizeof *o);
	o->ready = true;
	o->lost = q.lost;
	for (uint8_t i = 0; i < RINGS; i++) {
		const struct ring *r = &rings[i];
		o->sectors = (uint16_t)(o->sectors + r->total);
		o->locked = (uint16_t)(o->locked + r->locked);
		o->bad = (uint16_t)(o->bad + r->bad);
		o->erases += r->erases;
		o->ready = o->ready && (r->total == 0 || r->ready);
		if (i == 0 || r->lap > o->lap)
			o->lap = r->lap;
		if (i != 0)
			o->analog = r->total;
	}
	o->ready = o->ready && o->sectors != 0;
}
#undef a
#endif
