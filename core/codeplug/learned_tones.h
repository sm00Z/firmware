// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The pager tones the radio learned (docs/spec/paging.md 4), in the codeplug's settings area: key
// CODEPLUG_KEY_LEARNED_TONES, up to LEARNED_TONES_MAX records in the order they were first heard. One with a name is an
// alert on its channel, as a department of the fire tones' table is. The CPS reads and writes the same key. Writes can take
// some 100 ms: never from the UI task
#ifndef LEARNED_TONES_H
#define LEARNED_TONES_H

#include <stdint.h>
#include <stdbool.h>
#include "mdc/firetone.h"

#define LEARNED_TONES_MAX	16u
#define LEARNED_TONE_BYTES	24u
#define LEARNED_F_VOICE		1u	// from digital voice: the pitch is the vocoder's, within about 1.4 %

typedef struct learned_tone_s {
	uint16_t a_dhz, b_dhz;		// as firetone_entry_t's, touch tones too
	uint8_t a_ds, b_ds;
	uint8_t flags;			// LEARNED_F_*
	uint8_t count;			// times heard, 255 at most
	uint16_t channel;		// 1-based; 0: the VFO
	uint32_t group;			// digital: the talk group, 0 unknown or none
	char name[FIRETONE_NAME_LEN + 1];	// "": not named, no alert
} learned_tone_t;

uint8_t learned_tones_count(void);
bool learned_tone(uint8_t i, learned_tone_t *out);
// A record as the fire tones' table has it (firetone_add)
void learned_tone_entry(const learned_tone_t *t, uint8_t out[FIRETONE_ENTRY_BYTES]);

// A page heard: counted if it is known on its channel (written at times only, for the flash's sake), else added. Full: in
// place of the unnamed one heard least
typedef enum { LEARN_FAILED, LEARN_KNOWN, LEARN_NEW, LEARN_FULL } learn_t;
learn_t learned_tone_heard(const learned_tone_t *t);
// Name the page (the tones and the channel say which), "" for none; or forget it
bool learned_tone_name(const learned_tone_t *t, const char *name);
bool learned_tone_forget(const learned_tone_t *t);
// Counts up when the alerts changed: the radio core loads its channel's again
uint8_t learned_tones_serial(void);
#endif
