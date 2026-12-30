// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The alerts on the data flash (docs/spec/alerts.md): two-tone pages, emergency calls and what else asks for attention, one
// 64-byte entry each in a ring of sectors (evring.h). No RTOS call here; the flash work is under storage_lock
#ifndef RFOUNDRY_ALERTLOG_H
#define RFOUNDRY_ALERTLOG_H

#include <stdbool.h>
#include <stdint.h>

// The kinds, kept on the flash: a new one gets the next number; one a firmware doesn't know shows as "Alert" and its text
enum { ALERT_PAGE = 1, ALERT_EMERGENCY = 2, ALERT_WEATHER = 3 };

#define ALERT_F_UNHEARD		0x01u	// announced only: the radio didn't follow the call
#define ALERT_F_GROUP		0x02u	// dst is a talk group (else a unit, or nothing)
#define ALERT_F_P25		0x04u
#define ALERT_TEXT		20u

typedef struct {
	uint32_t time;		// seconds since 1970 UTC; 0: the radio had no clock
	uint32_t dst, src;	// 0: not known
	uint32_t place;		// a weather alert's area, as the kind defines it
	uint16_t channel;	// the channel's number, 0 none
	uint16_t minutes;	// how long it stands, 0: not said
	uint8_t kind, flags;
	int8_t tz;		// as callrec_info_t's
	char text[ALERT_TEXT + 1];	// the department paged; a weather event's code
} alert_t;

// The start, then the entries: the housekeeping task
void alertlog_init(void);
// in_call: a call plays: an entry is written, the erasing ahead waits
void alertlog_poll(bool in_call);

// One alert to be written by the next alertlog_poll. False: the one before is not written yet, ask again later. One task
bool alertlog_add(const alert_t *a);
// Forget all: done by the next poll. Any task
void alertlog_clear(void);
// How many there are; the newest one's number (counted up from 1); entry number n (false: gone, or not whole). Any task
uint32_t alertlog_count(void);
uint32_t alertlog_last(void);
bool alertlog_get(uint32_t n, alert_t *a);

#endif
