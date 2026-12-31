// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The sounds of the alerts (alert_sound.h)
#include "config.h"
#if CONFIG_ALERTS
#include "radio/alert_sound.h"
#include <string.h>
#include "codeplug/codeplug_kv.h"

#define STEPS(...)	{ sizeof((beep_seg_t[]){ __VA_ARGS__ }) / sizeof(beep_seg_t), { __VA_ARGS__ } }
static const struct { uint8_t n; beep_seg_t s[BEEP_CUSTOM_MAX]; } sounds[] = {
	// Three rising notes (N2UGS: the page's)
	[ALERT_SND_CHIME - ALERT_SND_CHIME] = STEPS({ 880, 120 }, { 0, 40 }, { 1175, 120 }, { 0, 40 }, { 1568, 120 }),
	// High and low in turn, an emergency's
	[ALERT_SND_WARBLE - ALERT_SND_CHIME] = STEPS({ 1500, 160 }, { 900, 160 }, { 1500, 160 }, { 900, 160 }, { 1500, 160 }, { 900, 160 }),
	[ALERT_SND_RING - ALERT_SND_CHIME] = STEPS({ 1600, 130 }, { 0, 80 }, { 1600, 130 }, { 0, 350 }, { 1600, 130 }, { 0, 80 }, { 1600, 130 }),
	[ALERT_SND_BEEPS - ALERT_SND_CHIME] = STEPS({ 1000, 100 }, { 0, 100 }, { 1000, 100 }, { 0, 100 }, { 1000, 100 }),
	[ALERT_SND_LONG - ALERT_SND_CHIME] = STEPS({ 1050, 1500 }),
	[ALERT_SND_URGENT - ALERT_SND_CHIME] = STEPS({ 2000, 80 }, { 0, 40 }, { 2000, 80 }, { 0, 40 }, { 2000, 80 }, { 0, 160 }, { 2000, 80 },
						     { 0, 40 }, { 2000, 80 }),
};

uint8_t alert_sound_steps(uint8_t sound, uint8_t kind, beep_seg_t out[BEEP_CUSTOM_MAX])
{
	if (sound == ALERT_SND_OFF)
		return 0;
	if (sound >= ALERT_SND_OWN1 && sound < ALERT_SND_COUNT) {
		uint8_t b[ALERT_OWN_BYTES];
		uint16_t at = (uint16_t)((sound - ALERT_SND_OWN1) * ALERT_OWN_BYTES);
		if (codeplug_kv_get_at(CODEPLUG_KEY_ALERT_SOUNDS, at, b, sizeof b) >= (int)sizeof b && b[0] != 0 && b[0] <= BEEP_CUSTOM_MAX) {
			bool tone = false;
			for (uint8_t i = 0; i < b[0]; i++) {
				const uint8_t *p = &b[1u + 3u * i];
				uint16_t hz = (uint16_t)(p[0] | p[1] << 8);
				if (hz != 0)
					hz = hz < ALERT_OWN_HZ_MIN ? ALERT_OWN_HZ_MIN : hz > ALERT_OWN_HZ_MAX ? ALERT_OWN_HZ_MAX : hz;
				out[i] = (beep_seg_t){ hz, (uint16_t)(p[2] * 10u) };
				tone |= hz != 0 && p[2] != 0;
			}
			if (tone)
				return b[0];
		}
		sound = ALERT_SND_STANDARD;	// none made: never a silent alert by mistake
	}
	if (sound < ALERT_SND_CHIME || sound >= ALERT_SND_OWN1)
		sound = kind == ALERT_SND_EMERGENCY ? ALERT_SND_WARBLE : kind == ALERT_SND_WEATHER ? ALERT_SND_LONG :
			kind == ALERT_SND_PAGER ? ALERT_SND_BEEPS : kind == ALERT_SND_SATELLITE ? ALERT_SND_RING : ALERT_SND_CHIME;
	const uint8_t k = (uint8_t)(sound - ALERT_SND_CHIME);
	memcpy(out, sounds[k].s, sounds[k].n * sizeof out[0]);
	return sounds[k].n;
}
#endif
