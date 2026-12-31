// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures in the radio (radio_sstv.h)
#include "config.h"
#if CONFIG_SSTV
#include <string.h>
#include "radio/radio_sstv.h"
#include "board.h"
#include "hal_vocoder.h"
#include "sstv/sstv_rx.h"
#include "sstv/sstv_store.h"
#if CONFIG_P25
#include "radio/radio_p25.h"
#endif
#if CONFIG_CALL_RECORD
#include "radio/radio_rec.h"
#endif
#if CONFIG_CPS_FAST
#include "cps/cps_fast.h"
#endif
#if CONFIG_CPS_OPENFW
#include "cps/cps_openfw.h"
#endif

#define LOAD(x)		__atomic_load_n(&(x), __ATOMIC_ACQUIRE)
#define STORE(x, v)	__atomic_store_n(&(x), (v), __ATOMIC_RELEASE)

static sstv_rx_t *rx;		// where the receiver is, NULL: nowhere
static bool ended;		// nothing more is fed: gone once its rows are stored
static char from[SSTV_FROM_LEN + 1u];
static uint32_t from_hz;

static sstv_rx_t *memory(void)
{
	size_t len = 0;
	void *m = NULL;
#if CONFIG_P25 && (CONFIG_CALL_RECORD || !defined(HAL_VOCODER_LEND_BYTES))
	m = radio_p25_idle_mem(&len);
#elif defined(HAL_VOCODER_LEND_BYTES)
	_Static_assert(sizeof(sstv_rx_t) <= HAL_VOCODER_LEND_BYTES, "the receiver fits the memory the vocoder lends");
#if CONFIG_P25
	if (radio_p25_running())
		return NULL;
#endif
	if (board.vocoder != NULL && board.vocoder->lend != NULL)
		m = board.vocoder->lend(&len);
#else
	static sstv_rx_t own;
	m = &own;
	len = sizeof own;
#endif
	return len < sizeof(sstv_rx_t) || ((uintptr_t)m & 7u) != 0 ? NULL : m;
}

bool radio_sstv_begin(const char *name, uint32_t hz)
{
	if (LOAD(rx) != NULL)
		return false;
	sstv_rx_t *m = memory();
	if (m == NULL)
		return false;
	strncpy(from, name, SSTV_FROM_LEN);
	from_hz = hz;
	sstv_rx_init(m);
	STORE(ended, false);
	STORE(rx, m);
	return true;
}

bool radio_sstv_feed(const int16_t *pcm, uint16_t n)
{
	sstv_rx_t *s = LOAD(rx);
	if (s == NULL)
		return false;
	sstv_rx_feed(s, pcm, n);
	return true;
}

void radio_sstv_end(void)
{
	sstv_rx_t *s = LOAD(rx);
	if (s != NULL)
		sstv_rx_stop(s);
	STORE(ended, true);
}

void radio_sstv_give(void) { STORE(rx, NULL); }

// --- The housekeeping task ---
static struct {
	bool open;		// the store has a place for it
	uint8_t serial;		// the receiver's
	uint8_t mode, flags, quality;
	uint16_t rows;		// stored
} pic;

// The picture is over: less than a quarter of one isn't worth a place
static void close(uint16_t rows, uint8_t flags)
{
	if (pic.open)
		sstv_store_close(rows * 4u >= sstv_mode_rows(pic.mode) ? rows : 0, flags, pic.quality);
	pic.open = false;
}

static void begins(const sstv_info_t *i, uint32_t now_ms)
{
	sstv_pic_t p = { .hz = from_hz, .mode = i->mode, .flags = i->flags };
	memcpy(p.from, from, sizeof p.from);
#if CONFIG_CALL_RECORD
	p.time = radio_rec_time(now_ms);
	p.tz = radio_rec_tz();
#else
	(void)now_ms;
#endif
	pic.serial = i->serial;
	pic.mode = i->mode;
	pic.flags = i->flags;
	pic.quality = i->quality;
	pic.rows = 0;
	pic.open = sstv_store_open(&p);
}

// The finished rows on the flash. The memory can go at any moment, to a task over this one: what was copied counts only when
// it was still there afterwards. False: it is gone
static bool drain(sstv_rx_t *s, uint32_t now_ms)
{
	const uint8_t *p;
	uint8_t serial, b[64];
	uint16_t row;
	while ((p = sstv_rx_pair(s, &serial, &row)) != NULL) {
		sstv_info_t now = s->now, last = s->ended;
		if (LOAD(rx) != s)
			return false;
		if (!pic.open || serial != pic.serial) {
			if (pic.open)
				close(pic.rows, (uint8_t)(pic.flags | SSTV_CUT));	// (its end was missed)
			if (serial != pic.serial)
				begins(serial == now.serial ? &now : &last, now_ms);
		}
		for (uint16_t at = 0; pic.open && at < SSTV_PAIR_BYTES; at = (uint16_t)(at + sizeof b)) {
			memcpy(b, p + at, sizeof b);
			if (LOAD(rx) != s)
				return false;
			(void)sstv_store_put(row, at, b, sizeof b);
		}
		sstv_rx_taken(s);
		if (now.serial == serial)
			pic.quality = now.quality;
		pic.rows = (uint16_t)(row + 2u);
		if (pic.open)
			sstv_store_rows(pic.rows);
	}
	return true;
}

static bool computer_writes(uint32_t now_ms)
{
	bool w = false;
#if CONFIG_CPS_FAST
	w |= cps_fast_writing();
#endif
#if CONFIG_CPS_OPENFW
	w |= cps_openfw_programming(now_ms);
#endif
	(void)now_ms;
	return w;
}

void radio_sstv_flush(void) { close(pic.rows, (uint8_t)(pic.flags | SSTV_CUT)); }

void radio_sstv_poll(uint32_t now_ms)
{
	bool hold = computer_writes(now_ms);
	sstv_rx_t *s = LOAD(rx);
	bool over = LOAD(ended);	// before the rows: these are the last then
	if (hold) {
		close(pic.rows, (uint8_t)(pic.flags | SSTV_CUT));
	} else if (s == NULL || !drain(s, now_ms)) {
		close(pic.rows, (uint8_t)(pic.flags | SSTV_CUT));
	} else {
		sstv_info_t i = s->ended;
		if (LOAD(rx) == s && pic.open && i.serial == pic.serial) {
			pic.quality = i.quality;
			close(i.rows, i.flags);
		}
	}
	if (over && s != NULL) {
		close(pic.rows, (uint8_t)(pic.flags | SSTV_CUT));
		if (LOAD(rx) == s && LOAD(ended))
			STORE(rx, NULL);
	}
	if (s == NULL)
		pic.serial = 0;
	sstv_store_poll(hold);
}
#endif
