// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// SSTV pictures on the data flash (docs/spec/sstv.md 4): the latest ten, at the end of the recordings' room. Each has a place of its
// own, one place more is kept erased for the next. Written pair of rows by pair of rows as they are received, its head last: a
// power cut leaves the pictures before it whole. Written by the housekeeping task alone; read and deleted by any
#ifndef SSTV_STORE_H
#define SSTV_STORE_H

#include <stdbool.h>
#include <stdint.h>
#include "sstv/sstv_rx.h"

#define SSTV_KEPT		10u
#define SSTV_PIC_BYTES		(SSTV_ROWS_MAX / 2u * SSTV_PAIR_BYTES)
#define SSTV_PLACE_SECTORS	(1u + SSTV_PIC_BYTES / 4096u)	// the head's, then the picture's 30
#define SSTV_AREA_BYTES		((SSTV_KEPT + 1u) * SSTV_PLACE_SECTORS * 4096u)
#define SSTV_FROM_LEN		16u

typedef struct {
	uint32_t number;		// one more for each; 0 none
	uint32_t time;			// seconds since 1970 UTC when it began, 0 not known
	uint32_t hz;
	uint16_t rows;			// those there are; SSTV_LATE: the picture's last ones
	uint8_t mode, flags, quality;	// sstv_rx.h
	int8_t tz;			// quarter hours from UTC
	char from[SSTV_FROM_LEN + 1u];	// the channel's or the satellite's name
} sstv_pic_t;

// Where the recordings must end (a map that comes near takes places away; with none left this is the area's end)
uint32_t sstv_store_low(void);

// --- The housekeeping task ---
void sstv_store_poll(bool hold);			// one step: finds the pictures, keeps the spare place erased. hold: a computer writes
bool sstv_store_open(const sstv_pic_t *p);		// a picture begins (number, rows and flags are the store's)
bool sstv_store_put(uint16_t row, uint16_t at, const void *data, uint16_t n);	// a part of the pair of rows from row (even) on
void sstv_store_rows(uint16_t rows);			// so many are complete
void sstv_store_close(uint16_t rows, uint8_t flags, uint8_t quality);	// 0 rows: not kept

// --- Any task ---
uint8_t sstv_store_count(void);
uint8_t sstv_store_room(void);				// how many can be kept
bool sstv_store_get(uint8_t nth, sstv_pic_t *p);	// 0 the newest
bool sstv_store_live(sstv_pic_t *p);			// the one being received, its rows so far
// A row of a picture: 320 of Y, then 160 of Cb and 160 of Cr. False: it is gone
bool sstv_store_row(uint32_t number, uint16_t row, uint8_t *y, uint8_t *c);
bool sstv_store_delete(uint32_t number);
#endif
