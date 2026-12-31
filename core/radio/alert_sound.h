// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The sounds of the alerts (docs/spec/alerts.md 3): a list to choose from for each kind of alert, and three of the owner's own,
// which the editor puts in the codeplug
#ifndef RFOUNDRY_ALERT_SOUND_H
#define RFOUNDRY_ALERT_SOUND_H

#include <stdint.h>
#include "radio/beep.h"

// The kinds that have a sound of their own, in the settings' order
enum { ALERT_SND_PAGE, ALERT_SND_EMERGENCY, ALERT_SND_WEATHER, ALERT_SND_PAGER, ALERT_SND_SATELLITE, ALERT_SND_KINDS };
// The sounds, as settings and codeplugs keep them (4 bits): never renumbered
enum { ALERT_SND_STANDARD, ALERT_SND_OFF, ALERT_SND_CHIME, ALERT_SND_WARBLE, ALERT_SND_RING, ALERT_SND_BEEPS, ALERT_SND_LONG,
	ALERT_SND_URGENT, ALERT_SND_OWN1, ALERT_SND_OWN2, ALERT_SND_OWN3, ALERT_SND_COUNT };

// The owner's: settings area key CODEPLUG_KEY_ALERT_SOUNDS, bytes: a sound each ALERT_OWN_BYTES: its steps (0: none), then
// BEEP_CUSTOM_MAX steps of a frequency (u16 little endian, Hz, 0 a pause) and a length (u8, 10 ms)
#define ALERT_OWN_BYTES		(1u + 3u * BEEP_CUSTOM_MAX)
#define ALERT_OWN_HZ_MIN	200u
#define ALERT_OWN_HZ_MAX	3400u

// A sound's steps, for one kind (what Standard is). 0: silent
uint8_t alert_sound_steps(uint8_t sound, uint8_t kind, beep_seg_t out[BEEP_CUSTOM_MAX]);

// What radio_req_beep takes besides a beep_t: the sound chosen for a kind, or one to try
#define ALERT_REQ_KIND(k)	((uint8_t)(0x40u | (k)))
#define ALERT_REQ_TRY(kind, s)	((uint8_t)(0x80u | (kind) << 4 | (s)))

#endif
