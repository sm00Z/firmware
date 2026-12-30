// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// What the radio does with a weather radio's alerts (docs/spec/weather-alerts.md): which channels carry them, which places
// and which kinds the owner wants. The decoder is same.h
#ifndef WEATHER_WEATHER_H
#define WEATHER_WEATHER_H

#include <stdbool.h>
#include <stdint.h>
#include "weather/same.h"

// NOAA Weather Radio's (and Canada's) seven channels
#define WEATHER_HZ_FIRST	162400000u
#define WEATHER_HZ_STEP		25000u
#define WEATHER_CHANNELS	7u
bool weather_channel(uint32_t rx_hz);

// Weather alerts, the setting: numbers kept by settings and codeplugs, never changed
enum { WEATHER_WATCHES, WEATHER_ALL, WEATHER_WARNINGS, WEATHER_OFF, WEATHER_LEVELS };
// Whether an event is told (screen and sound) at a level; an event of a kind not known is, unless they are off
bool weather_told(uint8_t level, uint8_t urgency);

// The owner's places: codeplug key CODEPLUG_KEY_WEATHER_PLACES, up to WEATHER_PLACES of WEATHER_PLACE_BYTES: PSSCCC (u32 little
// endian), then a name (0 filled). None: every place counts
#define WEATHER_PLACES		10u
#define WEATHER_NAME_LEN	16u
#define WEATHER_PLACE_BYTES	(4u + WEATHER_NAME_LEN)
// The place a message is for: the owner's one it covers, or, when none is set, its first. False: none of the owner's
bool weather_place(const same_msg_t *m, uint32_t *place);
// Its name: the owner's, else the state's letters and the county's number ("DE 001"), "US" for the whole country
void weather_place_name(uint32_t place, char out[WEATHER_NAME_LEN + 1]);

#endif
