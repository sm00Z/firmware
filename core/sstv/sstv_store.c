// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures on the data flash (sstv_store.h)
#include "config.h"
#if CONFIG_SSTV
#include <string.h>
#include "sstv/sstv_store.h"
#include "board.h"
#include "storage/storage.h"

#define MAGIC		0x56545353u	// "SSTV"
#define SECTOR		STORAGE_SECTOR
#define PLACE		(SSTV_PLACE_SECTORS * SECTOR)
#define PLACES		(SSTV_KEPT + 1u)
#define NONE		0xFFu
#define MAP_ROOM	0x200000u	// the map's place, up to openfw_end (docs/spec/call-recording.md)
_Static_assert(STORAGE_SECTOR == 4096u, "sstv_store.h counts with 4 KB");

typedef struct {
	uint32_t magic, number, time, hz;
	uint16_t rows;
	uint8_t mode, flags, quality;
	int8_t tz;
	uint8_t spare[2];
	char from[SSTV_FROM_LEN];
	uint32_t crc;			// of all before it
	uint32_t free[4];
	uint32_t deleted;		// all ones: no
} head_t;
_Static_assert(sizeof(head_t) == 64, "the head on the flash");

static struct {
	bool known;
	volatile uint8_t places;	// in use, from the area's end down
	uint8_t spare, clean;		// the erased place, how many of its sectors are known to be
	uint32_t number[PLACES];	// 0: no picture there
	uint32_t next;
	// The one being received
	uint8_t open;			// its place, NONE
	sstv_pic_t live;
} st = { .spare = NONE, .open = NONE };

static const hal_flash_map_t *map(void)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	return m == NULL || m->sstv_size < 2u * PLACE ? NULL : m;
}

static uint32_t place(uint8_t p) { return map()->sstv_addr + map()->sstv_size - (p + 1u) * PLACE; }

// How many places a map leaves
static uint8_t room(void)
{
	const hal_flash_map_t *m = map();
	if (m == NULL)
		return 0;
	uint32_t low = m->sstv_addr, base = m->openfw_end - MAP_ROOM, n = m->sstv_size / PLACE;
	uint8_t h[12];
	if (board.flash->read(base, h, sizeof h) && memcmp(h, "N2MP", 4) == 0) {
		uint32_t len = h[8] | (uint32_t)h[9] << 8 | (uint32_t)h[10] << 16 | (uint32_t)h[11] << 24;
		uint32_t end = base + (len > MAP_ROOM ? MAP_ROOM : len);
		if (end > low)
			n = (low + m->sstv_size - end) / PLACE;
	}
	n = n > PLACES ? PLACES : n;
	return (uint8_t)(n < 2u ? 0 : n);
}

uint32_t sstv_store_low(void)
{
	const hal_flash_map_t *m = map();
	uint8_t n = room();
	return m == NULL ? UINT32_MAX : m->sstv_addr + m->sstv_size - n * PLACE;
}

static bool head(uint8_t p, head_t *h)
{
	return board.flash->read(place(p), h, sizeof *h) && h->magic == MAGIC && h->number != 0 && h->deleted == UINT32_MAX &&
	       h->crc == storage_crc32(0, h, offsetof(head_t, crc)) && h->mode < SSTV_MODES && h->rows != 0 &&
	       h->rows <= sstv_mode_rows(h->mode);
}

static void find(void)
{
	head_t h;
	uint8_t n = room();
	st.next = 1;
	st.spare = NONE;
	st.clean = 0;
	for (uint8_t p = 0; p < PLACES; p++) {
		st.number[p] = p < n && head(p, &h) ? h.number : 0;
		if (st.number[p] >= st.next)
			st.next = st.number[p] + 1u;
	}
	st.places = n;
	st.known = true;
}

// The picture at p isn't one any more
static bool drop(uint8_t p)
{
	const uint32_t yes = 0;
	bool ok = board.flash->write(place(p) + offsetof(head_t, deleted), &yes, sizeof yes);
	st.number[p] = 0;
	return ok;
}

static bool erased(uint32_t at)
{
	uint32_t b[16];
	for (uint32_t i = 0; i < SECTOR; i += sizeof b) {
		if (!board.flash->read(at + i, b, sizeof b))
			return false;
		for (uint8_t k = 0; k < 16u; k++)
			if (b[k] != UINT32_MAX)
				return false;
	}
	return true;
}

// The spare place's sectors erased up to and with n
static bool clean_to(uint8_t n)
{
	while (st.clean < n) {
		uint32_t at = place(st.spare) + st.clean * SECTOR;
		if (!erased(at) && !board.flash->erase(at))
			return false;
		st.clean++;
	}
	return true;
}

static void choose_spare(void)
{
	uint8_t oldest = NONE;
	if (st.spare != NONE || st.places == 0)
		return;
	st.clean = 0;
	for (uint8_t p = 0; p < st.places; p++) {
		if (st.number[p] == 0) {
			st.spare = p;
			return;
		}
		if (oldest == NONE || st.number[p] < st.number[oldest])
			oldest = p;
	}
	(void)drop(oldest);
	st.spare = oldest;
}

void sstv_store_poll(bool hold)
{
	if (map() == NULL || !storage_ready())
		return;
	storage_lock();
	if (hold) {
		if (st.open == NONE)
			st.known = false;	// what the computer writes may be a map: looked at again
	} else if (st.open == NONE) {
		if (!st.known)
			find();
		choose_spare();
		if (st.spare != NONE && st.clean < SSTV_PLACE_SECTORS)
			(void)clean_to((uint8_t)(st.clean + 1u));
	}
	storage_unlock();
}

