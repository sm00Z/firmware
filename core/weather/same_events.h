// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 The sm00Z Authors
// The event codes of SAME (47 CFR 11.31(e), and the National Weather Service's list, which adds SQW), and
// how urgent each one is. Their names are the screens' (core/ui/ui_weather.c).
#ifndef WEATHER_SAME_EVENTS_H
#define WEATHER_SAME_EVENTS_H

#include <stdint.h>

typedef enum {
	SAME_UNKNOWN,
	SAME_TEST,
	SAME_ADVISORY,		// a statement, an advisory, an administrative message
	SAME_WATCH,
	SAME_WARNING,		// a warning or an emergency
} same_urgency_t;		// in order: a higher one is more urgent

typedef struct {
	char code[4];
	uint8_t urgency;	// same_urgency_t
} same_event_t;

extern const same_event_t same_events[];	// in the order of the codes
extern const uint8_t same_event_count;

// The event with this code, or NULL when the list doesn't have it
const same_event_t *same_event(const char *code);
// How urgent a code is. One that isn't in the list goes by its last letter, as the code scheme has it: W warning,
// E emergency, A watch, S statement, T test
same_urgency_t same_urgency(const char *code);

#endif
