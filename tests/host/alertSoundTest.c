// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The alerts' sounds (docs/spec/alerts.md 3): each one can be heard and fits the player, Standard is each kind's own, Off is
// silent, and the owner's come from the codeplug, whatever is in there
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "radio/alert_sound.h"
#include "codeplug/codeplug_kv.h"

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static uint8_t area[3u * ALERT_OWN_BYTES];
static int area_len;
int codeplug_kv_get_at(uint16_t key, uint16_t off, void *buf, uint16_t max)
{
	CHECK(key == CODEPLUG_KEY_ALERT_SOUNDS);
	if (off >= area_len)
		return -1;
	int n = area_len - off < max ? area_len - off : max;
	memcpy(buf, area + off, (size_t)n);
	return n;
}

// Its whole length, ms; 0: nothing to hear. Every step in the speaker's range and not without end
static uint32_t heard(const beep_seg_t *s, uint8_t n)
{
	uint32_t ms = 0;
	bool tone = false;
	CHECK(n <= BEEP_CUSTOM_MAX);
	for (uint8_t i = 0; i < n; i++) {
		CHECK(s[i].hz == 0 || (s[i].hz >= ALERT_OWN_HZ_MIN && s[i].hz <= ALERT_OWN_HZ_MAX));
		ms += s[i].ms;
		tone |= s[i].hz != 0 && s[i].ms != 0;
	}
	return tone ? ms : 0;
}

int main(void)
{
	beep_seg_t s[BEEP_CUSTOM_MAX], t[BEEP_CUSTOM_MAX];
	static const uint8_t own[ALERT_SND_KINDS] = { ALERT_SND_CHIME, ALERT_SND_WARBLE, ALERT_SND_LONG, ALERT_SND_BEEPS, ALERT_SND_RING };
	for (uint8_t kind = 0; kind < ALERT_SND_KINDS; kind++) {
		CHECK(alert_sound_steps(ALERT_SND_OFF, kind, s) == 0);
		uint8_t n = alert_sound_steps(ALERT_SND_STANDARD, kind, s);
		CHECK(n == alert_sound_steps(own[kind], (uint8_t)((kind + 1u) % ALERT_SND_KINDS), t) && memcmp(s, t, n * sizeof s[0]) == 0);
		for (uint8_t k = 0; k < 16u; k++) {		// the numbers of later versions too
			if (k == ALERT_SND_OFF)
				continue;
			uint32_t ms = heard(s, alert_sound_steps(k, kind, s));
			CHECK(ms >= 200u && ms <= 3000u);	// none made yet: the standard one, never silence
		}
	}
	// The second own sound: two tones and a pause, out of range ones brought in
	static const uint8_t mine[] = { 4, 100, 0, 20, 0, 0, 5, 0xE8, 3, 10, 0xFF, 0xFF, 255 };
	memcpy(area + ALERT_OWN_BYTES, mine, sizeof mine);
	area_len = sizeof area;
	CHECK(alert_sound_steps(ALERT_SND_OWN2, 0, s) == 4);
	CHECK(s[0].hz == ALERT_OWN_HZ_MIN && s[0].ms == 200 && s[1].hz == 0 && s[1].ms == 50 && s[2].hz == 1000 && s[2].ms == 100 &&
	      s[3].hz == ALERT_OWN_HZ_MAX && s[3].ms == 2550);
	uint8_t n = alert_sound_steps(ALERT_SND_CHIME, 0, t);
	CHECK(alert_sound_steps(ALERT_SND_OWN1, 0, s) == n && memcmp(s, t, n * sizeof s[0]) == 0);	// not made
	area_len = 2 * ALERT_OWN_BYTES - 1;							// cut short
	CHECK(alert_sound_steps(ALERT_SND_OWN2, 0, s) == n && memcmp(s, t, n * sizeof s[0]) == 0);
	// Anything in the area: still a sound, still in range
	area_len = sizeof area;
	for (uint32_t r = 0; r < 200000u; r++) {
		for (uint32_t i = 0; i < sizeof area; i++)
			area[i] = (uint8_t)rand();
		area[0] = (uint8_t)(rand() % 12);
		CHECK(heard(s, alert_sound_steps((uint8_t)(ALERT_SND_OWN1 + r % 3u), (uint8_t)(r % 3u), s)) != 0);
	}
	printf("%s\n", failures ? "FAILED" : "all passed");
	return failures != 0;
}
