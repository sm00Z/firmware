// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#include "config.h"
#if CONFIG_WEATHER
#include "weather/weather.h"
#include <string.h>
#include "codeplug/codeplug_kv.h"
#include "weather/same_events.h"

bool weather_channel(uint32_t rx_hz)
{
	uint32_t up = rx_hz - WEATHER_HZ_FIRST;
	return rx_hz >= WEATHER_HZ_FIRST && up % WEATHER_HZ_STEP == 0 && up / WEATHER_HZ_STEP < WEATHER_CHANNELS;
}

bool weather_told(uint8_t level, uint8_t urgency)
{
	if (level == WEATHER_OFF)
		return false;
	if (level == WEATHER_ALL || urgency == SAME_UNKNOWN)
		return true;
	return urgency >= (level == WEATHER_WARNINGS ? SAME_WARNING : SAME_WATCH);
}

static bool place_at(uint8_t i, uint8_t b[WEATHER_PLACE_BYTES], uint32_t *code)
{
	if (codeplug_kv_get_at(CODEPLUG_KEY_WEATHER_PLACES, (uint16_t)(i * WEATHER_PLACE_BYTES), b, WEATHER_PLACE_BYTES) <
	    (int)WEATHER_PLACE_BYTES)
		return false;
	*code = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
	return true;
}

bool weather_place(const same_msg_t *m, uint32_t *place)
{
	uint8_t b[WEATHER_PLACE_BYTES], n = 0;
	uint32_t code;
	for (; n < WEATHER_PLACES && place_at(n, b, &code); n++) {
		if (same_covers(m, code)) {
			*place = code;
			return true;
		}
	}
	*place = m->n_loc != 0 ? m->loc[0] : 0;
	return n == 0;
}

void weather_place_name(uint32_t place, char out[WEATHER_NAME_LEN + 1])
{
	// The states' letters by their number (FIPS 5-2); 57 and up: the sea areas (the weather service's own numbers)
	static const char states[] =
		"  ALAK  AZARCA  COCTDEDCFLGA  HIIDILINIAKSKYLAMEMDMAMIMNMSMOMTNENVNHNJNMNYNCNDOH"
		"OKORPA  RISCSDTNTXUTVTVA  WAWVWIWYPZPKPHASPS      PMGU    MP    PRANUMAM  GMVI  "
		"                      LSLMLHLC  LELOSL";
	uint8_t b[WEATHER_PLACE_BYTES];
	uint32_t code, at = place / 1000u % 100u, county = place % 1000u;
	char *p = out;
	memset(out, 0, WEATHER_NAME_LEN + 1u);
	for (uint8_t i = 0; i < WEATHER_PLACES && place_at(i, b, &code); i++) {
		if (code == place && b[4] != 0) {
			memcpy(out, b + 4, WEATHER_NAME_LEN);
			return;
		}
	}
	if (at == 0) {
		memcpy(out, "US", 2);
		return;
	}
	if (2u * at + 1u < sizeof states - 1u && states[2u * at] != ' ') {
		*p++ = states[2u * at];
		*p++ = states[2u * at + 1u];
	} else {
		*p++ = (char)('0' + at / 10u);
		*p++ = (char)('0' + at % 10u);
	}
	if (county == 0)
		return;
	*p++ = ' ';
	*p++ = (char)('0' + county / 100u);
	*p++ = (char)('0' + county / 10u % 10u);
	*p = (char)('0' + county % 10u);
}
#endif