bool sstv_store_open(const sstv_pic_t *p)
{
	bool ok = false;
	if (map() == NULL || !storage_ready())
		return false;
	storage_lock();
	if (!st.known)
		find();
	choose_spare();
	if (st.spare != NONE && st.open == NONE) {
		st.live = *p;
		st.live.number = st.next++;
		st.live.rows = 0;
		st.open = st.spare;
		ok = true;
	}
	storage_unlock();
	return ok;
}

bool sstv_store_put(uint16_t row, uint16_t at, const void *data, uint16_t n)
{
	if (st.open == NONE || row >= SSTV_ROWS_MAX || at + n > SSTV_PAIR_BYTES)
		return false;
	uint32_t to = row / 2u * SSTV_PAIR_BYTES + at;
	storage_lock();
	// Rows are far slower than erasing: a place that isn't ready yet is made so as they come
	bool ok = clean_to((uint8_t)(2u + (to + n - 1u) / SECTOR)) && board.flash->write(place(st.open) + SECTOR + to, data, n);
	storage_unlock();
	return ok;
}

void sstv_store_rows(uint16_t rows) { st.live.rows = rows; }

void sstv_store_close(uint16_t rows, uint8_t flags, uint8_t quality)
{
	head_t h;
	uint8_t p = st.open;
	if (p == NONE)
		return;
	storage_lock();
	if (rows > st.live.rows)
		rows = st.live.rows;
	if (rows != 0 && clean_to(1)) {
		memset(&h, 0xFF, sizeof h);
		h.magic = MAGIC;
		h.number = st.live.number;
		h.time = st.live.time;
		h.hz = st.live.hz;
		h.rows = rows;
		h.mode = st.live.mode;
		h.flags = flags;
		h.quality = quality;
		h.tz = st.live.tz;
		memset(h.from, 0, sizeof h.from);
		memcpy(h.from, st.live.from, strnlen(st.live.from, SSTV_FROM_LEN));
		h.crc = storage_crc32(0, &h, offsetof(head_t, crc));
		if (board.flash->write(place(p), &h, sizeof h) && head(p, &h))
			st.number[p] = st.live.number;
	}
	st.open = NONE;
	st.spare = NONE;	// if nothing was kept it is chosen again, and erased where it was written
	st.clean = 0;
	choose_spare();		// (never one more than are kept)
	storage_unlock();
}

// --- Any task ---
static uint8_t where(uint32_t number)
{
	for (uint8_t p = 0; p < PLACES && number != 0; p++)
		if (st.number[p] == number)
			return p;
	return number != 0 && st.open != NONE && st.live.number == number ? st.open : NONE;
}

uint8_t sstv_store_count(void)
{
	uint8_t n = 0;
	for (uint8_t p = 0; p < PLACES; p++)
		n = (uint8_t)(n + (st.number[p] != 0));
	return n;
}

uint8_t sstv_store_room(void) { return st.places == 0 ? 0 : (uint8_t)(st.places - 1u); }

bool sstv_store_get(uint8_t nth, sstv_pic_t *pic)
{
	head_t h;
	bool ok = false;
	uint32_t under = UINT32_MAX;
	uint8_t at = NONE;
	if (map() == NULL)
		return false;
	storage_lock();
	for (uint8_t k = 0; k <= nth; k++) {
		at = NONE;
		for (uint8_t p = 0; p < PLACES; p++)
			if (st.number[p] != 0 && st.number[p] < under && (at == NONE || st.number[p] > st.number[at]))
				at = p;
		if (at == NONE)
			break;
		under = st.number[at];
	}
	if (at != NONE && head(at, &h)) {
		*pic = (sstv_pic_t){ .number = h.number, .time = h.time, .hz = h.hz, .rows = h.rows, .mode = h.mode, .flags = h.flags,
				     .quality = h.quality, .tz = h.tz };
		memcpy(pic->from, h.from, SSTV_FROM_LEN);
		ok = true;
	}
	storage_unlock();
	return ok;
}

bool sstv_store_live(sstv_pic_t *pic)
{
	storage_lock();
	bool on = st.open != NONE;
	if (on)
		*pic = st.live;
	storage_unlock();
	return on;
}

bool sstv_store_row(uint32_t number, uint16_t row, uint8_t *y, uint8_t *c)
{
	bool ok = false;
	if (map() == NULL || row >= SSTV_ROWS_MAX)
		return false;
	storage_lock();
	uint8_t p = where(number);
	if (p != NONE) {
		uint32_t at = place(p) + SECTOR + row / 2u * SSTV_PAIR_BYTES;
		ok = board.flash->read(at + (row & 1u) * SSTV_WIDTH, y, SSTV_WIDTH) && board.flash->read(at + 2u * SSTV_WIDTH, c, SSTV_WIDTH);
	}
	storage_unlock();
	return ok;
}

bool sstv_store_delete(uint32_t number)
{
	bool ok = false;
	if (map() == NULL || !storage_ready())
		return false;
	storage_lock();
	for (uint8_t p = 0; p < PLACES && number != 0; p++)
		if (st.number[p] == number)
			ok = drop(p);
	storage_unlock();
	return ok;
}

#ifdef SSTV_STORE_TEST
void sstv_store_restart(void)	// as after a start
{
	memset(&st, 0, sizeof st);
	st.spare = st.open = NONE;
}
#endif
#endif
