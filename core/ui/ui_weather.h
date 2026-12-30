// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
#ifndef UI_WEATHER_H
#define UI_WEATHER_H
#include "radio/radio.h"

const char *ui_weather_event(const char code[4]);	// "Tornado Warning"; the code when it isn't known, "" the alarm tone alone
void ui_weather_poll(const radio_view_t *v);		// ui_app.c, at every tick: the banner, the alert kept

#endif
