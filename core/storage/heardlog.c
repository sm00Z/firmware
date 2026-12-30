// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// What a listening tool heard, on the data flash (heardlog.h)
#include "config.h"
#if CONFIG_CALL_RECORD && CONFIG_HEARD_LISTS
#include "storage/heardlog.h"
#include <string.h>
#include "board.h"
#include "storage/storage.h"

#define MAGIC	0x4452454Bu
#define SECTOR	STORAGE_SECTOR

typedef struct {
	uint32_t magic, number, time, ms;
	uint32_t bytes;		// and the kind << 16
	uint32_t crc;		// of all before it and of the list
} head_t;

enum { WORK = 1, CLEAR = 2 };	// WORK: the sector that isn't in use may need erasing
static volatile uint8_t todo[HEARD_KINDS];

static uint32_t base(uint8_t kind)
{
	const hal_flash_map_t *m = board.flash != NULL ? board.flash->map : NULL;
	return m == NULL || m->heard_size < 2u * HEARD_KINDS * SECTOR || !storage_ready() ? 0 : m->heard_addr + 2u * SECTOR * kind;
}

// A whole list there: its head
static bool whole(uint32_t at, uint8_t kind, head_t *h)
{
	uint8_t b[32];
	if (!board.flash->read(at, h, sizeof *h) || h->magic != MAGIC || h->bytes >> 16 != kind ||
	    (h->bytes & 0xFFFFu) > SECTOR - sizeof *h)
		return false;
	uint32_t crc = storage_crc32(0, h, sizeof *h - 4u);
	for (uint32_t i = 0, n = h->bytes & 0xFFFFu; i < n; i += sizeof b) {
		uint32_t k = n - i < sizeof b ? n - i : sizeof b;
		if (!board.flash->read(at + sizeof *h + i, b, k))
			return false;
		crc = storage_crc32(crc, b, k);
	}
	return crc == h->crc;
}

// The newest list's sector (0 or 1) and head, -1: none
static int newest(uint32_t at, uint8_t kind, head_t *h)
{
	head_t o;
	bool a = whole(at, kind, h), b = whole(at + SECTOR, kind, &o);
	if (b && (!a || (int32_t)(o.number - h->number) > 0)) {
		*h = o;
		return 1;
	}
	return a ? 0 : -1;
}

void heardlog_init(void)
{
	for (uint8_t k = 0; k < HEARD_KINDS; k++)
		todo[k] = WORK;
}

bool heardlog_save(uint8_t kind, const void *list, uint16_t bytes, uint32_t time, uint32_t ms)
{
	uint32_t at = base(kind);
	head_t h;
	if (at == 0 || todo[kind] != 0 || bytes > SECTOR - sizeof h)
		return false;
	storage_lock();
	if (todo[kind] != 0) {	// cleared meanwhile
		storage_unlock();
		return false;
	}
	int in = newest(at, kind, &h);
	uint32_t to = in == 0 ? at + SECTOR : at;
	h = (head_t){ MAGIC, in < 0 ? 1u : h.number + 1u, time, ms, (uint32_t)kind << 16 | bytes, 0 };
	h.crc = storage_crc32(storage_crc32(0, &h, sizeof h - 4u), list, bytes);
	// The head last: without it there is nothing
	bool ok = board.flash->write(to + sizeof h, list, bytes) && board.flash->write(to, &h, sizeof h);
	todo[kind] = WORK;
	storage_unlock();
	return ok;
}

uint16_t heardlog_load(uint8_t kind, void *list, uint16_t max, uint32_t *time, uint32_t *ms)
{
	uint32_t at = base(kind);
	head_t h;
	uint16_t n = 0;
	if (at == 0 || (todo[kind] & CLEAR) != 0)
		return 0;
	storage_lock();
	int in = newest(at, kind, &h);
	if (in >= 0 && (h.bytes & 0xFFFFu) <= max &&
	    board.flash->read(at + (uint32_t)in * SECTOR + sizeof h, list, h.bytes & 0xFFFFu)) {
		n = (uint16_t)h.bytes;
		*time = h.time;
		*ms = h.ms;
	}
	storage_unlock();
	return n;
}

void heardlog_clear(uint8_t kind)
{
	storage_lock();		// not while a poll is at its end
	todo[kind] = WORK | CLEAR;
	storage_unlock();
}

static void ready(uint32_t at)
{
	uint8_t b[32];
	for (uint32_t i = 0; i < SECTOR; i += sizeof b) {
		if (!board.flash->read(at + i, b, sizeof b))
			return;
		for (uint8_t k = 0; k < sizeof b; k++) {
			if (b[k] != 0xFF) {
				(void)board.flash->erase(at);
				return;
			}
		}
	}
}

void heardlog_poll(void)
{
	for (uint8_t kind = 0; kind < HEARD_KINDS; kind++) {
		uint32_t at = base(kind);
		head_t h;
		if (at == 0 || todo[kind] == 0)
			continue;
		storage_lock();
		int in = (todo[kind] & CLEAR) != 0 ? -1 : newest(at, kind, &h);
		if (in != 0)
			ready(at);
		if (in != 1)
			ready(at + SECTOR);
		todo[kind] = 0;
		storage_unlock();
	}
}
#endif
